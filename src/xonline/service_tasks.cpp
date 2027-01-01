// Online library: requests to a service with a fixed page (service_task_...), and requests in one datagram that is repeated until the
// answer comes or no try is left (datagram_...).
//   service_task_init   fills in the task; the caller adds body and reply, and service_task_run then sends the request itself
//   datagram_start      sends at once, unless the method was called too often just before; datagram_run waits and repeats,
//                       datagram_get_result has the answer, datagram_close ends it
// @flags /O1 /Oi
#include "xonline_lib.h"

#define IPPROTO_UDP 17
#define k_service_task_timeout 180000      // ms: 3 minutes


// s_datagram.state
#define k_datagram_closed 0                // or not begun
#define k_datagram_delay 1                 // waits as long as the limits of the method demand
#define k_datagram_sending 2
#define k_datagram_wait 3                  // for the answer
#define k_datagram_done 4

// Returns the last error of the sockets as an HRESULT.
__forceinline HRESULT socket_error()
{
	dword error = WSAGetLastError();
	return HRESULT_FROM_WIN32(error);
}

// Starts the request of a task for one page. Results as web_request_init.
__forceinline HRESULT c_client::start_request(s_service_task *task, s_service_name *service, s_task *before)
{
	return web_request_init(service->service, task->request.method, service->path, (byte *)task->reply, task->reply_size, service->headers,
		service->headers_size, (const byte *)task->body, task->body_size, k_service_task_timeout, task->event, &task->request, 0, before);
}

// Sets which method of the service the request counts as for the limits.
// @retail 0x3c64d5
void c_client::service_task_set_method(s_service_task *task, dword method)
{
	task->request.method = method;
}

// Sends the request, waits for its answer, and ends: the run of a task for one page. Returns 0 until then, k_online_done at the end, or an
// error; the state goes on also after an error. A task may have a function of its own for each state (task->steps).
// @retail 0x3c64e3
HRESULT c_client::service_task_run(s_service_task *task)
{
	HRESULT result = 0;
	service_step step = task->steps[task->state];
	if (step != 0)
		result = (this->*step)(task);
	else
	{
		switch (task->state)
		{
		case k_service_task_send:
			result = start_request(task, task->service, task->before);
			if (result == 0)           // changes nothing, but the original has the test
				result = 0;
			task->state = k_service_task_wait;
			break;
		case k_service_task_wait:
			result = task_continue(&task->request);
			if (result == 0)
				break;
			task->state = k_service_task_answered;
			if (FAILED(result))
				break;
			result = 0;
			break;
		case k_service_task_answered:
			task->state = k_service_task_done;
			// falls through to the next case
		case k_service_task_done:
			result = task->result;
			if (SUCCEEDED(result))
				result = k_online_done;
			break;
		}
	}
	task->result = result;
	return result;
}

// Ends the request, runs the close callback if present and frees the task. A null task does nothing.
// @retail 0x3c65ae
void c_client::service_task_close(s_service_task *task)
{
	if (task != 0)
	{
		dword tag = task->tag;
		web_request_shut_down(&task->request);
		if (task->close != 0)
			(this->*task->close)(task);
		if (tag != 0)
			memory_free(task, tag);
		else
			memory_free_untagged(task);
	}
}

// Gives the answer without its head (with `raw` the whole datagram) and its size in bytes; both may be left out. Returns the result of the
// request. Only once datagram_run is done: before that the places of size and result hold the time-out and the repetitions that are left.
// @retail 0x3c65f4
HRESULT c_client::datagram_get_result(s_datagram *task, const void **data, dword *size)
{
	if (data != 0)
		*data = task->reply.data;
	if (size != 0)
		*size = task->size;
	return task->result;
}

// Fills in the head of a task, which the caller has cleared. The caller supplies body, reply and the memory tag. Signals the event
// if one was supplied, so the task can send the request.
// @retail 0x3c661e
void c_client::service_task_init(s_service_task *task, s_service_name *service, void *event)
{
	task_init(task);
	task->state = k_service_task_send;
	task->before = 0;
	task->run = &c_client::service_task_run;
	task->cleanup = (void (c_client::*)(s_service_task *))&c_client::service_task_close;
	task->event = event;
	task->service = service;
	task->request.method = service->method;
	if (event != 0)
		SetEvent(event);
}

// Starts a datagram request and delays the first send if the method's limits require it. If no answer comes, the task sends the
// request again up to `tries` times, with a wait of `timeout` ms each time. The caller must keep `body` and `reply` until the
// request is closed. The task does not copy them.
// The caller can share a socket across requests. If *shared_socket is INVALID_SOCKET, the task puts the new socket there.
// Returns 0, k_online_too_often, or a system or socket error. On failure the task closes its own event and any unshared socket.
// The caller keeps the shared socket and any event it supplies. A receive can still be pending on the shared socket if a later
// step fails. The failure path does not cancel it.
// @retail 0x3c6669
HRESULT c_client::datagram_start(dword method, const void *body, dword size, void *reply, dword reply_size, long tries, dword timeout,
	void *event, s_datagram *task, const s_request_options *address, long *shared_socket)
{
	HRESULT result;
	void *own_event = 0;
	s_socket_address target;
	long socket;
	dword delay;
	task->body.size = size;
	task->body.data = (byte *)body;
	task->reply.size = reply_size;
	task->reply.data = (byte *)reply;
	task->tries = tries;
	task->timeout = timeout;
	web_request_get_address(&address->address, &target);
	// the event and the socket, which the caller may have
	if (event == 0)
	{
		own_event = CreateEventA(0, 0, 0, 0);
		if (own_event == 0)
		{
			result = LAST_ERROR();
			goto done;
		}
		event = own_event;
	}
	if (shared_socket != 0 && *shared_socket != INVALID_SOCKET)
		socket = *shared_socket;
	else
	{
		long made = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		socket = made;
		if (made == INVALID_SOCKET)
		{
			result = socket_error();
			goto failed;
		}
		if (address->flags & k_request_plain_socket)
			setsockopt(socket, SOL_SOCKET, k_option_plain, this, k_option_plain_size);
		if (shared_socket != 0)
			*shared_socket = socket;
	}
	if (connect(socket, &target, sizeof(target)) != 0)
	{
		result = socket_error();
		goto failed;
	}
	// ready for the answer before anything is sent
	socket_transfer_init(socket, &task->reply, 1, 0, event, &task->receive);
	socket_transfer_init(socket, &task->body, 1, 0, event, &task->send);
	result = socket_transfer_start(&task->receive, k_socket_receive);
	if (FAILED(result))
		goto failed;
	// now, or when the limits of the method allow it
	task->service = address->address.service;
	task->method = method;
	result = web_request_begin_call(task->service, method, 0, size, &delay, &task->number);
	if (FAILED(result))
		goto failed;
	if (delay > 0)
	{
		task->time = GetTickCount() + delay;
		task->state = k_datagram_delay;
	}
	else
	{
		task->time = GetTickCount();
		result = socket_transfer_start(&task->send, k_socket_send);
		if (FAILED(result))
			goto failed;
		task->state = k_datagram_sending;
		delay = task->timeout;
	}
	task->socket = socket;
	task->own_event = own_event;
	network_set_timer(&task->timer, task->send.overlapped.event, delay);
	return 0;
failed:             // On failure close a private socket. A shared socket stays with the caller.
	if (socket != INVALID_SOCKET && shared_socket == 0)
		closesocket(socket);
done:               // An early error may still leave a private event to close.
	if (own_event != 0)
		CloseHandle(own_event);
	return result;
}

// Ends the request, also one that still waits. With `close` the socket is closed, else only its transfers are given up.
// @retail 0x3c6891
void c_client::datagram_close(s_datagram *task, long close)
{
	if (task->state != k_datagram_closed)
	{
		web_request_end_call(task->service, task->method, task->number, 0, (long)task->state > k_datagram_delay);
		if (task->own_event != 0)
		{
			CloseHandle(task->own_event);
			task->own_event = 0;
		}
		network_set_timer(&task->timer, 0, k_never);
		task->state = k_datagram_closed;
	}
	if (task->socket != INVALID_SOCKET)
	{
		if (close)
		{
			closesocket(task->socket);
			task->socket = INVALID_SOCKET;
		}
		else
			cancel_socket_requests(task->socket);
	}
}

// A step of datagram_run: sends the request and starts the time for its answer. An error leaves the switch.
#define SEND_REQUEST(task) \
	task->time = GetTickCount(); \
	result = socket_transfer_start(&task->send, k_socket_send); \
	if (FAILED(result)) \
		break; \
	network_set_timer(&task->timer, task->send.overlapped.event, task->timeout); \
	task->state = k_datagram_sending;

// Sends the request if it had to wait, then waits for the answer and checks its head (not with `raw`); without an answer the request is sent
// again after a time. Returns 0 until then, k_online_done when the answer is there, k_e_connection_timed_out if none came, k_online_bad_reply
// if its head is not complete, the error that its head names, or an error of the sockets; E_FAIL if the request was not started. The result
// stays for later calls.
// @retail 0x3c690d
HRESULT c_client::datagram_run(s_datagram *task)
{
	HRESULT result;
	dword size = 0;
	switch (task->state)
	{
	// the first time, when the limits of the method allow it
	case k_datagram_delay:
		if ((long)(GetTickCount() - task->time) <= 0)
			return 0;
		SEND_REQUEST(task)
		return 0;
	case k_datagram_sending:
		result = task_continue(&task->send);
		if (result != 0)
		{
			if (FAILED(result))
				break;
			task->state = k_datagram_wait;
		}
		// goes on, also as long as it is being sent: an answer to an earlier try can come
	case k_datagram_wait:
		result = task_continue(&task->receive);
		if (result != 0)
		{
			dword received;
			dword flags;
			s_buffer *buffers;
			if (FAILED(result))
				break;
			result = socket_transfer_get_result(&task->receive, &received, &flags, &buffers);
			if (FAILED(result))
				break;
			// A raw reply needs only a byte count. Other replies carry a header with the server's result.
			if (task->raw)
			{
				size = received;
				result = k_online_done;
			}
			else
			{
				byte space[sizeof(s_web_request)];     // only to read the head with
				long head_ended;
				s_web_request *request = (s_web_request *)space;
				memset(space, 0, sizeof(space));
				request->buffer = buffers->data;
				request->address.service = task->service;
				request->method = task->method;
				request->head = k_head_reading;
				result = web_request_read_head(request, received, &head_ended);
				if (FAILED(result))
					break;
				if (!head_ended)
				{
					result = k_online_bad_reply;
					break;
				}
				size = request->used;
				result = request->server_result;
				if (FAILED(result))
					break;
				result = k_online_done;
			}
			break;
		}
		// no answer yet: once more after a time
		if (GetTickCount() - task->time > task->timeout)
		{
			if (task->tries == 0)
			{
				result = k_e_connection_timed_out;
				break;
			}
			task->tries--;
			SEND_REQUEST(task)
		}
		return 0;
	case k_datagram_done:
		return task->result;
	default:
		return E_FAIL;
	}
	task->state = k_datagram_done;
	task->result = result;
	task->size = size;
	return result;
}
