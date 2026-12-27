// Online library: the ticket for the services of a logon.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Hands over the ticket of the services, and says whether it is a saved one.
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

// Sends the request for the services as a datagram. Each try goes to the next address of the server.
// @retail 0x3a2b04
HRESULT c_client::services_ticket_send(s_services_task *task)
{
	byte data[0x5c0];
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
		if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == -1)
		{
			current->services_state = REQUEST_NOT_SENT;
			current->error = WSAGetLastError();
			result = LOGON_SERVICES_FAILED;
		}
		else
		{
			current->services_state = REQUEST_SENT;
			task->deadline = function_3314b0() + g_online_ticket_timeouts[task->attempt];
			network_set_timer(&task->timer, task->event, g_online_ticket_timeouts[task->attempt]);
		}
	}
	return result;
}

// The same for the ticket of the services. A new one is saved only if all of its services were granted.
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
				break;
			if (services_file_state != CACHE_OPEN && services_file_state != CACHE_STORED)
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
				break;
			}
			current->services_cache = SAVED_SEARCHED;
			memset(&task->query, 0, sizeof(task->query));
			task->query.data_size = 0x528;
			task->query.data = &task->ticket->address;
			task->query.key = task->ticket;
			if (SUCCEEDED(cache_find(services_file, &task->query)) && task->query.found)
			{
				function_3303f3(&now);
				if (task->ticket->end < now)
				{
					cache_remove(services_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
				else if (task->query.pending)
				{
					task->state = FAILED(cache_read(services_file, services_file_task, &task->query)) ? 4 : 3;
					again = 1;
				}
				else if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					s_services_ticket *ticket = task->ticket;
					// a ticket whose life is more than half over is renewed
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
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
			// now is set only if state 2 ran in the same call; after a wait the age below is measured with what is on the stack
			result = task_continue(services_file_task);
			if (result == ONLINE_DONE)
			{
				if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					s_services_ticket *ticket = task->ticket;
					// a ticket whose life is more than half over is renewed
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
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
					if (task->refused < 2)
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
			else if (function_3314b0() >= task->deadline)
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
				if (task->ticket->count <= 12)
				{
					for (i = 0; i < task->ticket->count; i++)
						if (FAILED(task->ticket->results[i]))
							incomplete = 1;
				}
				else
				{
					for (i = 0; i < 16; i++)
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

// @retail 0x3a33f0
void c_client::services_ticket_free(s_services_task *task)
{
	if (task->lookup.server != 0)
		task_close(&task->lookup);
	if (current->socket != -1)
		cancel_socket_requests(current->socket);
	if (task->new_ticket != 0)
		heap_free(task->new_ticket);
	if (task->old_ticket != 0)
		heap_free(task->old_ticket);
	if (task->ticket != 0)
		heap_free(task->ticket);
	network_set_timer(&task->timer, 0, -1);
	heap_free(task);
}

// Gets the ticket for a list of services, on wish only from the file.
// @retail 0x3a346d
HRESULT c_client::services_ticket_start(s_ticket *console_ticket, const dword *services, dword count, dword file_only, void *event, s_services_task **out)
{
	HRESULT result;
	dword i;
	s_services_task *task = (s_services_task *)heap_allocate_cleared(sizeof(s_services_task), 0x2019);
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
	task->ticket = (s_services_ticket *)heap_allocate_cleared(sizeof(s_services_ticket), 0x2018);
	if (task->ticket == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task->new_ticket = (s_services_ticket *)heap_allocate_cleared(sizeof(s_services_ticket), 0x2018);
	if (task->new_ticket == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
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
	if (count <= 12)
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
			if (services[i] < 0x100 && short_count < 12)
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
		task->lookup_result = server_lookup_start(2, event, &task->lookup);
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
