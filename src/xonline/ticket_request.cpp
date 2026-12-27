// Online library: look-up of the ticket servers, and one request for a ticket.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Sockets
#define WSAEINPROGRESS                 0x2734
#define WSAETIMEDOUT                   0x274c

// States of the look-up of a server
#define SERVER_NEW                     0
#define SERVER_ASKED                   1
#define SERVER_TIMED_OUT               2
#define SERVER_NOT_FOUND               3
#define SERVER_KNOWN                   4

// stores value if *slot holds expected; returns what was there
inline long exchange_if(long *slot, long value, long expected)
{
	__asm
	{
		mov eax, expected
		mov ecx, slot
		mov edx, value
		cmpxchg [ecx], edx
	}
}

extern dword g_online_ticket_tries;
extern dword g_online_ticket_timeouts[];

long __stdcall network_start_lookup(s_server *, void *event, s_addresses **);
long __stdcall network_free_lookup(s_addresses *);

// The addresses of the server if its name was found.
// @retail 0x3a0da5
HRESULT c_client::server_lookup_get_result(s_lookup *lookup, s_addresses **addresses)
{
	if (lookup->result == ONLINE_DONE)
		*addresses = &lookup->server->addresses;
	else
		*addresses = 0;
	return lookup->result;
}

// Hands over the ticket; the one it was built on is freed.
// @retail 0x3a0dcd
HRESULT c_client::ticket_request_get_result(s_ticket_task *task, s_ticket **ticket)
{
	if (task->result == ONLINE_DONE)
	{
		if (task->ticket->previous != 0)
		{
			heap_free(task->ticket->previous);
			task->ticket->previous = 0;
		}
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

// Looks whether the name service has answered and notes the result at the server.
// @retail 0x3a1459
HRESULT c_client::server_lookup_continue(s_lookup *lookup)
{
	s_server *server = lookup->server;
	s_addresses *answer = lookup->answer;
	if (lookup->result == 0)
	{
		if (answer == 0)
		{
			dword state = server->state;
			if (state >= SERVER_KNOWN)
				lookup->result = ONLINE_DONE;
			else if (state == SERVER_TIMED_OUT)
				lookup->result = LOGON_NAME_TIMEOUT;
			else if (state == SERVER_NOT_FOUND)
				lookup->result = LOGON_NAME_NOT_FOUND;
		}
		else if (answer->status != WSAEINPROGRESS)
		{
			if (answer->status == 0)
			{
				memcpy(&server->addresses, answer, sizeof(server->addresses));
				server->state = SERVER_KNOWN;
				lookup->result = ONLINE_DONE;
			}
			else if (answer->status == WSAETIMEDOUT)
			{
				current->error = WSAETIMEDOUT;
				server->state = SERVER_TIMED_OUT;
				lookup->result = LOGON_NAME_TIMEOUT;
			}
			else
			{
				current->error = answer->status;
				server->state = SERVER_NOT_FOUND;
				lookup->result = LOGON_NAME_NOT_FOUND;
			}
			lookup->answer = 0;
			network_free_lookup(answer);
		}
	}
	return lookup->result;
}

// Gives up a look-up that still runs.
// @retail 0x3a1512
void c_client::server_lookup_cancel(s_lookup *lookup)
{
	s_addresses *answer = lookup->answer;
	if (lookup->result == 0)
	{
		if (answer != 0)
		{
			network_free_lookup(answer);
			lookup->server->state = SERVER_NEW;
		}
		lookup->result = LOGON_NAME_TIMEOUT;
	}
	lookup->answer = 0;
	lookup->server = 0;
}

// Looks up a ticket server: 0 for accounts of consoles, 1 for the ticket of users and console, 2 for the services. An earlier
// success is used again.
// @retail 0x3a1544
HRESULT c_client::server_lookup_start(long index, void *event, s_lookup *lookup)
{
	HRESULT result = 0;
	memset(lookup, 0, sizeof(*lookup));
	s_server *server = &servers[index];
	task_init(lookup);
	lookup->result = 0;
	lookup->run = &c_client::server_lookup_continue;
	lookup->cleanup = &c_client::server_lookup_cancel;
	lookup->server = server;
	for (;;)
	{
		switch ((dword)exchange_if(&server->state, SERVER_ASKED, SERVER_NEW))
		{
		case SERVER_NOT_FOUND:
			exchange_if(&server->state, SERVER_NEW, SERVER_NOT_FOUND);
			continue;
		case SERVER_TIMED_OUT:
			exchange_if(&server->state, SERVER_NEW, SERVER_TIMED_OUT);
			continue;
		case SERVER_ASKED:
			lookup->result = 0;
			result = 0;
			break;
		case SERVER_KNOWN:
		case 5:
			lookup->result = ONLINE_DONE;
			result = 0;
			break;
		case SERVER_NEW:
		{
			lookup->event = event;
			HRESULT status = network_start_lookup(server, event, &lookup->answer);
			if (status != 0 || lookup->answer == 0)
			{
				server->state = SERVER_NOT_FOUND;
				lookup->answer = 0;
				status = LOGON_NAME_NOT_FOUND;
			}
			result = status;
			lookup->result = status;
			break;
		}
		}
		break;
	}
	return result;
}

// Sends the request as a datagram. Each try goes to the next address of the server.
// @retail 0x3a1630
HRESULT c_client::ticket_request_send(s_ticket_task *task)
{
	byte data[0x5c0];
	dword size = sizeof(data);

	HRESULT result = ticket_encode_request(task->for_console, (const s_account *)task->user, data, &size, task->ticket);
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
			current->ticket_state = REQUEST_NOT_SENT;
			current->error = WSAGetLastError();
			result = LOGON_TICKET_FAILED;
		}
		else
		{
			current->ticket_state = REQUEST_SENT;
			task->deadline = function_3314b0() + g_online_ticket_timeouts[task->attempt];
			network_set_timer(&task->timer, task->event, g_online_ticket_timeouts[task->attempt]);
		}
	}
	return result;
}

// Waits for the address, then for the answer. The request is repeated after a time without answer, and up to twice if our clock
// was wrong or the server wants proof of the key.
// @retail 0x3a174c
HRESULT c_client::ticket_request_continue(s_ticket_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case TICKET_LOOKUP:
		result = server_lookup_continue(&task->lookup);
		if (result == ONLINE_DONE)
		{
			server_lookup_get_result(&task->lookup, &task->addresses);
			current->ticket_lookup = LOGON_STEP_DONE;
			task->buffer.size = sizeof(task->reply);
			task->buffer.data = task->reply;
			socket_transfer_init(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
			result = ticket_request_send(task);
			if (FAILED(result))
			{
				task->result = result;
				break;
			}
			result = socket_transfer_start(&task->receive, 0);
			if (FAILED(result))
			{
				current->ticket_state = REQUEST_NOT_SENT;
				current->error = result;
				task->result = LOGON_TICKET_FAILED;
				break;
			}
			task->state = TICKET_ANSWER;
		}
		else if (FAILED(result))
		{
			current->ticket_lookup = LOGON_STEP_FAILED;
			task->result = result;
		}
		break;
	case TICKET_ANSWER:
		result = task_continue(&task->receive);
		if (result == ONLINE_DONE)
		{
			dword size = 0;
			socket_transfer_get_result(&task->receive, &size, 0, 0);
			result = ticket_decode_reply(task->reply, size, task->ticket);
			dword code = result & 0xffff;
			if (code == KRB_AP_ERR_SKEW || code == KDC_ERR_PREAUTH_REQUIRED)
			{
				if (task->refused < 2)
				{
					task->refused++;
					result = ticket_request_send(task);
					if (FAILED(result))
					{
						task->result = result;
						break;
					}
					result = socket_transfer_start(&task->receive, 0);
					if (FAILED(result))
					{
						current->ticket_state = REQUEST_NOT_SENT;
						current->error = result;
						task->result = LOGON_TICKET_FAILED;
						break;
					}
				}
				else
				{
					current->ticket_state = REQUEST_REFUSED;
					current->error = result;
					task->result = LOGON_TICKET_FAILED;
					break;
				}
			}
			else if (result == NOT_ACCEPTED)
			{
				result = socket_transfer_start(&task->receive, 0);
				if (FAILED(result))
				{
					current->ticket_state = REQUEST_NOT_SENT;
					current->error = result;
					task->result = LOGON_TICKET_FAILED;
					break;
				}
			}
			else if (result == NOT_BUILT)
			{
				current->ticket_state = REQUEST_NO_MEMORY;
				task->result = ONLINE_NO_MEMORY;
				break;
			}
			else if (FAILED(result))
			{
				current->ticket_state = REQUEST_REFUSED;
				current->error = result;
				if (task->for_console == 0 && (code == KDC_ERR_C_PRINCIPAL_UNKNOWN || code == KDC_ERR_PREAUTH_FAILED))
				{
					current->refused_user |= 1;
					task->result = ONLINE_NO_SUCH_USER;
					break;
				}
				task->result = LOGON_TICKET_FAILED;
				break;
			}
			else
			{
				current->ticket_state = REQUEST_DONE;
				task->state = TICKET_DONE;
				task->result = ONLINE_DONE;
				if (task->ticket->account != 0)
				{
					heap_free(task->ticket->account);
					task->ticket->account = 0;
				}
			}
		}
		else if (FAILED(result))
		{
			current->ticket_state = REQUEST_NOT_RECEIVED;
			current->error = result;
			task->result = LOGON_TICKET_FAILED;
		}
		else if (function_3314b0() >= task->deadline)
		{
			task->attempt++;
			if (task->attempt >= g_online_ticket_tries)
			{
				current->ticket_state = REQUEST_TIMED_OUT;
				task->result = LOGON_TICKET_TIMEOUT;
			}
			else
			{
				result = ticket_request_send(task);
				if (FAILED(result))
					task->result = result;
			}
		}
		break;
	}
	if (task->result != 0)
		task->state = TICKET_DONE;
	return task->result;
}

// @retail 0x3a1a49
void c_client::ticket_request_free(s_ticket_task *task)
{
	if (task->lookup.server != 0)
		task_close(&task->lookup);
	if (current->socket != -1)
		cancel_socket_requests(current->socket);
	if (task->ticket != 0)
	{
		if (task->ticket->account != 0)
			heap_free(task->ticket->account);
		if (task->ticket->previous != 0)
			heap_free(task->ticket->previous);
		heap_free(task->ticket);
	}
	network_set_timer(&task->timer, 0, -1);
	heap_free(task);
}

// Asks for the ticket of a user or of the console, on top of the ticket that the users before him have.
// @retail 0x3a1ad1
HRESULT c_client::ticket_request_start(long for_console, s_ticket *previous, const void *user, void *event, s_ticket_task **out)
{
	HRESULT result;
	s_ticket_task *task = (s_ticket_task *)heap_allocate_cleared(sizeof(s_ticket_task), 0x2015);
	if (task == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task_init(task);
	task->result = 0;
	task->run = &c_client::ticket_request_continue;
	task->cleanup = &c_client::ticket_request_free;
	task->event = event;
	task->user = user;
	task->for_console = for_console;
	task->ticket = (s_ticket *)heap_allocate_cleared(sizeof(s_ticket), 0x2014);
	if (task->ticket == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task->ticket->machine_id = machine.id;
	task->ticket->previous = previous;
	result = server_lookup_start(1, event, &task->lookup);
	current->ticket_lookup = LOGON_STEP_RUNNING;
	task->state = TICKET_LOOKUP;
	ticket_request_continue(task);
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
