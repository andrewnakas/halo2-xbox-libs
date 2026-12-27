// Online library: what all web requests share: how often a method may be called, the steps with their time-out, connecting, the end.
// web_request.cpp (the usual request) and web_download.cpp (downloads) start here; web_request_run_steps is what both call again and again,
// web_request_shut_down ends a request. The text of requests and answers is in web_request_head.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"
#pragma intrinsic(_byteswap_ushort)

// s_method.flags: what happens to a call that comes too early. Without any of them it goes on at once
#define LIMIT_ADD 1                    // it waits, behind the wait of the last one
#define LIMIT_REFUSE 2                 // it fails
#define LIMIT_REPLACE 4                // it waits, and the last one is given up

#define CALLS_KEPT 8                   // of each method: the ring s_method.calls

// Sockets
#define SOCK_STREAM 1

// Notes a call of a method and says in *delay how many ms it has to wait. If the last call was too short a time ago, this one waits, is
// refused (ONLINE_TOO_OFTEN), or takes the place of the last one, as the flags of the method say. *number is the number of the call for
// web_request_end_call. A service or method without a limit is not noted: delay and number are 0. `size` is not used.
// @retail 0x3c164b
HRESULT c_client::web_request_begin_call(dword service, dword method, s_web_request *request, qword size, dword *delay, dword *number)
{
	HRESULT result = 0;
	dword wait = 0;
	dword count = 0;
	if (service != 0 && service != NO_SERVICE && method < g_online_service_methods[service]->count)
	{
		s_method *m = &g_online_service_methods[service]->methods[method];
		dword slot = m->count & (CALLS_KEPT - 1);
		dword now = function_3314b0();
		if (m->count > 0)
		{
			if (m->delay > 0)
			{
				s_call *call = &m->calls[(slot - 1) & (CALLS_KEPT - 1)];
				long left = call->time + m->delay;
				if (m->flags & LIMIT_ADD)
					left += call->delay;
				left -= now;
				if (left <= 0)
					goto store;
				if (m->flags & LIMIT_REFUSE)
				{
					result = ONLINE_TOO_OFTEN;
					if (!(m->flags & LIMIT_ADD))
						goto done;
					wait = left;               // with both flags it fails, but is noted
				}
				else if (m->flags & LIMIT_REPLACE)
				{
					wait = left;
					s_web_request *other = call->request;
					if (other != 0 && !(other->flags & REQUEST_REPLACED))
					{
						other->flags |= REQUEST_REPLACED;
						function_2d61cb(other->event);
					}
				}
				else if (m->flags & LIMIT_ADD)
					wait = left;
			}
		}
		else
			request = 0;               // the first call is noted without its request: no later one can take its place
store:
		count = m->count++;
		s_call *call = &m->calls[slot];
		call->time = now;
		call->delay = wait;
		call->request = request;
	}
done:
	*delay = wait;
	*number = count;
	return result;
}

// A call is over: a later one need not stop it any more. Only for the last 8 calls, and never for the first one, which has the
// number 0. `request` and `started` (whether it has got as far as the connection) are not used.
// @retail 0x3c1756
void c_client::web_request_end_call(dword service, dword method, dword number, s_web_request *request, long started)
{
	if (service == 0 || service == NO_SERVICE)
		return;
	if (method >= g_online_service_methods[service]->count)
		return;
	s_method *m = &g_online_service_methods[service]->methods[method];
	if (number != 0 && (m->count <= CALLS_KEPT || m->count - number <= CALLS_KEPT))
	{
		function_3314b0();             // the result is not used, as in the original
		m->calls[number & (CALLS_KEPT - 1)].request = 0;
	}
}

// Makes an event for the request if it has none, and hands it out if `event` is not 0. Returns 0 or the error of the system.
// @retail 0x3c1d7f
HRESULT c_client::web_request_make_event(s_web_request *request, void **event)
{
	if (request->event == 0)
	{
		request->event = CreateEventA(0, 0, 0, 0);
		if (request->event == 0)
			return HRESULT_FROM_WIN32(GetLastError());
		request->flags |= REQUEST_OWN_EVENT;
	}
	if (event != 0)
		*event = request->event;
	return 0;
}

// Does the step for the state of a request, looks at the time-out, and at the end sets the result. `steps` has one function for each
// state below `count`; `count` itself is the state of a request that is over. Unless a transfer has just begun it sets the event, so
// that the next step follows at once. Returns what the step returns, mostly 0. At the end it is the result of the request: its own error,
// what the server said in X-Err, or ONLINE_DONE. A request that a later one has replaced returns ONLINE_REPLACED, one that has been in the
// same state for longer than request->timeout ms E_TIMEOUT, and one with a state that does not exist E_NOTIMPL.
// @retail 0x3c1dd5
HRESULT c_client::web_request_run_steps(s_web_request *request, const request_step *steps, dword count)
{
	HRESULT result = 0;
	dword state = request->state;
	if (request->state < count)
	{
		if (request->flags & REQUEST_REPLACED)
		{
			result = ONLINE_REPLACED;
			goto done;
		}
		result = (this->*steps[request->state])((s_request *)request);
	}
	else if (request->state != count)
	{
		request->state = count;
		request->result = E_NOTIMPL;
	}
	if (request->state == count)
	{
		network_set_timer(&request->timer, 0, NEVER);
		if (SUCCEEDED(request->result))
		{
			if (request->server_result != 0)
				request->result = request->server_result;
			else
				request->result = ONLINE_DONE;
		}
		result = request->result;
	}
	else
	{
		if (request->state != state)
		{
			request->started = function_3314b0();
			if (request->event != 0 && request->timeout != 0)
				network_set_timer(&request->timer, request->event, request->timeout);
		}
		if (request->timeout != 0 && function_3314b0() - request->started >= request->timeout)
		{
			request->state = count;
			request->result = E_TIMEOUT;
			result = request->result;
		}
	}
done:
	if (request->event != 0 && !(request->flags & REQUEST_EVENT_COMES))
		function_2d61cb(request->event);
	else
		request->flags &= ~REQUEST_EVENT_COMES;
	return result;
}

// The address in the form of the socket functions. Always 0.
// @retail 0x3c1ec3
HRESULT c_client::web_request_get_address(const s_service_address *address, s_socket_address *out)
{
	memset(out, 0, sizeof(*out));
	out->family = AF_INET;
	out->port = _byteswap_ushort(address->port);
	out->address = address->address;
	return 0;
}

// Makes a socket and starts to connect to the server; request->connection is then the task that connects. Returns 0 or the error of the
// sockets.
// @retail 0x3c1ef3
HRESULT c_client::web_request_connect(s_web_request *request)
{
	s_socket_address address;
	s_socket_transfer *connection = &request->connection;
	HRESULT result = web_request_get_address(&request->address, &address);
	if (FAILED(result))
		return result;
	long socket = ::socket(AF_INET, SOCK_STREAM, 0);
	if (socket == INVALID_SOCKET)
		return HRESULT_FROM_WIN32(GetLastError());
	if (request->flags & REQUEST_SOCKET_OPTION)
		setsockopt(socket, SOL_SOCKET, SOCKET_OPTION_4001, this, 4);    // the client itself is the value
	socket_connect_init(socket, request->event, connection);
	return socket_connect_start(&address, connection);
}

// Closes socket, file and event of a request, takes it out of the table of limits and calls the callback for the end. May be called more
// than once: what is closed is marked, but the callback runs each time.
// @retail 0x3c1f83
void c_client::web_request_shut_down(s_web_request *request)
{
	network_set_timer(&request->timer, 0, NEVER);
	long *socket = &request->connection.socket;
	if (*socket != INVALID_SOCKET && *socket != 0)
	{
		closesocket(*socket);
		*socket = INVALID_SOCKET;
	}
	if (request->transfer.file != INVALID_HANDLE && request->transfer.file != 0 && !(request->flags & REQUEST_KEEPS_FILE))
	{
		CloseHandle(request->transfer.file);
		request->transfer.file = INVALID_HANDLE;
	}
	if (request->flags & REQUEST_IS_DOWNLOAD)
	{
		if (request->flags & REQUEST_COUNTED)
		{
			web_request_forget_call(request);
			request->flags &= ~REQUEST_COUNTED;
		}
		if (request->download.close != 0)
			(this->*request->download.close)(request);
	}
	else
	{
		if (request->flags & REQUEST_COUNTED)
		{
			web_request_forget_call(request);
			request->flags &= ~REQUEST_COUNTED;
		}
		if (request->stream.close != 0)
			(this->*request->stream.close)((s_request *)request);
	}
	if (request->flags & REQUEST_OWN_EVENT)
	{
		CloseHandle(request->event);
		request->event = 0;
		request->flags &= ~REQUEST_OWN_EVENT;
	}
}

// Clean-up of a request or download: shuts it down and frees it.
// @retail 0x3c2032
void c_client::web_request_free(s_web_request *request)
{
	web_request_shut_down(request);
	if (request->pooled != 0)
		heap_free(request);
	else
		memory_free_untagged(request);
}
