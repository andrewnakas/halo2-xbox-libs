// Online library: the logon step by step, the watch over it, and its end. logon_start.cpp makes the task; logon_continue below does the
// work and is the place to begin; logon_free ends it. These two also change the users of a logon: then the task is `change` and not
// `logon`. The small functions in front answer questions about the services of the logon: result, address, key, and the messages that
// show the ticket to a service. The network library asks the same by the functions network_...
// @flags /O1 /Oi
#include "xonline_lib.h"

#define STATUS_UNSUCCESSFUL        0xc0000001  // of the kernel
#define k_presence_error_2001        0x80152001  // answers of the presence server; what they mean is not visible here,
#define k_presence_error_2005        0x80152005  // but after the second one the saved tickets are thrown away

// milliseconds
#define k_address_pause              200         // from one look at our address to the next
#define k_logon_time                 90000       // for the whole logon, from the address on
#define k_key_timeout                10000       // for the answer with the signing key

// flags of network_get_own_address; 0 = not known yet
#define k_address_has_router         0x20
#define k_address_has_name_server    0x40
#define k_address_failed             0x8000

#define k_key_answer_room            0x400       // bytes for the answer with the signing key
#define k_exchange_count             (k_exchange_size / 4)   // the same in dwords
#define k_ticket_extra_size          0x118       // bytes that go with a ticket when it is sent
#define k_session_user_flags         0x1f        // s_session.users, for each user: these bits of the flags,
#define k_session_user_here          0x20        // the user is there,
#define k_session_place_shift        6           // and the place in the ticket

long __stdcall XcModExp_36d206(void *result, const void *base, const void *exponent, const void *modulus, dword count);   // base ^ exponent mod modulus; 0 = failed
void __stdcall network_set_forwarded_port(dword);

extern const byte g_exchange_prime[k_exchange_size], g_exchange_base[k_exchange_size];

// the place of a service in the list; -1 = it is not there
__forceinline long find_service(const s_service *services, dword id)
{
	for (long i = 0; i < k_service_places; i++)
		if (services[i].id == id)
			return i;
	return -1;
}

// Closes and deletes the file with the tickets of the services.
// @retail 0x3a36ed
void c_client::services_file_delete()
{
	services_file_close();
	cache_delete(k_cache_kind_services);
}

// Clean-up of a logon or of a change of users, at any time: ends all tasks that belong to it and frees it. The end of the logon also closes
// the secure connection and the files with tickets, and forgets users, services and tickets.
// @retail 0x3a3700
void c_client::logon_free(s_logon_task *task)
{
	network_poll_logon(0, 0);
	network_set_timer(&task->timer, 0, k_never);
	server_address = 0;
	if (task->socket != INVALID_SOCKET)
	{
		closesocket(task->socket);
		task->socket = INVALID_SOCKET;
	}
	if (task->gateway_task != 0)
		task_close(task->gateway_task);
	if (task->gateway != 0)
		memory_free(task->gateway, k_gateway_tag);
	if (task->machine_task != 0)
		task_close(task->machine_task);
	if (task->console_task != 0)
		task_close(task->console_task);
	if (task->services_task != 0)
		task_close(task->services_task);
	if (task->presence_task != 0)
		task_close(task->presence_task);
	if (task->console_ticket != 0)
		heap_free(task->console_ticket);
	if (task->services_ticket != 0)
		heap_free(task->services_ticket);
	if (task->key_request != 0)
		task_close(task->key_request);
	logon_drop_tickets(task);
	if (logon == task)
	{
		ticket_file_close();
		services_file_close();
		friends_shut_down();
		network_log_off();
		online_users = 0;
		*(dword *)user_marks = 0;
		for (dword i = 0; i < ticket_count; i++)
		{
			heap_free(tickets[i]);
			tickets[i] = 0;
		}
		ticket_count = 0;
		memset(services, 0, sizeof(services));
		if (logon_event != 0)
		{
			CloseHandle(logon_event);
			logon_event = 0;
		}
		memory_free(logon, k_logon_task_tag);
		logon = 0;
	}
	else if (change == task)
	{
		memory_free(change, k_logon_task_tag);
		change = 0;
	}
	current = 0;
}

// True if the user with this account is logged on, and not only a guest with the same account.
// @retail 0x3a389d
long c_client::logon_has_user(qword id)
{
	return logon_find_user(id) != -1;
}

// Returns the result that a service has in the logon, 0 = it can be used. `info`, if it is not 0, gets number, address and port of the
// service, also if its result is an error. k_online_not_logged_on without a logon, k_online_service_not_wanted if the logon does not have
// the service, k_online_not_started without a client.
// @retail 0x3a38b7
HRESULT c_client::service_get_info(dword id, s_service_info *info)
{
	if (this == 0)
		return k_online_not_started;
	if (logon == 0)
		return k_online_not_logged_on;
	long i = find_service(services, id);
	if (i == -1)
		return k_online_service_not_wanted;
	if (info != 0)
		*info = *(s_service_info *)&services[i];       // the first part of the record
	return services[i].result;
}

// The key and the numbers that go with the ticket of a service; 0 if there is no ticket for it.
// @retail 0x3a3920
s_session *c_client::service_get_session(dword id)
{
	long i = find_service(services, id);
	s_services_ticket *ticket = i == -1 ? 0 : services[i].ticket;
	return ticket != 0 ? &ticket->session : 0;
}

// Builds the message that shows the ticket to a service. The caller's `data` goes along, encrypted; `time` gets the time in the
// message, by which service_check_reply knows the answer. `out_size`: in the room in `out`, out the size of the message, both in bytes.
// Fails without a ticket for the service.
// @retail 0x3a3960
HRESULT c_client::service_make_request(dword id, int64 *time, byte *data, dword data_size, byte *out, dword *out_size)
{
	long i = find_service(services, id);
	if (i != -1 && services[i].ticket != 0)
		return service_encode_request(services[i].ticket, time, data, data_size, out, out_size);
	return STATUS_UNSUCCESSFUL;
}

// Checks the answer of a service to such a message: it must name one of the `count` times of our requests. It brings `out_size` bytes
// for the caller. Fails if the answer is wrong or there is no ticket.
// @retail 0x3a39b3
HRESULT c_client::service_check_reply(dword id, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword data_size)
{
	long i = find_service(services, id);
	if (i != -1 && services[i].ticket != 0)
		return service_decode_reply(services[i].ticket, times, count, out, out_size, data, data_size);
	return STATUS_UNSUCCESSFUL;
}

// The same as service_get_session, for the network when it connects to a service.
// @retail 0x3a3a09
s_session *c_client::network_get_session(dword id)
{
	return service_get_session(id);
}

// The same as service_make_request for the network; true = done.
// @retail 0x3a3a0e
long c_client::network_make_request(dword id, int64 *time, byte *data, dword data_size, byte *out, dword *out_size)
{
	return SUCCEEDED(service_make_request(id, time, data, data_size, out, out_size));
}

// The same as service_check_reply for the network; true = the answer is right.
// @retail 0x3a3a35
long c_client::network_check_reply(dword id, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword data_size)
{
	return SUCCEEDED(service_check_reply(id, times, count, out, out_size, data, data_size));
}

// The address of a service, 0 if the logon does not have it.
// @retail 0x3a3a5f
dword c_client::network_get_service_address(dword id)
{
	s_service_info info;
	if (SUCCEEDED(service_get_info(id, &info)))
		return info.address;
	return 0;
}

// Lets a logon, or a change of its users, do its next step; afterwards the logon watches the connection.
// In front stands the work that goes on beside the states: for the logon itself the files with tickets and the search for the home router,
// for both the file with the times of the last logons. The states k_logon_.. come in this order: address, account of the console, ticket for
// users and console, tickets of the services, secure connection, presence, signing key, kind of router. Several can pass in one call
// (`again`). What an earlier logon has saved is tried first; if it is missing or refused, the state goes back to an earlier step with
// saved_machine, saved_ticket or saved_services cleared, and the servers are asked. Once the address is known 90 seconds are left for all.
// Returns 0 while the logon runs, then k_online_logged_on at each call until the connection is lost: then, or if the logon fails, the error.
// A change of the users gives k_online_users_changing once the network has taken the new ones, and at last k_online_users_changed or an
// error. Of the errors in the group k_logon_details the caller sees only k_online_cannot_log_on; task->status keeps them.
// @retail 0x3a3a80
HRESULT c_client::logon_continue(s_logon_task *task)
{
	HRESULT result;
	dword i, j;
	dword value;              // a port, then whether a ticket is a saved one, which is not needed, then a truth value: with a variable for each
	                          // of them the compiler makes other code
	dword reason;
	s_service_info info;
	s_account_record record;

	if (logon == task)
	{
		// the file with the tickets of the services: the task at work on it, then saving what is new; after an error it is closed
		result = 0;
		if (services_file_state == k_cache_opening || services_file_state == k_cache_storing || services_file_state == k_cache_saving)
		{
			result = task_continue(services_file_task);
			if (result == k_online_done)
			{
				if (services_file_state == k_cache_opening)
					services_file_state = k_cache_open;
				else if (services_file_state == k_cache_storing)
					services_file_state = k_cache_stored;
				else if (services_file_state == k_cache_saving)
					services_file_state = k_cache_saved;
			}
		}
		if (services_file_dirty && task->state >= k_logon_take_services && (services_file_state == k_cache_open || services_file_state == k_cache_stored))
		{
			result = cache_save(services_file, services_file_task);
			if (SUCCEEDED(result))
				services_file_state = k_cache_saving;
			services_file_dirty = 0;
		}
		if (FAILED(result))
			services_file_close();

		// the same for the file with the tickets for users and console
		result = 0;
		if (ticket_file_state == k_cache_opening || ticket_file_state == k_cache_storing || ticket_file_state == k_cache_saving)
		{
			result = task_continue(ticket_file_task);
			if (result == k_online_done)
			{
				if (ticket_file_state == k_cache_opening)
					ticket_file_state = k_cache_open;
				else if (ticket_file_state == k_cache_storing)
					ticket_file_state = k_cache_stored;
				else if (ticket_file_state == k_cache_saving)
					ticket_file_state = k_cache_saved;
			}
		}
		if (ticket_file_dirty && task->state >= k_logon_take_services && (ticket_file_state == k_cache_open || ticket_file_state == k_cache_stored))
		{
			result = cache_save(ticket_file, ticket_file_task);
			if (SUCCEEDED(result))
				ticket_file_state = k_cache_saving;
			ticket_file_dirty = 0;
		}
		if (FAILED(result))
			ticket_file_close();

		// the home router has passed our port on, or will not
		if (task->gateway_task != 0 && gateway_run(task->gateway_task))
		{
			result = gateway_get_port(task->gateway_task, (word *)&value);
			gateway_close(task->gateway_task);
			task->gateway_task = 0;
			memory_free(task->gateway, k_gateway_tag);
			task->gateway = 0;
			if (result == k_online_done || result == k_gateway_not_found)
				network_set_forwarded_port(value);
		}
	}

	// the file with the times of the last logons: the users of this logon get the time of now
	if (account_file_state != k_cache_none)
	{
		result = 0;
		if (account_file_state == k_cache_opening || account_file_state == k_cache_saving)
		{
			result = task_continue(account_file_task);
			if (result == k_online_done)
			{
				if (account_file_state == k_cache_opening)
					account_file_state = k_cache_open;
				else if (account_file_state == k_cache_saving)
					account_file_state = k_cache_saved;
			}
		}
		if (!task->accounts_saved && (account_file_state == k_cache_open || account_file_state == k_cache_saved))
		{
			memset(&record, 0, sizeof(record));
			get_system_time_3303f3(&record.last_used);
			for (i = 0; i < 4; i++)
			{
				if (task->users[i].id != 0 && !(task->users[i].flags & k_guest_number))
				{
					record.id = task->users[i].id;
					result = cache_store(account_file, account_file_task, &record, 0, 0);
					if (SUCCEEDED(result))
					{
						do
							result = task_continue(account_file_task);       // waits for the disk
						while (result == 0);
					}
				}
			}
			result = cache_save(account_file, account_file_task);
			if (SUCCEEDED(result))
				account_file_state = k_cache_saving;
			task->accounts_saved = 1;
		}
		if (FAILED(result))
			account_file_close();
	}

	if (task->state > k_logon_address && task->state < k_logon_over && GetTickCount() >= task->deadline)
		task->status = k_logon_timeout;
	else
	{
		long again;
		do
		{
			again = 0;
			switch (task->state)
			{
			case k_logon_address:
			{
				s_network_address address;
				dword flags = network_get_own_address(&address);
				if (flags == 0)
				{
					network_set_timer(&task->timer, task->event, k_address_pause);
					break;
				}
				if ((flags & (k_address_has_router | k_address_has_name_server)) != (k_address_has_router | k_address_has_name_server) || (flags & k_address_failed))
				{
					task->no_network = 1;
					task->error = flags;
					task->status = k_logon_no_address;
					goto done;
				}
				if (logon == task)
				{
					s_network_status status;
					network_get_state(&status);
					if (status.port_is_wanted != 0)
					{
						// goes on beside the logon; k_logon_take_services waits for it
						if (FAILED(gateway_start(status.router, status.port, task->event, task->gateway)))
						{
							task->status = k_gateway_no_network;
							memory_free(task->gateway, k_gateway_tag);
							task->gateway = 0;
							goto done;
						}
						task->gateway_task = task->gateway;
					}
				}
				task->deadline = GetTickCount() + k_logon_time;
				network_set_timer(&task->timer, task->event, k_logon_time);
				task->state = k_logon_start_account;
				again = 1;
				break;
			}
			case k_logon_start_account:
				if (FAILED(console_account_start(task->saved_machine, task->event, &task->machine_task)))
				{
					task->status = k_logon_account_failed;
					goto done;
				}
				task->state = k_logon_account;
				// goes on
			case k_logon_account:
				result = console_account_continue(task->machine_task);
				if (result == k_online_done)
				{
					task_close(task->machine_task);
					task->machine_task = 0;
					if (task->saved_machine)
						task->state = k_logon_start_services;
					else
					{
						// the account is new: no saved ticket fits it
						task->saved_ticket = 0;
						task->saved_services = 0;
						task->state = k_logon_start_ticket;
					}
					again = 1;
				}
				else if (FAILED(result))
				{
					task->status = result;
					goto done;
				}
				break;
			case k_logon_start_ticket:
				result = console_ticket_start(&machine, task->saved_ticket, task->event, &task->console_task);
				if (FAILED(result))
				{
					task->status = result;
					goto done;
				}
				task->state = k_logon_ticket;
				// goes on
			case k_logon_ticket:
				result = console_ticket_continue(task->console_task);
				if (result == k_online_done)
				{
					if (task->console_ticket != 0)
						heap_free(task->console_ticket);
					console_ticket_get_result(task->console_task, &task->console_ticket, &value);    // whether it is a saved one is not needed
					task_close(task->console_task);
					task->console_task = 0;
					task->saved_services = 0;
					task->state = k_logon_start_services;
					again = 1;
				}
				else if (FAILED(result))
				{
					if (result == k_logon_console_failed)
					{
						task_close(task->console_task);
						task->console_task = 0;
						if (task->saved_machine)
						{
							// perhaps the saved account is of no use any more: once more with a new one
							task->saved_machine = 0;
							task->saved_ticket = 0;
							task->saved_services = 0;
							task->state = k_logon_start_account;
							again = 1;
						}
						else
						{
							task->status = k_logon_ticket_failed;
							goto done;
						}
					}
					else if (result == k_logon_not_saved)
					{
						// now from the server
						task_close(task->console_task);
						task->console_task = 0;
						task->saved_ticket = 0;
						task->saved_services = 0;
						task->state = k_logon_start_account;
						again = 1;
					}
					else
					{
						task->status = result;
						goto done;
					}
				}
				break;
			case k_logon_start_services:
				// to ask for the services, the ticket for users and console is needed
				if (!task->saved_services && task->console_ticket == 0)
				{
					task->state = k_logon_start_ticket;
					again = 1;
					break;
				}
				task->wanted_count = 0;
				for (i = 0; i < k_service_places; i++)
					if (task->services[i].id != 0)
						task->wanted[task->wanted_count++] = task->services[i].id;
				result = services_ticket_start(task->console_ticket, task->wanted, task->wanted_count, task->saved_services, task->event, &task->services_task);
				if (FAILED(result))
				{
					task->status = result;
					goto done;
				}
				task->state = k_logon_services;
				// goes on
			case k_logon_services:
				result = services_ticket_continue(task->services_task);
				if (result == k_online_done)
				{
					long k;
					services_ticket_get_result(task->services_task, &task->services_ticket, &value);
					task_close(task->services_task);
					task->services_task = 0;
					task->wanted_count = 0;
					// hands the results to the services; those without one are asked for with the next ticket
					if (task->services_ticket->count <= k_short_list_count)
					{
						for (i = 0; i < task->services_ticket->count; i++)
						{
							k = find_service(task->services, task->services_ticket->ids[i]);
							task->services[k].result = task->services_ticket->results[i];
							if (task->services[k].result == k_service_pending)
								task->wanted[task->wanted_count++] = task->services[k].id;
							else if (task->services[k].result == 0)
							{
								task->services[k].port = task->services_ticket->ports[i];
								task->services[k].address = task->services_ticket->address;
								task->services[k].ticket = task->services_ticket;
							}
						}
					}
					else
					{
						s_services_ticket *ticket = task->services_ticket;
						for (i = 0; i < k_short_list_count; i++)
						{
							if (ticket->short_ids[i] != 0)
							{
								k = find_service(task->services, ticket->short_ids[i]);
								task->services[k].result = ticket->results[i];
								if (task->services[k].result == k_service_pending)
									task->wanted[task->wanted_count++] = task->services[k].id;
								else if (task->services[k].result == 0)
								{
									task->services[k].port = ticket->short_ports[i];
									task->services[k].address = ticket->address;
									task->services[k].ticket = ticket;
								}
							}
						}
						for (i = 0; i < k_long_list_count; i++)
						{
							if (ticket->long_ids[i] != 0)
							{
								k = find_service(task->services, ticket->long_ids[i]);
								task->services[k].result = ticket->long_results[i];
								if (task->services[k].result == k_service_pending)
									task->wanted[task->wanted_count++] = task->services[k].id;
								else if (task->services[k].result == 0)
								{
									task->services[k].port = ticket->long_ports[i];
									task->services[k].address = ticket->address;
									task->services[k].ticket = ticket;
								}
							}
						}
					}

					// the session that goes with the ticket: first the numbers for the exchange of keys. A change keeps those of the ticket
					// in the same place, if there is one
					s_session *session = &task->services_ticket->session;
					memcpy(session->key, task->services_ticket->key, sizeof(session->key));
					session->index = task->ticket_count;
					session->ticket_size = (byte *)task->services_ticket->ticket_size + k_ticket_extra_size;
					if (task == change)
					{
						for (i = 0; i < k_service_places; i++)
						{
							if (services[i].ticket != 0 && services[i].ticket->session.index == session->index)
							{
								memcpy(session->private_number, services[i].ticket->session.private_number, sizeof(session->private_number));
								memcpy(session->public_number, services[i].ticket->session.public_number, sizeof(session->public_number));
								break;
							}
						}
					}
					if (task == logon || i == k_service_places)
					{
						network_random_bytes(session->private_number, sizeof(session->private_number));
						if (!XcModExp_36d206(session->public_number, g_exchange_base, session->private_number, g_exchange_prime, k_exchange_count))
						{
							task->status = k_online_unexpected;
							goto done;
						}
					}
					// then a byte for each user
					union { byte bytes[4]; dword value; } marks;
					marks.value = 0;
					for (i = 0; i < 4; i++)
					{
						if (task->users[i].id != 0)
						{
							for (j = 0; j < 4; j++)
							{
								if (task->users[i].id == task->services_ticket->user_ids[j])
								{
									marks.bytes[i] = (byte)((task->users[i].flags & k_session_user_flags) | (j << k_session_place_shift) | k_session_user_here);
									break;
								}
							}
						}
					}
					session->users = marks.value;
					// the ticket is done; the next one is for the services that are left
					task->tickets[task->ticket_count] = task->services_ticket;
					task->services_ticket = 0;
					task->ticket_count++;
					if (task->wanted_count > 0)
					{
						result = services_ticket_start(task->console_ticket, task->wanted, task->wanted_count, task->saved_services, task->event, &task->services_task);
						if (FAILED(result))
						{
							task->status = result;
							goto done;
						}
					}
					else
						task->state = k_logon_take_services;
					again = 1;
					break;
				}
				else if (FAILED(result))
				{
					if (result == k_logon_account_outdated)
					{
						task_close(task->services_task);
						task->services_task = 0;
						if (task->saved_ticket || task->saved_machine)
						{
							// once more with a new account
							logon_drop_tickets(task);
							task->saved_machine = 0;
							task->saved_ticket = 0;
							task->saved_services = 0;
							task->state = k_logon_start_account;
							again = 1;
							break;
						}
						else
						{
							task->refused_console = 1;
							task->status = k_logon_account_outdated;
							goto done;
						}
					}
					else if (result == k_logon_not_saved)
					{
						task_close(task->services_task);
						task->services_task = 0;
						logon_drop_tickets(task);
						task->saved_services = 0;
						task->state = k_logon_start_ticket;
						again = 1;
						break;
					}
					else if (result == k_logon_ticket_refused)
					{
						task_close(task->services_task);
						task->services_task = 0;
						if (task->saved_ticket)
						{
							// once more with a new ticket for users and console
							logon_drop_tickets(task);
							task->saved_ticket = 0;
							task->saved_services = 0;
							task->state = k_logon_start_ticket;
							again = 1;
							break;
						}
						else
						{
							task->status = k_logon_services_failed;
							goto done;
						}
					}
					else
					{
						task->status = result;
						goto done;
					}
				}
				goto done;
			case k_logon_take_services:
			{
				if (task->gateway_task != 0)
					break;                 // the home router first
				// each user gets the result and the flags that came with the first ticket
				for (i = 0; i < 4; i++)
				{
					for (j = 0; j < 4; j++)
					{
						if (task->users[i].id == task->tickets[0]->user_ids[j])
						{
							task->users[i].flags |= task->tickets[0]->user_flags[j];
							task->users[i].result = task->tickets[0]->user_results[j];
							if (task == change)
								task->user_results[i] = task->users[i].result;
							if (FAILED(task->users[i].result))
								user_marks[i] |= k_user_refused;
							break;
						}
					}
				}
				long same = 0;
				byte other = 0;
				for (i = 0; i < 4; i++)
				{
					if (task->users[i].id != 0)
					{
						byte its_country = ((byte *)&task->users[i].flags)[1];     // bits 8 to 15
						if (country == its_country)
							same = 1;
						else
							other = its_country;
					}
				}
				// the console takes the country of its users if none of them has that of the console
				if (!same && other != 0)
				{
					country = other;
					machine_account_save();
				}
				dword limits = task->tickets[0]->send_limits;
				network_set_send_rate(limits & k_send_rate_bits, limits & k_send_wait_bits);
				if (task == change)
				{
					// a service that could be used before must be there for the new users, too; it keeps its address and gets the new ticket
					for (i = 0; i < k_service_places; i++)
					{
						if (SUCCEEDED(services[i].result) && FAILED(task->services[i].result))
						{
							task->status = k_online_change_failed;
							goto done;
						}
					}
					network_hold(1);
					for (i = 0; i < k_service_places; i++)
						if (services[i].result == 0)
							services[i].ticket = task->services[i].ticket;
					network_hold(0);
					for (i = 0; i < ticket_count; i++)
						heap_free(tickets[i]);
					ticket_count = task->ticket_count;
					memcpy(tickets, task->tickets, ticket_count * sizeof(tickets[0]));
					task->ticket_count = 0;
					qword ids[4];
					for (i = 0; i < 4; i++)
						ids[i] = (task->users[i].flags & k_guest_number) ? 0 : task->users[i].id;
					for (i = 0; i < 4; i++)
						feedback_forget_sent(i);
					if (!network_change_users(ids))
					{
						task->status = k_online_change_failed;
						goto done;
					}
					task->result = k_online_users_changing;
					if (logon->event != 0)
						for (i = 0; i < 4; i++)
							if (players[i].messages != 0)
								players[i].messages->event_number = network_add_notice_event(i, logon->event);
					events.events_change_players(kept_users, task->users);
					task->gateway_state = k_logon_step_running;
					task->state = k_logon_gateway;
					logon->change_waits = 1;
				}
				else
				{
					// from here on the client has services and tickets
					memcpy(services, task->services, sizeof(services));
					for (i = 0; i < ticket_count; i++)
						heap_free(tickets[i]);
					ticket_count = task->ticket_count;
					memcpy(tickets, task->tickets, ticket_count * sizeof(tickets[0]));
					task->ticket_count = 0;
					// for each service the network gives an address of its own, which stands for the secure connection to it
					result = 0;
					for (i = 0; i < k_service_places; i++)
					{
						dword id, remote;
						if ((id = services[i].id) != 0 && (remote = services[i].address) != 0 && services[i].result == 0)
						{
							dword address;
							if (network_address_for_server(remote, id, &address) != 0)
							{
								result = k_logon_gateway_failed;
								break;
							}
							services[i].address = address;
						}
					}
					if (FAILED(result))
					{
						task->status = result;
						goto done;
					}
					qword ids[4];
					for (i = 0; i < 4; i++)
						ids[i] = (task->users[i].flags & k_guest_number) ? 0 : task->users[i].id;
					dword address = SUCCEEDED(service_get_info(k_service_presence, &info)) ? info.address : 0;
					if (address == 0)
						address = SUCCEEDED(service_get_info(k_service_signatures, &info)) ? info.address : 0;
					network_log_on(address, ids, task->event);
					if (address == 0)
					{
						// no server to be connected to all the time
						task->state = k_logon_ask_key;
						again = 1;
					}
					else
					{
						if (task->event != 0)
							for (i = 0; i < 4; i++)
								if (players[i].messages != 0)
									players[i].messages->event_number = network_add_notice_event(i, task->event);
						task->gateway_state = k_logon_step_running;
						task->state = k_logon_gateway;
					}
				}
				// for this result of the presence service the lists of messages are fetched anew
				if (service_get_info(k_service_presence, &info) == k_service_error_1101)
					for (i = 0; i < 4; i++)
						if (players[i].messages != 0)
							players[i].flags |= k_player_read_messages;
				break;
			}
			case k_logon_gateway:
			{
				dword gateway = network_poll_logon(0, 0);
				if (gateway == k_gateway_lost)
				{
					task->gateway_state = k_logon_step_failed;
					if (!task->reconnected)
					{
						// perhaps a saved ticket was no good: once more with new ones
						task->reconnected = 1;
						network_log_off();
						for (i = 0; i < 4; i++)
							if (players[i].messages != 0)
								players[i].messages->event_number = 0;
						task->saved_services = 0;
						task->state = k_logon_start_services;
						again = 1;
						break;
					}
					else
					{
						task->status = task == logon ? k_logon_gateway_failed : k_online_change_failed;
						goto done;
					}
				}
				else if (gateway == k_gateway_on)
				{
					task->gateway_state = k_logon_step_done;
					if (SUCCEEDED(service_get_info(k_service_presence, &info)))
					{
						task->presence_state = k_logon_step_running;
						task->state = k_logon_presence;
					}
					else
						task->state = k_logon_ask_key;
					again = 1;
					break;
				}
				goto done;
			}
			case k_logon_presence:
			{
				reason = 0;
				switch (network_poll_logon(0, &reason))
				{
				default:
					// the connection stands
					if (task->presence_task == 0)
						break;
					result = task_continue(task->presence_task);
					if (result == 0)
						break;
					task_close(task->presence_task);
					task->presence_task = 0;
					if (SUCCEEDED(result))
					{
						task->presence_state = k_logon_step_done;
						task->state = k_logon_ask_key;
						again = 1;
					}
					else if (result == k_presence_error_2005)
					{
						network_log_off();
						services_file_delete();
						if (task == logon)
						{
							for (i = 0; i < 4; i++)
								if (players[i].messages != 0)
									players[i].messages->event_number = 0;
							task->presence_state = k_logon_step_failed;
							task->error = k_presence_error_2005;
							task->status = k_online_connection_lost;
							goto done;
						}
						else
						{
							for (i = 0; i < 4; i++)
							{
								task->user_results[i] = task->users[i].result;
								if (players[i].messages != 0)
									players[i].messages->event_number = 0;
							}
							task->presence_state = k_logon_step_failed;
							task->error = k_presence_error_2005;
							task->status = k_online_change_failed;
							goto done;
						}
					}
					else
					{
						task->presence_state = k_logon_step_failed;
						task->error = result;
						if (task == change)
						{
							for (i = 0; i < 4; i++)
								task->user_results[i] = task->users[i].result;
							task->status = k_online_change_failed;
							network_log_off();
							for (i = 0; i < 4; i++)
								if (players[i].messages != 0)
									players[i].messages->event_number = 0;
							goto done;
						}
						else
						{
							task->status = result == k_presence_error_2001 ? k_online_presence_refused : k_logon_presence_failed;
							goto done;
						}
					}
					break;
				case k_gateway_lost:
					if (reason == k_close_reason_2 && task == logon)
					{
						services_file_delete();
						task->status = k_online_closed_by_server;
					}
					else
						task->status = k_online_connection_lost;
					goto done;
				}
				break;
			}
			case k_logon_ask_key:
			{
				task->key_request = 0;
				long k = find_service(task->services, k_service_signatures);
				if (task != change && k != -1)
				{
					i = k_key_answer_room;          // i holds the size of the answer here
					if (FAILED(web_request_send(k_service_signatures, 0, "/xsig/GetSigningKey.ashx", 0, &i, 0, 0, (const byte *)&i, 0, k_key_timeout, task->event, 1, &task->key_request)))
					{
						services[k].result = k_online_cannot_log_on;
						task->key_request = 0;
						again = 1;
					}
				}
				else
					again = 1;
				task->state = k_logon_key;          // also without a request: that state goes on to the next one
				break;
			}
			case k_logon_key:
				if (task->key_request != 0)
				{
					result = task_continue(task->key_request);
					if (result == 0)
						break;
					if (result == k_online_done)
					{
						// as in the original the size of the answer, in i, is not looked at
						byte *data;
						web_request_get_results(task->key_request, &data, &i, 0, 0, 0, 0);
						memcpy(&signing_key, data, sizeof(signing_key));
						result = 0;
						signing_key_known = 1;
					}
					else
						result = k_online_cannot_log_on;
					services[find_service(task->services, k_service_signatures)].result = result;
					task_close(task->key_request);
					task->key_request = 0;
					again = 1;
				}
				else
				{
					task->state = k_logon_probe;
					again = 1;
				}
				break;
			case k_logon_probe:
			{
				union { byte bytes[4]; dword value; } address = { 0 };
				dword close = 0;
				value = 0;
				for (long k = 0; k < k_service_places; k++)
				{
					if (services[k].id == k_service_probe)
					{
						if (FAILED(services[k].result))
							break;
						address.value = services[k].address;
						close = services[k].ticket->count == 1;
					}
					else if (SUCCEEDED(services[k].result))
						value = 1;
				}
				// value: another service can be used, too
				if (address.value != 0 && value && network_test_router(address.value, close) == k_router_test_running)
				{
					// not known yet: look again at once
					SetEvent(task->event);
					break;
				}
				if (task == logon)
					task->status = k_online_logged_on;
				else
				{
					SetEvent(logon->event);
					task->status = k_online_users_changed;
				}
				// from now on the title sees these users
				memcpy(users, task->users, sizeof(users));
				online_users = users;
				task->state = k_logon_over;
				break;
			}
			case k_logon_over:
				if (task == logon && SUCCEEDED(task->status))
				{
					reason = 0;
					switch (network_poll_logon(0, &reason))
					{
					case k_gateway_lost:
						if (reason == k_close_reason_2 && task == logon)
						{
							services_file_delete();
							task->status = k_online_closed_by_server;
							goto done;
						}
						else
							task->status = k_online_connection_lost;
						goto done;
					case k_gateway_on:
						if (task->change_waits == 1)
						{
							task->change_waits = 0;
							if (change != 0 && change->event != task->event)
								SetEvent(change->event);
						}
						if (change == 0 || change->state == k_logon_over)
							messages_step(task);
						break;
					}
				}
				break;
			}
		}
		while (again);
	}
done:
	if (task->status != 0)
	{
		// after an error, and at each call once the logon stands
		task->result = task->status;
		if ((task->status & k_logon_details_mask) == k_logon_details)
			task->result = k_online_cannot_log_on;
		task->state = k_logon_over;
		if (task->presence_task != 0)
		{
			task_close(task->presence_task);
			task->presence_task = 0;
		}
		if (task->socket != INVALID_SOCKET)
		{
			closesocket(task->socket);
			task->socket = INVALID_SOCKET;
		}
		if (FAILED(task->status) && task == change && online_users == kept_users)
			online_users = users;
	}
	return task->result;
}
