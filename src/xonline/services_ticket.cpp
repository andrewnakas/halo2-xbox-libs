// Online library: the ticket for the services of a logon. One ticket is good for several services, and has a result for each of them. The
// logon calls services_ticket_start, then services_ticket_continue until it is done, and services_ticket_get_result; it starts again for
// the services whose result is SERVICE_PENDING. The states are those of console_ticket.cpp, but here one request is enough. It shows the
// ticket for users and console, and what stands in the messages is in kerberos_requests.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define SERVER_FOR_SERVICES       2        // place in c_client.servers
#define SERVICES_TICKET_DATA_SIZE 0x528    // bytes of an s_services_ticket from address to the end: the data of its record

// Hands over the ticket of the services if the task is done, else 0, and says whether it is a saved one. Returns the result of the task.
// @retail 0x3a0ea2
HRESULT c_client::services_ticket_get_result(s_services_task *task, s_services_ticket **ticket, dword *cached)
{
	if (task->result == ONLINE_DONE)
	{
		*cached = task->from_file;
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

// Sends the request for the services as a datagram and sets the time until when to wait for the answer. Each try goes to the next address
// of the server. Fails with ONLINE_NO_MEMORY if the message cannot be built, with LOGON_SERVICES_FAILED if it cannot be sent.
// @retail 0x3a2b04
HRESULT c_client::services_ticket_send(s_services_task *task)
{
	byte data[TICKET_MESSAGE_SIZE];
	dword size = sizeof(data);

	HRESULT result = services_ticket_encode_request(task->console_ticket, data, &size, task->ticket);
	if (FAILED(result))
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
	}
	else
	{
		s_socket_address address;
		address.family = AF_INET;
		address.address = task->addresses->list[task->attempt % task->addresses->count];
		address.port = PORT_KERBEROS;
		s_buffer buffer;
		buffer.size = size;
		buffer.data = data;
		task->send.event = task->event;
		if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == SOCKET_ERROR)
		{
			current->services_state = REQUEST_NOT_SENT;
			current->error = WSAGetLastError();
			result = LOGON_SERVICES_FAILED;
		}
		else
		{
			current->services_state = REQUEST_SENT;
			task->deadline = GetTickCount() + g_online_ticket_timeouts[task->attempt];
			network_set_timer(&task->timer, task->event, g_online_ticket_timeouts[task->attempt]);
		}
	}
	return result;
}

// The next step. With `file_only` only a saved ticket will do, and only as long as less than half of its life is over; else the result is
// LOGON_NOT_SAVED. Without it the file is searched as well, but a ticket from it only stands in if the servers fail (old_ticket), and
// only one past half of its life is kept for that, as in the original. The request is repeated after two seconds without an answer, six
// tries in all, and up to twice if our clock was wrong. A new ticket goes into the file if none of its services was refused.
// Returns 0 while it runs, then ONLINE_DONE or the error: LOGON_TICKET_REFUSED if the server does not take the ticket for users and
// console any more, what the ticket says about all services together, LOGON_SERVICES_TIMEOUT, LOGON_SERVICES_FAILED, ONLINE_NO_MEMORY
// or an error of the look-up.
// @retail 0x3a2c1d
HRESULT c_client::services_ticket_continue(s_services_task *task)
{
	HRESULT result;
	int64 now;

	if (task->lookup.server != 0)
	{
		task->lookup_result = server_lookup_continue(&task->lookup);
		if (task->lookup_result == ONLINE_DONE)
		{
			server_lookup_get_result(&task->lookup, &task->addresses);
			current->services_lookup = LOGON_STEP_DONE;
		}
	}
	long again;
	do
	{
		again = 0;
		switch (task->state)
		{
		case TICKET_SEARCH_FILE:
			if (services_file_state == CACHE_OPENING)
				break;                 // logon_continue drives the opening
			if (services_file_state != CACHE_OPEN && services_file_state != CACHE_STORED)
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
				break;
			}
			current->services_cache = SAVED_SEARCHED;
			memset(&task->query, 0, sizeof(task->query));
			task->query.data_size = SERVICES_TICKET_DATA_SIZE;
			task->query.data = &task->ticket->address;
			task->query.key = task->ticket;
			if (SUCCEEDED(cache_find(services_file, &task->query)) && task->query.found)
			{
				get_system_time_3303f3(&now);
				if (task->ticket->end < now)
				{
					cache_remove(services_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
				else if (task->query.pending)
				{
					task->state = FAILED(cache_read(services_file, services_file_task, &task->query)) ? TICKET_NOT_SAVED : TICKET_READ_FILE;
					again = 1;
				}
				else if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					s_services_ticket *ticket = task->ticket;
					if (TICKET_IS_OLD(ticket, now))
					{
						if (task->file_only)
						{
							task->state = TICKET_NOT_SAVED;
							again = 1;
						}
						else
						{
							s_services_ticket *new_ticket = task->new_ticket;
							task->new_ticket = 0;
							task->old_ticket = ticket;
							task->ticket = new_ticket;
							current->services_cache = SAVED_NOT_WANTED;
							task->state = TICKET_ASK;
							again = 1;
						}
					}
					else if (task->file_only)
					{
						current->services_cache = SAVED_USED;
						task->from_file = 1;
						task->result = ONLINE_DONE;
					}
					else
					{
						current->services_cache = SAVED_NOT_WANTED;
						task->state = TICKET_ASK;
						again = 1;
					}
				}
				else
				{
					cache_remove(services_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
			}
			else
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
			}
			break;
		case TICKET_READ_FILE:
			// as in the original `now` is set only if TICKET_SEARCH_FILE ran in the same call; after a wait the age below is measured with
			// what is on the stack
			result = task_continue(services_file_task);
			if (result == ONLINE_DONE)
			{
				if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					s_services_ticket *ticket = task->ticket;
					if (TICKET_IS_OLD(ticket, now))
					{
						if (task->file_only)
						{
							task->state = TICKET_NOT_SAVED;
							again = 1;
						}
						else
						{
							s_services_ticket *new_ticket = task->new_ticket;
							task->new_ticket = 0;
							task->old_ticket = ticket;
							task->ticket = new_ticket;
							current->services_cache = SAVED_NOT_WANTED;
							task->state = TICKET_ASK;
							again = 1;
						}
					}
					else if (task->file_only)
					{
						current->services_cache = SAVED_USED;
						task->from_file = 1;
						task->result = ONLINE_DONE;
						services_file_dirty = 1;
					}
					else
					{
						current->services_cache = SAVED_NOT_WANTED;
						task->state = TICKET_ASK;
						again = 1;
					}
				}
				else
				{
					cache_remove(services_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
			}
			else if (FAILED(result))
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
			}
			break;
		case TICKET_NOT_SAVED:
			if (task->file_only)
				current->services_cache = SAVED_MISSING;
			else
				current->services_cache = SAVED_NOT_WANTED;
			// goes on
		case TICKET_ASK:
			if (task->file_only || task->console_ticket == 0)
			{
				task->result = LOGON_NOT_SAVED;
				goto done;
			}
			if (FAILED(task->lookup_result))
			{
				current->services_lookup = LOGON_STEP_FAILED;
				task->result = task->lookup_result;
				goto done;
			}
			else if (task->lookup_result == ONLINE_DONE)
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
				result = socket_transfer_start(&task->receive, 0);
				if (FAILED(result))
				{
					current->services_state = REQUEST_NOT_SENT;
					current->error = result;
					task->result = LOGON_SERVICES_FAILED;
					goto done;
				}
				task->state = TICKET_ANSWER;
			}
			break;
		case TICKET_ANSWER:
			result = task_continue(&task->receive);
			if (result == ONLINE_DONE)
			{
				dword size = 0;
				socket_transfer_get_result(&task->receive, &size, 0, 0);
				result = services_ticket_decode_reply(task->console_ticket, task->reply, size, task->ticket);
				if ((result & 0xffff) == KRB_AP_ERR_SKEW)
				{
					// the answer has set the clock
					if (task->refused < TICKET_REPETITIONS)
					{
						task->refused++;
						task->state = TICKET_ASK;
						again = 1;
						break;
					}
					current->services_state = REQUEST_REFUSED;
					current->error = result;
					task->result = LOGON_SERVICES_FAILED;
					goto done;
				}
				else if (result == NOT_ACCEPTED)
				{
					// not for us, or damaged: wait for another one
					result = socket_transfer_start(&task->receive, 0);
					if (FAILED(result))
					{
						current->services_state = REQUEST_NOT_SENT;
						current->error = result;
						task->result = LOGON_SERVICES_FAILED;
						goto done;
					}
				}
				else if (result == NOT_BUILT)
				{
					current->services_state = REQUEST_NO_MEMORY;
					task->result = ONLINE_NO_MEMORY;
				}
				else if (FAILED(result))
				{
					current->services_state = REQUEST_REFUSED;
					current->error = result;
					if ((result & 0xffff) == KDC_ERR_TGT_REVOKED || (result & 0xffff) == KRB_AP_ERR_TKT_EXPIRED || (result & 0xffff) == KRB_AP_ERR_BAD_INTEGRITY)
						task->result = LOGON_TICKET_REFUSED;
					else
						task->result = LOGON_SERVICES_FAILED;
				}
				else if (FAILED(task->ticket->status))
				{
					current->services_state = REQUEST_REFUSED;
					current->error = task->ticket->status;
					task->result = task->ticket->status;
				}
				else
				{
					current->services_state = REQUEST_DONE;
					task->result = ONLINE_DONE;
					task->state = TICKET_DONE;
					again = 1;
					break;
				}
				goto done;
			}
			else if (FAILED(result))
			{
				current->services_state = REQUEST_NOT_RECEIVED;
				current->error = result;
				task->result = LOGON_SERVICES_FAILED;
				goto done;
			}
			else if (GetTickCount() >= task->deadline)
			{
				task->attempt++;
				if (task->attempt >= g_online_ticket_tries)
				{
					current->services_state = REQUEST_TIMED_OUT;
					task->result = LOGON_SERVICES_TIMEOUT;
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
		case TICKET_DONE:
			if (task->result == ONLINE_DONE && !task->from_file && !task->stored &&
				(services_file_state == CACHE_OPEN || services_file_state == CACHE_STORED || services_file_state == CACHE_SAVED))
			{
				long incomplete = 0;
				dword i;
				if (task->ticket->count <= SHORT_LIST_COUNT)
				{
					for (i = 0; i < task->ticket->count; i++)
						if (FAILED(task->ticket->results[i]))
							incomplete = 1;
				}
				else
				{
					for (i = 0; i < SHORT_LIST_COUNT + LONG_LIST_COUNT; i++)      // long_results stand right behind results
						if (FAILED(task->ticket->results[i]))
							incomplete = 1;
				}
				if (!incomplete)
				{
					memcpy(&saved_services_ticket, task->ticket, sizeof(saved_services_ticket));
					ticket_key_cipher(saved_services_ticket.key, saved_services_ticket.digest);
					if (SUCCEEDED(cache_store(services_file, services_file_task, &saved_services_ticket, &saved_services_ticket.address, 1)))
					{
						services_file_state = CACHE_STORING;
						services_file_dirty = 1;
					}
				}
				task->stored = 1;
			}
			break;
		}
	}
	while (again);
done:
	if (task->result != 0)
	{
		task->state = TICKET_DONE;
		if (FAILED(task->result) && !current->new_tickets && task->old_ticket != 0)
		{
			// the saved ticket stands in
			current->services_cache = SAVED_USED;
			if (task->ticket != 0)
			{
				heap_free(task->ticket);
				task->ticket = 0;
			}
			task->ticket = task->old_ticket;
			task->old_ticket = 0;
			task->from_file = 1;
			task->result = ONLINE_DONE;
		}
	}
	return task->result;
}

// Clean-up: gives up look-up and request, and frees the tickets that nobody has taken.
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
	network_set_timer(&task->timer, 0, NEVER);
	heap_free(task);
}

// Starts to get the ticket for a list of services, with `file_only` only from the file; else `console_ticket` is needed, which stays with
// the caller. Fails with ONLINE_NO_MEMORY only (then the tickets made so far stay in the heap, as in the original); what goes wrong in
// the first step comes from services_ticket_continue. A list of more than 12 may have at most four that are not below 0x100 or find no
// place among the first 12; that is not checked.
// @retail 0x3a346d
HRESULT c_client::services_ticket_start(s_ticket *console_ticket, const dword *services, dword count, dword file_only, void *event, s_services_task **out)
{
	HRESULT result;
	dword i;
	s_services_task *task = (s_services_task *)heap_allocate_cleared(sizeof(s_services_task), SERVICES_TASK_TAG);
	if (task == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task_init(task);
	task->result = 0;
	task->event = event;
	task->file_only = file_only;
	task->run = &c_client::services_ticket_continue;
	task->cleanup = &c_client::services_ticket_free;
	task->console_ticket = console_ticket;
	task->ticket = (s_services_ticket *)heap_allocate_cleared(sizeof(s_services_ticket), SERVICES_TICKET_TAG);
	if (task->ticket == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task->new_ticket = (s_services_ticket *)heap_allocate_cleared(sizeof(s_services_ticket), SERVICES_TICKET_TAG);
	if (task->new_ticket == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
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
	if (count <= SHORT_LIST_COUNT)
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
			if (services[i] < 0x100 && short_count < SHORT_LIST_COUNT)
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
	result = 0;
	task->ticket->count = count;
	task->new_ticket->count = count;
	if (console_ticket != 0)
	{
		task->lookup_result = server_lookup_start(SERVER_FOR_SERVICES, event, &task->lookup);
		current->services_lookup = LOGON_STEP_RUNNING;
	}
	task->state = TICKET_SEARCH_FILE;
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
