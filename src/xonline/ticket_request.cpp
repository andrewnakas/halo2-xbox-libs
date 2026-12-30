// Online library: look-up of the ticket servers, and one request for a ticket.
//   server_lookup_start    asks for the addresses of a server by its name; console_account.cpp and services_ticket.cpp use it, too
//   ticket_request_start   one request to the server for users and console; console_ticket.cpp makes one for each user and one for the
//                          console. ticket_request_continue drives it, ticket_request_get_result hands over the ticket
// What is in the messages is made and read by ticket_encode_request and ticket_decode_reply (kerberos_requests.cpp). What went wrong
// is noted in the logon task at work (`current`).
// @flags /O1 /Oi
#include "xonline_lib.h"

// s_server.state
#define k_server_new                     0           // not asked for yet
#define k_server_asked                   1
#define k_server_timed_out               2
#define k_server_not_found               3
#define k_server_known                   4
#define k_server_known_5                 5           // handled the same; nothing here sets it

// Stores `value` if *slot holds `expected`, and returns what was there.
inline long compare_exchange(long *slot, long value, long expected)
{
	__asm
	{
		mov eax, expected
		mov ecx, slot
		mov edx, value
		cmpxchg [ecx], edx
	}
}

// Returns the result of a look-up: 0 while it runs, k_online_done, k_logon_name_not_found or k_logon_name_timeout. Gives the addresses of the
// server if its name was found, else 0.
// @retail 0x3a0da5
HRESULT c_client::server_lookup_get_result(s_lookup *lookup, s_lookup_result **addresses)
{
	if (lookup->result == k_online_done)
		*addresses = &lookup->server->addresses;
	else
		*addresses = 0;
	return lookup->result;
}

// Hands over the ticket if the request has ended well, and frees the ticket that it was built on; else the ticket is 0 and both stay with the
// task. After the end of the request it may be called only once. Returns the result of the request.
// @retail 0x3a0dcd
HRESULT c_client::ticket_request_get_result(s_ticket_task *task, s_ticket **ticket)
{
	if (task->result == k_online_done)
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

// Looks whether the name service has answered and notes the result at the server. If another task has asked, its result counts. Returns
// 0 while there is none, k_online_done, k_logon_name_timeout or k_logon_name_not_found.
// @retail 0x3a1459
HRESULT c_client::server_lookup_continue(s_lookup *lookup)
{
	s_server *server = lookup->server;
	s_lookup_result *answer = lookup->answer;
	if (lookup->result == 0)
	{
		if (answer == 0)
		{
			dword state = server->state;
			if (state >= k_server_known)
				lookup->result = k_online_done;
			else if (state == k_server_timed_out)
				lookup->result = k_logon_name_timeout;
			else if (state == k_server_not_found)
				lookup->result = k_logon_name_not_found;
		}
		else if (answer->status != WSAEINPROGRESS)
		{
			if (answer->status == 0)
			{
				memcpy(&server->addresses, answer, sizeof(server->addresses));
				server->state = k_server_known;
				lookup->result = k_online_done;
			}
			else if (answer->status == WSAETIMEDOUT)
			{
				current->error = WSAETIMEDOUT;
				server->state = k_server_timed_out;
				lookup->result = k_logon_name_timeout;
			}
			else
			{
				current->error = answer->status;
				server->state = k_server_not_found;
				lookup->result = k_logon_name_not_found;
			}
			lookup->answer = 0;
			network_free_lookup(answer);
		}
	}
	return lookup->result;
}

// Ends a look-up; one that still runs is given up (cleanup function of the task). The record belongs to another task and is not freed. As in the
// original another task that waits for the same look-up is not told that it was given up: it goes on waiting, and gets a result only when
// somebody asks for the server again.
// @retail 0x3a1512
void c_client::server_lookup_cancel(s_lookup *lookup)
{
	s_lookup_result *answer = lookup->answer;
	if (lookup->result == 0)
	{
		if (answer != 0)
		{
			network_free_lookup(answer);
			lookup->server->state = k_server_new;
		}
		lookup->result = k_logon_name_timeout;
	}
	lookup->answer = 0;
	lookup->server = 0;
}

// Starts to look up a ticket server: 0 for accounts of consoles, 1 for the ticket of users and console, 2 for the services. An earlier
// success is used again, and a look-up that runs is waited for, but `event` is not set at its end then. After an earlier failure the server
// is asked for once more. Returns 0, or k_logon_name_not_found if the look-up cannot begin.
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
		switch ((dword)compare_exchange(&server->state, k_server_asked, k_server_new))
		{
		case k_server_not_found:
			compare_exchange(&server->state, k_server_new, k_server_not_found);
			continue;
		case k_server_timed_out:
			compare_exchange(&server->state, k_server_new, k_server_timed_out);
			continue;
		case k_server_asked:
			lookup->result = 0;
			result = 0;
			break;
		case k_server_known:
		case k_server_known_5:
			lookup->result = k_online_done;
			result = 0;
			break;
		case k_server_new:
		{
			lookup->event = event;
			HRESULT status = network_start_lookup(server->name, event, &lookup->answer);
			if (status != 0 || lookup->answer == 0)
			{
				server->state = k_server_not_found;
				lookup->answer = 0;
				status = k_logon_name_not_found;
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

// Sends the request as a datagram and sets the time until when to wait for the answer. Each try goes to the next address of the server,
// a repetition after an error in the answer to the same one. Each is encoded again, with a nonce of its own: a random number that the answer
// has to name. Fails with k_online_no_memory if the message cannot be built, with k_logon_ticket_failed if it cannot be sent.
// @retail 0x3a1630
HRESULT c_client::ticket_request_send(s_ticket_task *task)
{
	byte data[k_ticket_message_size];
	dword size = sizeof(data);

	HRESULT result = ticket_encode_request(task->for_console, (const s_account *)task->user, data, &size, task->ticket);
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
			current->ticket_state = k_request_not_sent;
			current->error = WSAGetLastError();
			result = k_logon_ticket_failed;
		}
		else
		{
			current->ticket_state = k_request_sent;
			task->deadline = GetTickCount() + g_online_ticket_timeouts[task->attempt];
			network_set_timer(&task->timer, task->event, g_online_ticket_timeouts[task->attempt]);
		}
	}
	return result;
}

// Starts to receive the next answer; notes the error if that fails, which ends the task.
__forceinline HRESULT start_receiving(c_client *client, s_ticket_task *task)
{
	HRESULT result = client->socket_transfer_start(&task->receive, k_socket_receive);
	if (FAILED(result))
	{
		client->current->ticket_state = k_request_not_sent;
		client->current->error = result;
		task->result = k_logon_ticket_failed;
	}
	return result;
}

// Sends the request and starts to receive the answer, in ticket_request_continue. An error of either is noted in the task and leaves the switch.
#define SEND_AND_START_RECEIVING() \
	result = ticket_request_send(task); \
	if (FAILED(result)) \
	{ \
		task->result = result; \
		break; \
	} \
	result = start_receiving(this, task); \
	if (FAILED(result)) \
		break;

// Waits for the address of the server, then for the answer. The request is repeated after two seconds without a good answer, six tries in all,
// each at the next address (`attempt`); and at most twice in all it is sent once more to the same address, if our clock was wrong or the server
// wants proof of the key (`repetitions`). An answer that ticket_decode_reply does not accept, because it is damaged or not for us, is ignored,
// and the two seconds go on.
//
// Returns 0 while it runs, then k_online_done or the error: k_online_no_such_user if the server does not know a user or the key is wrong,
// k_logon_ticket_timeout when the last two seconds are over, else k_logon_ticket_failed, k_online_no_memory or an error of the look-up. As in
// the original the result KRB_ERR_GENERIC of ticket_decode_reply, which is above 0, counts as a success.
// @retail 0x3a174c
HRESULT c_client::ticket_request_continue(s_ticket_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_ticket_lookup:
		// waits for the address of the server; then the first request goes out, and the task is ready to receive
		result = server_lookup_continue(&task->lookup);
		if (result == k_online_done)
		{
			server_lookup_get_result(&task->lookup, &task->addresses);
			current->ticket_lookup = k_logon_step_done;
			task->buffer.size = sizeof(task->reply);
			task->buffer.data = task->reply;
			socket_transfer_init(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
			SEND_AND_START_RECEIVING()
			task->state = k_ticket_answer;
		}
		else if (FAILED(result))
		{
			current->ticket_lookup = k_logon_step_failed;
			task->result = result;
		}
		break;
	case k_ticket_answer:
		// waits for the answer: what it says decides whether to ask again, to wait for another one, or to end. Without an answer in time the
		// request goes to the next address
		result = task_continue(&task->receive);
		if (result == k_online_done)
		{
			dword size = 0;
			socket_transfer_get_result(&task->receive, &size, 0, 0);
			result = ticket_decode_reply(task->reply, size, task->ticket);
			dword code = SERVER_ERROR(result);
			if (code == KRB_AP_ERR_SKEW || code == KDC_ERR_PREAUTH_REQUIRED)
			{
				// once more: the answer has set the clock, or has brought data for the next request
				if (task->repetitions < k_ticket_repetitions)
				{
					task->repetitions++;
					SEND_AND_START_RECEIVING()
				}
				else
				{
					current->ticket_state = k_request_refused;
					current->error = result;
					task->result = k_logon_ticket_failed;
					break;
				}
			}
			else if (result == k_not_accepted)
			{
				// not for us, or damaged: wait for another one
				result = start_receiving(this, task);
				if (FAILED(result))
					break;
			}
			else if (result == k_not_built)
			{
				current->ticket_state = k_request_no_memory;
				task->result = k_online_no_memory;
				break;
			}
			else if (FAILED(result))
			{
				current->ticket_state = k_request_refused;
				current->error = result;
				if (task->for_console == 0 && (code == KDC_ERR_C_PRINCIPAL_UNKNOWN || code == KDC_ERR_PREAUTH_FAILED))
				{
					current->refused_user = 1;
					task->result = k_online_no_such_user;
					break;
				}
				task->result = k_logon_ticket_failed;
				break;
			}
			else
			{
				current->ticket_state = k_request_done;
				task->state = k_ticket_done;
				task->result = k_online_done;
				if (task->ticket->account != 0)
				{
					// only console_account.cpp has a use for it
					heap_free(task->ticket->account);
					task->ticket->account = 0;
				}
			}
		}
		else if (FAILED(result))
		{
			current->ticket_state = k_request_not_received;
			current->error = result;
			task->result = k_logon_ticket_failed;
		}
		else if (GetTickCount() >= task->deadline)
		{
			// no good answer in time: the next try goes to the next address; the task is still ready to receive
			task->attempt++;
			if (task->attempt >= g_online_ticket_tries)
			{
				current->ticket_state = k_request_timed_out;
				task->result = k_logon_ticket_timeout;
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
		task->state = k_ticket_done;
	return task->result;
}

// Gives up look-up and request, and frees the ticket if the caller has not taken it over, with the one it was built on (cleanup function of the task).
// @retail 0x3a1a49
void c_client::ticket_request_free(s_ticket_task *task)
{
	if (task->lookup.server != 0)
		task_close(&task->lookup);
	if (current->socket != INVALID_SOCKET)
		cancel_socket_requests(current->socket);
	if (task->ticket != 0)
	{
		if (task->ticket->account != 0)
			heap_free(task->ticket->account);
		if (task->ticket->previous != 0)
			heap_free(task->ticket->previous);
		heap_free(task->ticket);
	}
	network_set_timer(&task->timer, 0, k_never);
	heap_free(task);
}

// Starts to ask for the ticket of a user (an s_user) or of the console (an s_machine), on top of the ticket `previous` of the users before
// that one; 0 = this is the first. From then on `previous` belongs to the request, also if that fails later; only if this function returns an
// error it stays with the caller. Fails with k_online_no_memory, or if the look-up of the server cannot begin. As in the original the new
// ticket, 1384 bytes, stays in the heap of the library if the look-up cannot begin.
// @retail 0x3a1ad1
HRESULT c_client::ticket_request_start(long for_console, s_ticket *previous, const void *user, void *event, s_ticket_task **out)
{
	HRESULT result;
	s_ticket_task *task = (s_ticket_task *)heap_allocate_cleared(sizeof(s_ticket_task), k_ticket_task_tag);
	if (task == 0)
	{
		current->no_memory = 1;
		result = k_online_no_memory;
		goto done;
	}
	task_init(task);
	task->result = 0;
	task->run = &c_client::ticket_request_continue;
	task->cleanup = &c_client::ticket_request_free;
	task->event = event;
	task->user = user;
	task->for_console = for_console;
	task->ticket = (s_ticket *)heap_allocate_cleared(sizeof(s_ticket), k_ticket_tag);
	if (task->ticket == 0)
	{
		current->no_memory = 1;
		result = k_online_no_memory;
		goto done;
	}
	task->ticket->machine_id = machine.id;
	task->ticket->previous = previous;
	result = server_lookup_start(k_server_for_tickets, event, &task->lookup);
	current->ticket_lookup = k_logon_step_running;
	task->state = k_ticket_lookup;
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
