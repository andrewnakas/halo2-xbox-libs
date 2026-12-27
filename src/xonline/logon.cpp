// Online library: the logon step by step, the watch over it, and its end. logon_start.cpp makes the task; logon_continue below does the
// work and is the place to begin; logon_free ends it. These two also change the users of a logon: then the task is `change` and not
// `logon`. The small functions in front answer questions about the services of the logon: result, address, key, and the messages that
// show the ticket to a service. The network library asks the same by the functions network_...
// @flags /O1 /Oi
#include "xonline_lib.h"

#define STATUS_UNSUCCESSFUL        0xc0000001  // of the kernel
#define PRESENCE_ERROR_2001        0x80152001  // answers of the presence server; what they mean is not visible here,
#define PRESENCE_ERROR_2005        0x80152005  // but after the second one the saved tickets are thrown away

// milliseconds
#define ADDRESS_PAUSE              200         // from one look at our address to the next
#define LOGON_TIME                 90000       // for the whole logon, from the address on
#define KEY_TIMEOUT                10000       // for the answer with the signing key

// flags of network_get_own_address; 0 = not known yet
#define ADDRESS_HAS_ROUTER         0x20
#define ADDRESS_HAS_NAME_SERVER    0x40
#define ADDRESS_FAILED             0x8000

#define KEY_ANSWER_ROOM            0x400       // bytes for the answer with the signing key
#define EXCHANGE_COUNT             (0x60 / 4)  // dwords of the numbers for the exchange of keys
#define TICKET_EXTRA_SIZE          0x118       // bytes that go with a ticket when it is sent
#define SESSION_USER_FLAGS         0x1f        // s_session.users, for each user: these bits of his flags,
#define SESSION_USER_HERE          0x20        // he is there,
#define SESSION_PLACE_SHIFT        6           // and his place in the ticket

long __stdcall function_36d206(void *result, const void *base, const void *exponent, const void *modulus, dword count);   // XcModExp; 0 = failed
void __stdcall network_set_forwarded_port(dword);

extern const byte g_exchange_prime[0x60], g_exchange_base[0x60];

// the place of a service in the list; -1 = it is not there
__forceinline long find_service(const s_service *services, dword id)
{
	for (long i = 0; i < SERVICE_PLACES; i++)
		if (services[i].id == id)
			return i;
	return -1;
}

// Closes and deletes the file with the tickets of the services.
// @retail 0x3a36ed
void c_client::services_file_delete()
{
	services_file_close();
	cache_delete(CACHE_KIND_SERVICES);
}

// Clean-up of a logon or of a change of users, at any time. The end of the logon also closes the secure connection and forgets users,
// services and tickets.
// @retail 0x3a3700
void c_client::logon_free(s_logon_task *task)
{
	network_poll_logon(0, 0);
	network_set_timer(&task->timer, 0, NEVER);
	server_address = 0;
	if (task->socket != INVALID_SOCKET)
	{
		closesocket(task->socket);
		task->socket = INVALID_SOCKET;
	}
	if (task->gateway_task != 0)
		task_close(task->gateway_task);
	if (task->gateway != 0)
		memory_free(task->gateway, GATEWAY_TAG);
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
		memory_free(logon, LOGON_TASK_TAG);
		logon = 0;
	}
	else if (change == task)
	{
		memory_free(change, LOGON_TASK_TAG);
		change = 0;
	}
	current = 0;
}

// True if the user with this account is logged on himself, not only a guest of his.
// @retail 0x3a389d
long c_client::logon_has_user(qword id)
{
	return logon_find_user(id) != -1;
}

// Returns the result that a service has in the logon, 0 = it can be used; gives its address, too, if `info` is not 0.
// ONLINE_NOT_LOGGED_ON without a logon, ONLINE_SERVICE_NOT_WANTED if the logon does not have the service.
// @retail 0x3a38b7
HRESULT c_client::service_get_info(dword id, s_service_info *info)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (logon == 0)
		return ONLINE_NOT_LOGGED_ON;
	long i = find_service(services, id);
	if (i == -1)
		return ONLINE_SERVICE_NOT_WANTED;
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

// The logon step by step: address, account of the console, tickets, secure connection, presence, signing key, kind of router. Afterwards
// it watches the connection. As much as possible comes from saved tickets first; when these are missing or refused, the state goes back
// to an earlier step with saved_machine, saved_ticket or saved_services cleared, and the servers are asked.
// Each call also lets the work on the cache files and the search for the home router go on. Several states can pass in one call (`again`).
// Returns 0 while the logon runs, then ONLINE_LOGGED_ON at each call until the connection is lost: then, or if the logon fails, the error.
// A change of the users gives ONLINE_USERS_CHANGING once their tickets are there, and at last ONLINE_USERS_CHANGED or an error. Of the
// errors LOGON_.. the caller sees only ONLINE_CANNOT_LOG_ON; task->status keeps them. After 90 seconds the logon is given up.
// @retail 0x3a3a80
HRESULT c_client::logon_continue(s_logon_task *task)
{
	HRESULT result;
	dword i, j;
	dword value;              // of different use: a port, a result that is not needed, a truth value
	dword reason;
	s_service_info info;
	s_account_record record;

	if (logon == task)
	{
		// the file with the tickets of the services: the task at work on it, then saving what is new; after an error it is closed
		result = 0;
		if (services_file_state == CACHE_OPENING || services_file_state == CACHE_STORING || services_file_state == CACHE_SAVING)
		{
			result = task_continue(services_file_task);
			if (result == ONLINE_DONE)
			{
				if (services_file_state == CACHE_OPENING)
					services_file_state = CACHE_OPEN;
				else if (services_file_state == CACHE_STORING)
					services_file_state = CACHE_STORED;
				else if (services_file_state == CACHE_SAVING)
					services_file_state = CACHE_SAVED;
			}
		}
		if (services_file_dirty && task->state >= LOGON_TAKE_SERVICES && (services_file_state == CACHE_OPEN || services_file_state == CACHE_STORED))
		{
			result = cache_save(services_file, services_file_task);
			if (SUCCEEDED(result))
				services_file_state = CACHE_SAVING;
			services_file_dirty = 0;
		}
		if (FAILED(result))
			services_file_close();

		// the same for the file with the tickets for users and console
		result = 0;
		if (ticket_file_state == CACHE_OPENING || ticket_file_state == CACHE_STORING || ticket_file_state == CACHE_SAVING)
		{
			result = task_continue(ticket_file_task);
			if (result == ONLINE_DONE)
			{
				if (ticket_file_state == CACHE_OPENING)
					ticket_file_state = CACHE_OPEN;
				else if (ticket_file_state == CACHE_STORING)
					ticket_file_state = CACHE_STORED;
				else if (ticket_file_state == CACHE_SAVING)
					ticket_file_state = CACHE_SAVED;
			}
		}
		if (ticket_file_dirty && task->state >= LOGON_TAKE_SERVICES && (ticket_file_state == CACHE_OPEN || ticket_file_state == CACHE_STORED))
		{
			result = cache_save(ticket_file, ticket_file_task);
			if (SUCCEEDED(result))
				ticket_file_state = CACHE_SAVING;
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
			memory_free(task->gateway, GATEWAY_TAG);
			task->gateway = 0;
			if (result == ONLINE_DONE || result == GATEWAY_NOT_FOUND)
				network_set_forwarded_port(value);
		}
	}

	// the file with the times of the last logons: the users of this logon get the time of now
	if (account_file_state != CACHE_NONE)
	{
		result = 0;
		if (account_file_state == CACHE_OPENING || account_file_state == CACHE_SAVING)
		{
			result = task_continue(account_file_task);
			if (result == ONLINE_DONE)
			{
				if (account_file_state == CACHE_OPENING)
					account_file_state = CACHE_OPEN;
				else if (account_file_state == CACHE_SAVING)
					account_file_state = CACHE_SAVED;
			}
		}
		if (!task->accounts_saved && (account_file_state == CACHE_OPEN || account_file_state == CACHE_SAVED))
		{
			memset(&record, 0, sizeof(record));
			function_3303f3(&record.last_used);
			for (i = 0; i < 4; i++)
			{
				if (task->users[i].id != 0 && !(task->users[i].flags & GUEST_NUMBER))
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
				account_file_state = CACHE_SAVING;
			task->accounts_saved = 1;
		}
		if (FAILED(result))
			account_file_close();
	}

	if (task->state > LOGON_ADDRESS && task->state < LOGON_OVER && function_3314b0() >= task->deadline)
		task->status = LOGON_TIMEOUT;
	else
	{
		long again;
		do
		{
			again = 0;
			switch (task->state)
			{
			case LOGON_ADDRESS:
			{
				s_network_address address;
				dword flags = network_get_own_address(&address);
				if (flags == 0)
				{
					network_set_timer(&task->timer, task->event, ADDRESS_PAUSE);
					break;
				}
				if ((flags & (ADDRESS_HAS_ROUTER | ADDRESS_HAS_NAME_SERVER)) != (ADDRESS_HAS_ROUTER | ADDRESS_HAS_NAME_SERVER) || (flags & ADDRESS_FAILED))
				{
					task->no_network = 1;
					task->error = flags;
					task->status = LOGON_NO_ADDRESS;
					goto done;
				}
				if (logon == task)
				{
					s_network_status status;
					network_get_state(&status);
					if (status.port_is_wanted != 0)
					{
						// goes on beside the logon; LOGON_TAKE_SERVICES waits for it
						if (FAILED(gateway_start(status.router, status.port, task->event, task->gateway)))
						{
							task->status = GATEWAY_NO_NETWORK;
							memory_free(task->gateway, GATEWAY_TAG);
							task->gateway = 0;
							goto done;
						}
						task->gateway_task = task->gateway;
					}
				}
				task->deadline = function_3314b0() + LOGON_TIME;
				network_set_timer(&task->timer, task->event, LOGON_TIME);
				task->state = LOGON_START_ACCOUNT;
				again = 1;
				break;
			}
			case LOGON_START_ACCOUNT:
				if (FAILED(console_account_start(task->saved_machine, task->event, &task->machine_task)))
				{
					task->status = LOGON_ACCOUNT_FAILED;
					goto done;
				}
				task->state = LOGON_ACCOUNT;
				// goes on
			case LOGON_ACCOUNT:
				result = console_account_continue(task->machine_task);
				if (result == ONLINE_DONE)
				{
					task_close(task->machine_task);
					task->machine_task = 0;
					if (task->saved_machine)
						task->state = LOGON_START_SERVICES;
					else
					{
						// the account is new: no saved ticket fits it
						task->saved_ticket = 0;
						task->saved_services = 0;
						task->state = LOGON_START_TICKET;
					}
					again = 1;
				}
				else if (FAILED(result))
				{
					task->status = result;
					goto done;
				}
				break;
			case LOGON_START_TICKET:
				result = console_ticket_start(&machine, task->saved_ticket, task->event, &task->console_task);
				if (FAILED(result))
				{
					task->status = result;
					goto done;
				}
				task->state = LOGON_TICKET;
				// goes on
			case LOGON_TICKET:
				result = console_ticket_continue(task->console_task);
				if (result == ONLINE_DONE)
				{
					if (task->console_ticket != 0)
						heap_free(task->console_ticket);
					console_ticket_get_result(task->console_task, &task->console_ticket, &value);    // whether it is a saved one is not needed
					task_close(task->console_task);
					task->console_task = 0;
					task->saved_services = 0;
					task->state = LOGON_START_SERVICES;
					again = 1;
				}
				else if (FAILED(result))
				{
					if (result == LOGON_CONSOLE_FAILED)
					{
						task_close(task->console_task);
						task->console_task = 0;
						if (task->saved_machine)
						{
							// perhaps the saved account is of no use any more: once more with a new one
							task->saved_machine = 0;
							task->saved_ticket = 0;
							task->saved_services = 0;
							task->state = LOGON_START_ACCOUNT;
							again = 1;
						}
						else
						{
							task->status = LOGON_TICKET_FAILED;
							goto done;
						}
					}
					else if (result == LOGON_NOT_SAVED)
					{
						// now from the server
						task_close(task->console_task);
						task->console_task = 0;
						task->saved_ticket = 0;
						task->saved_services = 0;
						task->state = LOGON_START_ACCOUNT;
						again = 1;
					}
					else
					{
						task->status = result;
						goto done;
					}
				}
				break;
			case LOGON_START_SERVICES:
				// to ask for the services, the ticket for users and console is needed
				if (!task->saved_services && task->console_ticket == 0)
				{
					task->state = LOGON_START_TICKET;
					again = 1;
					break;
				}
				task->wanted_count = 0;
				for (i = 0; i < SERVICE_PLACES; i++)
					if (task->services[i].id != 0)
						task->wanted[task->wanted_count++] = task->services[i].id;
				result = services_ticket_start(task->console_ticket, task->wanted, task->wanted_count, task->saved_services, task->event, &task->services_task);
				if (FAILED(result))
				{
					task->status = result;
					goto done;
				}
				task->state = LOGON_SERVICES;
				// goes on
			case LOGON_SERVICES:
				result = services_ticket_continue(task->services_task);
				if (result == ONLINE_DONE)
				{
					long k;
					services_ticket_get_result(task->services_task, &task->services_ticket, &value);
					task_close(task->services_task);
					task->services_task = 0;
					task->wanted_count = 0;
					// hands the results to the services; those without one are asked for with the next ticket
					if (task->services_ticket->count <= SHORT_LIST_COUNT)
					{
						for (i = 0; i < task->services_ticket->count; i++)
						{
							k = find_service(task->services, task->services_ticket->ids[i]);
							task->services[k].result = task->services_ticket->results[i];
							if (task->services[k].result == SERVICE_PENDING)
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
						for (i = 0; i < SHORT_LIST_COUNT; i++)
						{
							if (ticket->short_ids[i] != 0)
							{
								k = find_service(task->services, ticket->short_ids[i]);
								task->services[k].result = ticket->results[i];
								if (task->services[k].result == SERVICE_PENDING)
									task->wanted[task->wanted_count++] = task->services[k].id;
								else if (task->services[k].result == 0)
								{
									task->services[k].port = ticket->short_ports[i];
									task->services[k].address = ticket->address;
									task->services[k].ticket = ticket;
								}
							}
						}
						for (i = 0; i < LONG_LIST_COUNT; i++)
						{
							if (ticket->long_ids[i] != 0)
							{
								k = find_service(task->services, ticket->long_ids[i]);
								task->services[k].result = ticket->long_results[i];
								if (task->services[k].result == SERVICE_PENDING)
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

					// the numbers for the exchange of keys. A change keeps those of the ticket that it replaces
					s_session *session = &task->services_ticket->session;
					memcpy(session->key, task->services_ticket->key, sizeof(session->key));
					session->index = task->ticket_count;
					session->ticket_size = (byte *)task->services_ticket->ticket_size + TICKET_EXTRA_SIZE;
					if (task == change)
					{
						for (i = 0; i < SERVICE_PLACES; i++)
						{
							if (services[i].ticket != 0 && services[i].ticket->session.index == session->index)
							{
								memcpy(session->private_number, services[i].ticket->session.private_number, sizeof(session->private_number));
								memcpy(session->public_number, services[i].ticket->session.public_number, sizeof(session->public_number));
								break;
							}
						}
					}
					if (task == logon || i == SERVICE_PLACES)
					{
						network_random_bytes(session->private_number, sizeof(session->private_number));
						if (!function_36d206(session->public_number, g_exchange_base, session->private_number, g_exchange_prime, EXCHANGE_COUNT))
						{
							task->status = ONLINE_UNEXPECTED;
							goto done;
						}
					}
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
									marks.bytes[i] = (byte)((task->users[i].flags & SESSION_USER_FLAGS) | (j << SESSION_PLACE_SHIFT) | SESSION_USER_HERE);
									break;
								}
							}
						}
					}
					session->users = marks.value;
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
						task->state = LOGON_TAKE_SERVICES;
					again = 1;
					break;
				}
				else if (FAILED(result))
				{
					if (result == LOGON_ACCOUNT_OUTDATED)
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
							task->state = LOGON_START_ACCOUNT;
							again = 1;
							break;
						}
						else
						{
							task->refused_console = 1;
							task->status = LOGON_ACCOUNT_OUTDATED;
							goto done;
						}
					}
					else if (result == LOGON_NOT_SAVED)
					{
						task_close(task->services_task);
						task->services_task = 0;
						logon_drop_tickets(task);
						task->saved_services = 0;
						task->state = LOGON_START_TICKET;
						again = 1;
						break;
					}
					else if (result == LOGON_TICKET_REFUSED)
					{
						task_close(task->services_task);
						task->services_task = 0;
						if (task->saved_ticket)
						{
							// once more with a new ticket for users and console
							logon_drop_tickets(task);
							task->saved_ticket = 0;
							task->saved_services = 0;
							task->state = LOGON_START_TICKET;
							again = 1;
							break;
						}
						else
						{
							task->status = LOGON_SERVICES_FAILED;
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
			case LOGON_TAKE_SERVICES:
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
								user_marks[i] |= USER_REFUSED;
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
				network_set_send_rate(limits & 0xffffff00, limits & 0xff);
				if (task == change)
				{
					// the services must be the same for the new users; they keep their addresses and get the new tickets
					for (i = 0; i < SERVICE_PLACES; i++)
					{
						if (SUCCEEDED(services[i].result) && FAILED(task->services[i].result))
						{
							task->status = ONLINE_CHANGE_FAILED;
							goto done;
						}
					}
					network_hold(1);
					for (i = 0; i < SERVICE_PLACES; i++)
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
						ids[i] = (task->users[i].flags & GUEST_NUMBER) ? 0 : task->users[i].id;
					for (i = 0; i < 4; i++)
						feedback_forget_sent(i);
					if (!network_change_users(ids))
					{
						task->status = ONLINE_CHANGE_FAILED;
						goto done;
					}
					task->result = ONLINE_USERS_CHANGING;
					if (logon->event != 0)
						for (i = 0; i < 4; i++)
							if (players[i].messages != 0)
								players[i].messages->event_number = network_add_notice_event(i, logon->event);
					events.events_change_players(kept_users, task->users);
					task->gateway_state = LOGON_STEP_RUNNING;
					task->state = LOGON_GATEWAY;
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
					for (i = 0; i < SERVICE_PLACES; i++)
					{
						dword id, remote;
						if ((id = services[i].id) != 0 && (remote = services[i].address) != 0 && services[i].result == 0)
						{
							dword address;
							if (network_address_for_server(remote, id, &address) != 0)
							{
								result = LOGON_GATEWAY_FAILED;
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
						ids[i] = (task->users[i].flags & GUEST_NUMBER) ? 0 : task->users[i].id;
					dword address = SUCCEEDED(service_get_info(SERVICE_PRESENCE, &info)) ? info.address : 0;
					if (address == 0)
						address = SUCCEEDED(service_get_info(SERVICE_SIGNATURES, &info)) ? info.address : 0;
					network_log_on(address, ids, task->event);
					if (address == 0)
					{
						// no server to be connected to all the time
						task->state = LOGON_ASK_KEY;
						again = 1;
					}
					else
					{
						if (task->event != 0)
							for (i = 0; i < 4; i++)
								if (players[i].messages != 0)
									players[i].messages->event_number = network_add_notice_event(i, task->event);
						task->gateway_state = LOGON_STEP_RUNNING;
						task->state = LOGON_GATEWAY;
					}
				}
				// for this result of the presence service the lists of messages are fetched anew
				if (service_get_info(SERVICE_PRESENCE, &info) == SERVICE_ERROR_1101)
					for (i = 0; i < 4; i++)
						if (players[i].messages != 0)
							players[i].flags |= PLAYER_READ_MESSAGES;
				break;
			}
			case LOGON_GATEWAY:
			{
				dword gateway = network_poll_logon(0, 0);
				if (gateway == GATEWAY_LOST)
				{
					task->gateway_state = LOGON_STEP_FAILED;
					if (!task->reconnected)
					{
						// perhaps a saved ticket was no good: once more with new ones
						task->reconnected = 1;
						network_log_off();
						for (i = 0; i < 4; i++)
							if (players[i].messages != 0)
								players[i].messages->event_number = 0;
						task->saved_services = 0;
						task->state = LOGON_START_SERVICES;
						again = 1;
						break;
					}
					else
					{
						task->status = task == logon ? LOGON_GATEWAY_FAILED : ONLINE_CHANGE_FAILED;
						goto done;
					}
				}
				else if (gateway == GATEWAY_ON)
				{
					task->gateway_state = LOGON_STEP_DONE;
					if (SUCCEEDED(service_get_info(SERVICE_PRESENCE, &info)))
					{
						task->presence_state = LOGON_STEP_RUNNING;
						task->state = LOGON_PRESENCE;
					}
					else
						task->state = LOGON_ASK_KEY;
					again = 1;
					break;
				}
				goto done;
			}
			case LOGON_PRESENCE:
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
						task->presence_state = LOGON_STEP_DONE;
						task->state = LOGON_ASK_KEY;
						again = 1;
					}
					else if (result == PRESENCE_ERROR_2005)
					{
						network_log_off();
						services_file_delete();
						if (task == logon)
						{
							for (i = 0; i < 4; i++)
								if (players[i].messages != 0)
									players[i].messages->event_number = 0;
							task->presence_state = LOGON_STEP_FAILED;
							task->error = PRESENCE_ERROR_2005;
							task->status = ONLINE_CONNECTION_LOST;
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
							task->presence_state = LOGON_STEP_FAILED;
							task->error = PRESENCE_ERROR_2005;
							task->status = ONLINE_CHANGE_FAILED;
							goto done;
						}
					}
					else
					{
						task->presence_state = LOGON_STEP_FAILED;
						task->error = result;
						if (task == change)
						{
							for (i = 0; i < 4; i++)
								task->user_results[i] = task->users[i].result;
							task->status = ONLINE_CHANGE_FAILED;
							network_log_off();
							for (i = 0; i < 4; i++)
								if (players[i].messages != 0)
									players[i].messages->event_number = 0;
							goto done;
						}
						else
						{
							task->status = result == PRESENCE_ERROR_2001 ? ONLINE_PRESENCE_REFUSED : LOGON_PRESENCE_FAILED;
							goto done;
						}
					}
					break;
				case GATEWAY_LOST:
					if (reason == CLOSE_REASON_2 && task == logon)
					{
						services_file_delete();
						task->status = ONLINE_CLOSED_BY_SERVER;
					}
					else
						task->status = ONLINE_CONNECTION_LOST;
					goto done;
				}
				break;
			}
			case LOGON_ASK_KEY:
			{
				task->key_request = 0;
				long k = find_service(task->services, SERVICE_SIGNATURES);
				if (task != change && k != -1)
				{
					i = KEY_ANSWER_ROOM;          // i holds the size of the answer here
					if (FAILED(web_request_send(SERVICE_SIGNATURES, 0, "/xsig/GetSigningKey.ashx", 0, &i, 0, 0, (const byte *)&i, 0, KEY_TIMEOUT, task->event, 1, &task->key_request)))
					{
						services[k].result = ONLINE_CANNOT_LOG_ON;
						task->key_request = 0;
						again = 1;
					}
				}
				else
					again = 1;
				task->state = LOGON_KEY;          // also without a request: that state goes on to the next one
				break;
			}
			case LOGON_KEY:
				if (task->key_request != 0)
				{
					result = task_continue(task->key_request);
					if (result == 0)
						break;
					if (result == ONLINE_DONE)
					{
						byte *data;
						web_request_get_results(task->key_request, &data, &i, 0, 0, 0, 0);
						memcpy(&signing_key, data, sizeof(signing_key));
						result = 0;
						signing_key_known = 1;
					}
					else
						result = ONLINE_CANNOT_LOG_ON;
					services[find_service(task->services, SERVICE_SIGNATURES)].result = result;
					task_close(task->key_request);
					task->key_request = 0;
					again = 1;
				}
				else
				{
					task->state = LOGON_PROBE;
					again = 1;
				}
				break;
			case LOGON_PROBE:
			{
				union { byte bytes[4]; dword value; } address = { 0 };
				dword close = 0;
				value = 0;
				for (long k = 0; k < SERVICE_PLACES; k++)
				{
					if (services[k].id == SERVICE_PROBE)
					{
						if (FAILED(services[k].result))
							break;
						address.value = services[k].address;
						close = services[k].ticket->count == 1;
					}
					else if (SUCCEEDED(services[k].result))
						value = 1;
				}
				// value: another service is there, too
				if (address.value != 0 && value && network_test_router(address.value, close) == ROUTER_TEST_RUNNING)
				{
					// not known yet: look again at once
					function_2d61cb(task->event);
					break;
				}
				if (task == logon)
					task->status = ONLINE_LOGGED_ON;
				else
				{
					function_2d61cb(logon->event);
					task->status = ONLINE_USERS_CHANGED;
				}
				// from now on the title sees these users
				memcpy(users, task->users, sizeof(users));
				online_users = users;
				task->state = LOGON_OVER;
				break;
			}
			case LOGON_OVER:
				if (task == logon && SUCCEEDED(task->status))
				{
					reason = 0;
					switch (network_poll_logon(0, &reason))
					{
					case GATEWAY_LOST:
						if (reason == CLOSE_REASON_2 && task == logon)
						{
							services_file_delete();
							task->status = ONLINE_CLOSED_BY_SERVER;
							goto done;
						}
						else
							task->status = ONLINE_CONNECTION_LOST;
						goto done;
					case GATEWAY_ON:
						if (task->change_waits == 1)
						{
							task->change_waits = 0;
							if (change != 0 && change->event != task->event)
								function_2d61cb(change->event);          // SetEvent
						}
						if (change == 0 || change->state == LOGON_OVER)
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
		if ((task->status & 0xffffff00) == LOGON_DETAILS)
			task->result = ONLINE_CANNOT_LOG_ON;
		task->state = LOGON_OVER;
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
