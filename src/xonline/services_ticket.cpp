// Online library: the ticket for the services of a logon. One ticket is good for several services, and has a result for each of them. The
// logon calls services_ticket_start, then services_ticket_continue until it is done, and services_ticket_get_result; it starts again for
// the services whose result is k_service_pending. The states are those of console_ticket.cpp, but here one request is enough, and the
// look-up of the server goes on while the file is searched. The request shows the ticket for users and console; what is in the messages
// is in kerberos_requests.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define k_services_ticket_data_size 0x528    // bytes of an s_services_ticket from address to the end: the data of its record

// Hands over the ticket of the services if the task has ended well, and says in `cached` whether it is a saved one; else the ticket is 0, and
// `cached` stays as it was. Returns the result of the task.
// @retail 0x3a0ea2
HRESULT c_client::services_ticket_get_result(s_services_task *task, s_services_ticket **ticket, dword *cached)
{
	if (task->result == k_online_done)
	{
		*cached = task->from_file;
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

// Sends the request for a services ticket in a datagram and sets the deadline for the reply. A timeout advances the task to the
// next server address. A retry after a clock error uses the same address. An ignored reply only restarts the receive.
// Returns k_online_no_memory if the message cannot be built or k_logon_services_failed if it cannot be sent.
// @retail 0x3a2b04
HRESULT c_client::services_ticket_send(s_services_task *task)
{
	byte data[k_ticket_message_size];
	dword size = sizeof(data);

	HRESULT result = services_ticket_encode_request(task->console_ticket, data, &size, task->ticket);
	if (FAILED(result))
	{
		current->no_memory = 1;
		result = k_online_no_memory;
	}
	else
	{
		s_socket_address address;
		address.family = AF_INET;
		address.address = task->addresses->addresses[task->attempt % task->addresses->count];
		address.port = k_port_kerberos;
		s_buffer buffer;
		buffer.size = size;
		buffer.data = data;
		task->send.event = task->event;
		if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == SOCKET_ERROR)
		{
			current->services_state = k_request_not_sent;
			current->error = WSAGetLastError();
			result = k_logon_services_failed;
		}
		else
		{
			current->services_state = k_request_sent;
			task->deadline = GetTickCount() + g_online_ticket_timeouts[task->attempt];
			network_set_timer(&task->timer, task->event, g_online_ticket_timeouts[task->attempt]);
		}
	}
	return result;
}

// Decides about a saved ticket whose key fits. It is old if more than half of its life has passed. With `file_only` it is taken, but an old one
// counts as missing. Without it a new one is asked for in any case, and only an old one is kept, to stand in if that fails. `from_disk`: it
// was read from the disk, not found in memory; if it is taken then, the file is saved later, as it has a new latest entry. Returns 1 if the
// task goes on at once.
__forceinline long judge_saved_ticket(c_client *client, s_services_task *task, int64 now, long from_disk)
{
	s_services_ticket *ticket = task->ticket;
	if (TICKET_IS_OLD(ticket, now))
	{
		if (task->file_only)
			task->state = k_ticket_not_saved;
		else
		{
			s_services_ticket *new_ticket = task->new_ticket;
			task->new_ticket = 0;
			task->old_ticket = ticket;
			task->ticket = new_ticket;
			client->current->services_cache = k_saved_not_wanted;
			task->state = k_ticket_ask;
		}
		return 1;
	}
	if (task->file_only)
	{
		client->current->services_cache = k_saved_used;
		task->from_file = 1;
		task->result = k_online_done;
		if (from_disk)
			client->services_file_dirty = 1;
		return 0;
	}
	client->current->services_cache = k_saved_not_wanted;
	task->state = k_ticket_ask;
	return 1;
}

// Checks the key of a saved ticket: if it fits judge_saved_ticket decides about it, else the entry leaves the file.
#define CHECK_SAVED_TICKET(from_disk) \
	if (ticket_key_decipher(task->ticket->key, task->ticket->digest)) \
	{ \
		again = judge_saved_ticket(this, task, now, from_disk); \
	} \
	else \
	{ \
		cache_remove(services_file, &task->query); \
		task->state = k_ticket_not_saved; \
		again = 1; \
	}

// Lets the task do its next step: the search in the file, the request, or saving what it has brought. With `file_only` only a saved ticket will
// do, and only as long as not more than half of its life has passed; else the result is k_logon_not_saved. Without it the file is searched as
// well, but a ticket from it only stands in if the task fails and the logon need not have new tickets (old_ticket). Only one past half of its
// life is kept for that: a newer one is taken by a task with `file_only`, which the logon mostly tries first. The request is repeated after two
// seconds without an answer, six tries in all; at most twice it is sent once more because our clock was wrong, which does not count as a try.
// Without a ticket for users and console none can be made: k_logon_not_saved, too. A new ticket goes into the file if that is open and none of
// the services was refused; an error in saving it is not told.
//
// Returns 0 while it runs, then k_online_done or the error: k_logon_ticket_refused if the server does not take the ticket for users and
// console anymore, what the ticket says about all services together, k_logon_services_timeout, k_logon_services_failed, k_online_no_memory
// or an error of the look-up.
// @retail 0x3a2c1d
HRESULT c_client::services_ticket_continue(s_services_task *task)
{
	HRESULT result;
	int64 now;

	// beside the states: the look-up of the server, whose addresses k_ticket_ask waits for
	if (task->lookup.server != 0)
	{
		task->lookup_result = server_lookup_continue(&task->lookup);
		if (task->lookup_result == k_online_done)
		{
			server_lookup_get_result(&task->lookup, &task->addresses);
			current->services_lookup = k_logon_step_done;
		}
	}
	long again;
	do
	{
		again = 0;
		switch (task->state)
		{
		case k_ticket_search_file:
			// looks in the file for a ticket of the same users, console, title and services. An entry whose time has ended or whose key does
			// not fit is removed; one that is not in memory yet is read first
			if (services_file_state == k_cache_opening)
				break;                 // logon_continue drives the opening
			if (services_file_state != k_cache_open && services_file_state != k_cache_stored)
			{
				task->state = k_ticket_not_saved;
				again = 1;
				break;
			}
			current->services_cache = k_saved_searched;
			memset(&task->query, 0, sizeof(task->query));
			task->query.data_size = k_services_ticket_data_size;
			task->query.data = &task->ticket->address;
			task->query.key = task->ticket;
			if (SUCCEEDED(cache_find(services_file, &task->query)) && task->query.found)
			{
				GetSystemTimeAsFileTime(&now);
				if (task->ticket->end < now)
				{
					cache_remove(services_file, &task->query);
					task->state = k_ticket_not_saved;
					again = 1;
				}
				else if (task->query.pending)
				{
					task->state = FAILED(cache_read(services_file, services_file_task, &task->query)) ? k_ticket_not_saved : k_ticket_read_file;
					again = 1;
				}
				else
					CHECK_SAVED_TICKET(0);
			}
			else
			{
				task->state = k_ticket_not_saved;
				again = 1;
			}
			break;
		case k_ticket_read_file:
			// waits until the entry is read, then does the same with it. As in the original the time is not asked for after a
			// saved ticket was read, though console_ticket_continue asks for it there: `now` has a value only if
			// k_ticket_search_file ran in the same call, and after a wait chance decides whether the ticket counts as old.
			result = task_continue(services_file_task);
			if (result == k_online_done)
			{
				CHECK_SAVED_TICKET(1);
			}
			else if (FAILED(result))
			{
				task->state = k_ticket_not_saved;
				again = 1;
			}
			break;
		case k_ticket_not_saved:
			// there is none, or none that can be used
			if (task->file_only)
				current->services_cache = k_saved_missing;
			else
				current->services_cache = k_saved_not_wanted;
			// falls through to the next case
		case k_ticket_ask:
			// asks the server as soon as the look-up has its addresses, then starts to receive the answer
			if (task->file_only || task->console_ticket == 0)
			{
				task->result = k_logon_not_saved;
				goto done;
			}
			if (FAILED(task->lookup_result))
			{
				current->services_lookup = k_logon_step_failed;
				task->result = task->lookup_result;
				goto done;
			}
			else if (task->lookup_result == k_online_done)
			{
				if (task->buffer.size == 0)
				{
					task->buffer.data = task->reply;
					task->buffer.size = sizeof(task->reply);
					socket_transfer_init(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
				}
				result = services_ticket_send(task);
				if (FAILED(result))
				{
					task->result = result;
					goto done;
				}
				result = socket_transfer_start(&task->receive, k_socket_receive);
				if (FAILED(result))
				{
					current->services_state = k_request_not_sent;
					current->error = result;
					task->result = k_logon_services_failed;
					goto done;
				}
				task->state = k_ticket_answer;
			}
			break;
		case k_ticket_answer:
			// Wait for a reply. If the decoder returns k_not_accepted, wait for another reply with the same deadline.
			// A timeout advances the request to the next server address if any tries remain.
			result = task_continue(&task->receive);
			if (result == k_online_done)
			{
				dword size = 0;
				socket_transfer_get_result(&task->receive, &size, 0, 0);
				result = services_ticket_decode_reply(task->console_ticket, task->reply, size, task->ticket);
				if (SERVER_ERROR(result) == KRB_AP_ERR_SKEW)
				{
					// the answer has set the clock: once more to the same address
					if (task->repetitions < k_ticket_repetitions)
					{
						task->repetitions++;
						task->state = k_ticket_ask;
						again = 1;
						break;
					}
					current->services_state = k_request_refused;
					current->error = result;
					task->result = k_logon_services_failed;
					goto done;
				}
				else if (result == k_not_accepted)
				{
					// not for us, or damaged: wait for another one
					result = socket_transfer_start(&task->receive, k_socket_receive);
					if (FAILED(result))
					{
						current->services_state = k_request_not_sent;
						current->error = result;
						task->result = k_logon_services_failed;
						goto done;
					}
				}
				else if (result == k_not_built)
				{
					current->services_state = k_request_no_memory;
					task->result = k_online_no_memory;
				}
				else if (FAILED(result))
				{
					current->services_state = k_request_refused;
					current->error = result;
					if (SERVER_ERROR(result) == KDC_ERR_TGT_REVOKED || SERVER_ERROR(result) == KRB_AP_ERR_TKT_EXPIRED
						|| SERVER_ERROR(result) == KRB_AP_ERR_BAD_INTEGRITY)
						task->result = k_logon_ticket_refused;
					else
						task->result = k_logon_services_failed;
				}
				else if (FAILED(task->ticket->status))
				{
					current->services_state = k_request_refused;
					current->error = task->ticket->status;
					task->result = task->ticket->status;
				}
				else
				{
					current->services_state = k_request_done;
					task->result = k_online_done;
					task->state = k_ticket_done;
					again = 1;
					break;
				}
				goto done;
			}
			else if (FAILED(result))
			{
				current->services_state = k_request_not_received;
				current->error = result;
				task->result = k_logon_services_failed;
				goto done;
			}
			else if (GetTickCount() >= task->deadline)
			{
				task->attempt++;
				if (task->attempt >= g_online_ticket_tries)
				{
					current->services_state = k_request_timed_out;
					task->result = k_logon_services_timeout;
					goto done;
				}
				else
				{
					result = services_ticket_send(task);
					if (FAILED(result))
					{
						task->result = result;
						goto done;
					}
				}
			}
			break;
		case k_ticket_done:
			// Try to save a new ticket at most once, and only if none of its services has an error.
			// Mark the check complete even if a service fails or cache_store returns an error.
			if (task->result == k_online_done && !task->from_file && !task->store_checked &&
				(services_file_state == k_cache_open || services_file_state == k_cache_stored || services_file_state == k_cache_saved))
			{
				long incomplete = 0;
				dword i;
				if (task->ticket->count <= k_short_list_count)
				{
					for (i = 0; i < task->ticket->count; i++)
						if (FAILED(task->ticket->results[i]))
							incomplete = 1;
				}
				else
				{
					for (i = 0; i < k_short_list_count + k_long_list_count; i++)      // long_results are right after results
						if (FAILED(task->ticket->results[i]))
							incomplete = 1;
				}
				if (!incomplete)
				{
					memcpy(&saved_services_ticket, task->ticket, sizeof(saved_services_ticket));
					ticket_key_cipher(saved_services_ticket.key, saved_services_ticket.digest);
					if (SUCCEEDED(cache_store(services_file, services_file_task, &saved_services_ticket, &saved_services_ticket.address, k_save_now)))
					{
						services_file_state = k_cache_storing;
						services_file_dirty = 1;
					}
				}
				task->store_checked = 1;
			}
			break;
		}
	}
	while (again);
done:
	if (task->result != 0)
	{
		task->state = k_ticket_done;
		if (FAILED(task->result) && !current->new_tickets && task->old_ticket != 0)
		{
			// the old saved ticket stands in
			current->services_cache = k_saved_used;
			if (task->ticket != 0)
			{
				heap_free(task->ticket);
				task->ticket = 0;
			}
			task->ticket = task->old_ticket;
			task->old_ticket = 0;
			task->from_file = 1;
			task->result = k_online_done;
		}
	}
	return task->result;
}

// Gives up look-up and request, and frees the tickets that were not taken over by the caller (cleanup function of the task).
// @retail 0x3a33f0
void c_client::services_ticket_free(s_services_task *task)
{
	if (task->lookup.server != 0)
		task_close(&task->lookup);
	if (current->socket != INVALID_SOCKET)
		cancel_socket_requests(current->socket);
	if (task->new_ticket != 0)
		heap_free(task->new_ticket);
	if (task->old_ticket != 0)
		heap_free(task->old_ticket);
	if (task->ticket != 0)
		heap_free(task->ticket);
	network_set_timer(&task->timer, 0, k_never);
	heap_free(task);
}

// Starts to get the ticket for a list of services, with `file_only` only from the file; else `console_ticket` is needed, which stays with
// the caller. Fails with k_online_no_memory only; what goes wrong in the first step comes from services_ticket_continue. As in the
// original the first of the two new tickets stays in the heap if there is no memory for the second. Of more than 12 services the first 12
// numbers below 0x100 go into short_ids and all others into long_ids, which has four places; that these are enough is not checked.
// @retail 0x3a346d
HRESULT c_client::services_ticket_start(s_ticket *console_ticket, const dword *services, dword count, dword file_only, void *event, s_services_task **out)
{
	HRESULT result;
	dword i;
	s_services_task *task = (s_services_task *)heap_allocate_cleared(sizeof(s_services_task), k_services_task_tag);
	if (task == 0)
	{
		current->no_memory = 1;
		result = k_online_no_memory;
		goto done;
	}
	task_init(task);
	task->result = 0;
	task->event = event;
	task->file_only = file_only;
	task->run = &c_client::services_ticket_continue;
	task->cleanup = &c_client::services_ticket_free;
	task->console_ticket = console_ticket;
	task->ticket = (s_services_ticket *)heap_allocate_cleared(sizeof(s_services_ticket), k_services_ticket_tag);
	if (task->ticket == 0)
	{
		current->no_memory = 1;
		result = k_online_no_memory;
		goto done;
	}
	task->new_ticket = (s_services_ticket *)heap_allocate_cleared(sizeof(s_services_ticket), k_services_ticket_tag);
	if (task->new_ticket == 0)
	{
		current->no_memory = 1;
		result = k_online_no_memory;
		goto done;
	}
	// both tickets get the key of the record in the file
	for (i = 0; i < user_count; i++)
	{
		task->ticket->user_ids[i] = user_list[i]->id;
		task->new_ticket->user_ids[i] = user_list[i]->id;
	}
	task->ticket->machine_id = machine.id;
	task->new_ticket->machine_id = machine.id;
	task->ticket->title_id = title_id;
	task->ticket->title_version = title_version;
	task->new_ticket->title_id = title_id;
	task->new_ticket->title_version = title_version;
	// the numbers of the services, in four bytes each, or most of them in one if there are many
	if (count <= k_short_list_count)
	{
		for (i = 0; i < count; i++)
		{
			task->ticket->ids[i] = services[i];
			task->new_ticket->ids[i] = services[i];
		}
	}
	else
	{
		dword short_count = 0;
		dword long_count = 0;
		for (i = 0; i < count; i++)
		{
			if (services[i] < 0x100 && short_count < k_short_list_count)
			{
				task->ticket->short_ids[short_count] = (byte)services[i];
				task->new_ticket->short_ids[short_count] = (byte)services[i];
				short_count++;
			}
			else
			{
				task->ticket->long_ids[long_count] = services[i];
				task->new_ticket->long_ids[long_count] = services[i];
				long_count++;
			}
		}
	}
	// starts to look for the server, if the ticket may come from there, and does the first step
	result = 0;
	task->ticket->count = count;
	task->new_ticket->count = count;
	if (console_ticket != 0)
	{
		task->lookup_result = server_lookup_start(k_server_for_services, event, &task->lookup);
		current->services_lookup = k_logon_step_running;
	}
	task->state = k_ticket_search_file;
	services_ticket_continue(task);
	*out = task;
done:
	if (FAILED(result))
	{
		*out = 0;
		if (task != 0)
		{
			if (task->lookup.server != 0)
				task_close(&task->lookup);
			heap_free(task);
		}
	}
	return result;
}
