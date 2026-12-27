// Online library: requests to a service with a fixed page (service_task_...), and requests in one datagram that is repeated until the
// answer comes (datagram_...).
//   service_task_init   fills in the task; the caller adds body and reply, and service_task_run then sends the request itself
//   datagram_start      sends at once; datagram_run waits and repeats, datagram_get_result has the answer, datagram_close ends it
// @flags /O1 /Oi
#include "xonline_lib.h"

#define IPPROTO_UDP 17
#define SERVICE_TASK_TIMEOUT 180000      // ms: 3 minutes

// s_service_task.state
#define SERVICE_TASK_SEND 0
#define SERVICE_TASK_WAIT 1              // for the answer
#define SERVICE_TASK_ANSWERED 2          // here a method of the task may look at the answer
#define SERVICE_TASK_DONE 3

// s_datagram.state
#define DATAGRAM_CLOSED 0                // or not begun
#define DATAGRAM_DELAY 1                 // waits as long as the limits of the method demand
#define DATAGRAM_SENDING 2
#define DATAGRAM_WAIT 3                  // for the answer
#define DATAGRAM_DONE 4

__forceinline HRESULT socket_error()
{
	dword error = WSAGetLastError();
	return HRESULT_FROM_WIN32(error);
}

// Starts the request of a task for one page. Results as web_request_init.
__forceinline HRESULT c_client::start_request(s_service_task *task, s_service_name *service, s_task *before)
{
	return web_request_init(service->service, task->request.method, service->path, (byte *)task->reply, task->reply_size, service->headers, service->headers_size, (const byte *)task->body, task->body_size, SERVICE_TASK_TIMEOUT, task->event, &task->request, 0, before);
}

// Sets which method of the service the request counts as for the limits.
// @retail 0x3c64d5
void c_client::service_task_set_method(s_service_task *task, dword method)
{
	task->request.method = method;
}

// Run: sends the request, waits for its answer, and ends. Returns 0 until then, ONLINE_DONE at the end, or an error; the state goes on also
// after an error. A task may have a function of its own for each state (task->steps).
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
		case SERVICE_TASK_SEND:
			result = start_request(task, task->service, task->before);
			if (result == 0)           // says nothing, but retail has the test
				result = 0;
			task->state = SERVICE_TASK_WAIT;
			break;
		case SERVICE_TASK_WAIT:
			result = task_continue(&task->request);
			if (result == 0)
				break;
			task->state = SERVICE_TASK_ANSWERED;
			if (FAILED(result))
				break;
			result = 0;
			break;
		case SERVICE_TASK_ANSWERED:
			task->state = SERVICE_TASK_DONE;
		case SERVICE_TASK_DONE:
			result = task->result;
			if (SUCCEEDED(result))
				result = ONLINE_DONE;
			break;
		}
	}
	task->result = result;
	return result;
}

// Clean-up: ends the request, calls task->close and frees the task.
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

// The answer without its head, and its size in bytes; both may be left out. Returns the result of the request.
// @retail 0x3c65f4
HRESULT c_client::datagram_get_result(s_datagram *task, const void **data, dword *size)
{
	if (data != 0)
		*data = task->reply.data;
	if (size != 0)
		*size = task->size;
	return task->result;
}

// Fills in the head of a task, which the caller has cleared. The caller adds body, reply and the tag of the memory. The event is set, so
// that the task is called and sends the request.
// @retail 0x3c661e
void c_client::service_task_init(s_service_task *task, s_service_name *service, void *event)
{
	task_init(task);
	task->state = SERVICE_TASK_SEND;
	task->before = 0;
	task->run = &c_client::service_task_run;
	task->cleanup = (void (c_client::*)(s_service_task *))&c_client::service_task_close;
	task->event = event;
	task->service = service;
	task->request.method = service->method;
	if (event != 0)
		function_2d61cb(event);
}

// Sends a request as a datagram, after a delay if the limits of the method demand it. Without an answer it is repeated `tries` times,
// after `timeout` ms each. The caller may lend a socket for several requests; if *shared_socket is INVALID_SOCKET, the new one is put
// there. Returns 0, ONLINE_TOO_OFTEN, or an error of the system or the sockets; after an error nothing stays open but a shared socket.
// @retail 0x3c6669
HRESULT c_client::datagram_start(dword method, const void *body, dword size, void *reply, dword reply_size, long tries, dword timeout, void *event, s_datagram *task, const s_request_options *address, long *shared_socket)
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
		if (address->flags & REQUEST_SOCKET_OPTION)
			setsockopt(socket, SOL_SOCKET, SOCKET_OPTION_4001, this, 4);
		if (shared_socket != 0)
			*shared_socket = socket;
	}
	if (connect(socket, &target, sizeof(target)) != 0)
	{
		result = socket_error();
		goto failed;
	}
	socket_transfer_init(socket, &task->reply, 1, 0, event, &task->receive);
	socket_transfer_init(socket, &task->body, 1, 0, event, &task->send);
	result = socket_transfer_start(&task->receive, 0);
	if (FAILED(result))
		goto failed;
	task->service = address->address.service;
	task->method = method;
	result = web_request_begin_call(task->service, method, 0, size, &delay, &task->number);
	if (FAILED(result))
		goto failed;
	if (delay > 0)
	{
		task->time = function_3314b0() + delay;
		task->state = DATAGRAM_DELAY;
	}
	else
	{
		task->time = function_3314b0();
		result = socket_transfer_start(&task->send, 1);
		if (FAILED(result))
			goto failed;
		task->state = DATAGRAM_SENDING;
		delay = task->timeout;
	}
	task->socket = socket;
	task->own_event = own_event;
	network_set_timer(&task->timer, task->send.overlapped.event, delay);
	return 0;
failed:
	if (socket != INVALID_SOCKET && shared_socket == 0)
		closesocket(socket);
done:
	if (own_event != 0)
		CloseHandle(own_event);
	return result;
}

// Ends the request, also one that still waits. With `close` the socket is closed, else only its transfers are given up.
// @retail 0x3c6891
void c_client::datagram_close(s_datagram *task, long close)
{
	if (task->state != DATAGRAM_CLOSED)
	{
		web_request_end_call(task->service, task->method, task->number, 0, (long)task->state > DATAGRAM_DELAY);
		if (task->own_event != 0)
		{
			CloseHandle(task->own_event);
			task->own_event = 0;
		}
		network_set_timer(&task->timer, 0, NEVER);
		task->state = DATAGRAM_CLOSED;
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

// Run: waits for the answer and checks its head; without an answer the request is sent again after a time. Returns 0 until then,
// ONLINE_DONE when the answer is there, E_CONNECTION_TIMED_OUT if none came, ONLINE_BAD_REPLY if its head is not complete, the error that
// its head names, or an error of the sockets; E_FAIL if the request was not started. The result stays for later calls.
// @retail 0x3c690d
HRESULT c_client::datagram_run(s_datagram *task)
{
	HRESULT result;
	dword size = 0;
	switch (task->state)
	{
	case DATAGRAM_DELAY:
		if ((long)(function_3314b0() - task->time) <= 0)
			return 0;
		task->time = function_3314b0();
		result = socket_transfer_start(&task->send, 1);
		if (FAILED(result))
			break;
		network_set_timer(&task->timer, task->send.overlapped.event, task->timeout);
		task->state = DATAGRAM_SENDING;
		return 0;
	case DATAGRAM_SENDING:
		result = task_continue(&task->send);
		if (result != 0)
		{
			if (FAILED(result))
				break;
			task->state = DATAGRAM_WAIT;
		}
	case DATAGRAM_WAIT:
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
			if (task->raw)
			{
				size = received;
				result = ONLINE_DONE;
			}
			else
			{
				byte space[sizeof(s_web_request)];      // only to read the head with
				long body;
				s_request *request = (s_request *)space;
				memset(space, 0, sizeof(space));
				request->buffer = buffers->data;
				request->address.service = task->service;
				request->method = task->method;
				request->head = HEAD_READING;
				result = web_request_read_head(request, received, &body);
				if (FAILED(result))
					break;
				if (body == 0)
				{
					result = ONLINE_BAD_REPLY;
					break;
				}
				size = request->used;
				result = request->server_result;
				if (FAILED(result))
					break;
				result = ONLINE_DONE;
			}
			break;
		}
		if (function_3314b0() - task->time > task->timeout)
		{
			if (task->tries == 0)
			{
				result = E_CONNECTION_TIMED_OUT;
				break;
			}
			task->tries--;
			task->time = function_3314b0();
			result = socket_transfer_start(&task->send, 1);
			if (FAILED(result))
				break;
			network_set_timer(&task->timer, task->send.overlapped.event, task->timeout);
			task->state = DATAGRAM_SENDING;
		}
		return 0;
	case DATAGRAM_DONE:
		return task->result;
	default:
		return E_FAIL;
	}
	task->state = DATAGRAM_DONE;
	task->result = result;
	task->size = size;
	return result;
}
