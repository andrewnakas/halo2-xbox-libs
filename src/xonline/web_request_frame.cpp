// Online library: what all web requests share: how often a method may be called, the steps with their time-out, connecting, the end.
// web_request.cpp (the usual request) and web_download.cpp (downloads) start here; web_request_run_steps is what both call again and again,
// web_request_shut_down ends a request. The text of requests and answers is in web_request_head.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"
#pragma intrinsic(_byteswap_ushort)

// s_method.flags: what happens to a call that comes too early. Without any of them it goes on at once
#define k_limit_add 1                    // it waits, after the wait of the last one
#define k_limit_refuse 2                 // it fails
#define k_limit_replace 4                // unless refused, it waits and marks the last request for replacement if still recorded

// Notes a call of a method and says in *delay how many ms it has to wait. If the last call was too short a time ago, this one waits, is
// refused (k_online_too_often), or waits and takes the place of the last one, as the flags of the method say. Only a recorded request
// can be replaced. Neither the first call nor a datagram records a request pointer. *number is the number of the call for
// web_request_end_call. For service 0, k_no_service and a method that is not in the table of its service nothing is noted, and delay and
// number are 0; any other service must be one of k_service_... `size` is not used.
// @retail 0x3c164b
HRESULT c_client::web_request_begin_call(dword service, dword method, s_web_request *request, qword size, dword *delay, dword *number)
{
	HRESULT result = 0;
	dword wait = 0;
	dword count = 0;
	if (service != 0 && service != k_no_service && method < g_online_service_methods[service - 1]->count)
	{
		s_method *entry = &g_online_service_methods[service - 1]->methods[method];
		dword slot = entry->count & (k_calls_kept - 1);
		dword now = GetTickCount();
		if (entry->count > 0)
		{
			if (entry->delay > 0)
			{
				// how long until the next call is allowed, counted from the last one
				s_call *call = &entry->calls[(slot - 1) & (k_calls_kept - 1)];
				long left = call->time + entry->delay;
				if (entry->flags & k_limit_add)
					left += call->delay;
				left -= now;
				if (left <= 0)
					goto store;
				// too early: what the method wants then
				if (entry->flags & k_limit_refuse)
				{
					result = k_online_too_often;
					if (!(entry->flags & k_limit_add))
						goto done;
					wait = left;               // with both flags it fails, but is noted
				}
				else if (entry->flags & k_limit_replace)
				{
					wait = left;
					s_web_request *other = call->request;
					if (other != 0 && !(other->flags & k_request_replaced))
					{
						other->flags |= k_request_replaced;
						SetEvent(other->event);
					}
				}
				else if (entry->flags & k_limit_add)
					wait = left;
			}
		}
		else
			request = 0;               // the first call is noted without its request: no later one can take its place
store:
		count = entry->count++;
		s_call *call = &entry->calls[slot];
		call->time = now;
		call->delay = wait;
		call->request = request;
	}
done:
	*delay = wait;
	*number = count;
	return result;
}

// Notes that a call has ended: a later one need not stop it anymore. Only for the last 8 calls, and never for the first one, which has the
// number 0. `request` and `started` (whether it has got as far as the connection) are not used.
// @retail 0x3c1756
void c_client::web_request_end_call(dword service, dword method, dword number, s_web_request *request, long started)
{
	if (service == 0 || service == k_no_service)
		return;
	if (method >= g_online_service_methods[service - 1]->count)
		return;
	s_method *entry = &g_online_service_methods[service - 1]->methods[method];
	if (number != 0 && (entry->count <= k_calls_kept || entry->count - number <= k_calls_kept))
	{
		GetTickCount();             // the result is not used
		entry->calls[number & (k_calls_kept - 1)].request = 0;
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
		request->flags |= k_request_own_event;
	}
	if (event != 0)
		*event = request->event;
	return 0;
}

// Does the step for the state of a request, looks at the time-out, and at the end sets the result. `steps` has one function for each
// state below `count`. State `count` means the request has ended. It signals the event if supplied unless k_request_event_comes is set.
// Returns what the step returns, mostly 0. At the end it returns the request error if there is one,
// else that of the server (the number in the line X-Err, or k_e_service_specific_error for a bad status), else k_online_done.
//
// These three results bypass the close step. A failure in step 4 of a download can also skip it. Cleanup closes any open socket.
// k_online_replaced means a later request takes the place of this one. Each call returns it without saving it in request->result.
// k_e_timeout means request->timeout ms have passed since request->started. Zero means no limit. A change of state starts
// the clock again, and so does a download that tries another server while connecting.
// E_NOTIMPL means the state does not exist.
// @retail 0x3c1dd5
HRESULT c_client::web_request_run_steps(s_web_request *request, const request_step *steps, dword count)
{
	HRESULT result = 0;
	dword state = request->state;
	if (request->state < count)
	{
		if (request->flags & k_request_replaced)
		{
			result = k_online_replaced;
			goto done;
		}
		result = (this->*steps[request->state])((s_request *)request);
	}
	else if (request->state != count)
	{
		request->state = count;
		request->result = E_NOTIMPL;
	}
	// the end: the result
	if (request->state == count)
	{
		network_set_timer(&request->timer, 0, k_never);
		if (SUCCEEDED(request->result))
		{
			if (request->server_result != 0)
				request->result = request->server_result;
			else
				request->result = k_online_done;
		}
		result = request->result;
	}
	else
	{
		// a new state: its time begins
		if (request->state != state)
		{
			request->started = GetTickCount();
			if (request->event != 0 && request->timeout != 0)
				network_set_timer(&request->timer, request->event, request->timeout);
		}
		// has the state taken too long?
		if (request->timeout != 0 && GetTickCount() - request->started >= request->timeout)
		{
			request->state = count;
			request->result = k_e_timeout;
			result = request->result;
		}
	}
done:
	if (request->event != 0 && !(request->flags & k_request_event_comes))
		SetEvent(request->event);
	else
		request->flags &= ~k_request_event_comes;
	return result;
}

// Builds an IPv4 socket address, converting the service port to network byte order and preserving the IP address.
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
	if (request->flags & k_request_plain_socket)
		setsockopt(socket, SOL_SOCKET, k_option_plain, this, k_option_plain_size);    // the client itself is the value
	socket_connect_init(socket, request->event, connection);
	return socket_connect_start(&address, connection);
}

// Takes a request out of the table of limits, if it is still noted there.
__forceinline void forget_if_counted(c_client *client, s_web_request *request)
{
	if (request->flags & k_request_counted)
	{
		client->web_request_forget_call(request);
		request->flags &= ~k_request_counted;
	}
}

// Closes the socket. Closes the file unless k_request_keeps_file is set. Forgets the call and runs the end callback if supplied.
// It then closes the event if web_request_make_event made it. May be called more than once. What is closed is marked, but the
// callback runs each time.
// @retail 0x3c1f83
void c_client::web_request_shut_down(s_web_request *request)
{
	network_set_timer(&request->timer, 0, k_never);
	long *socket = &request->connection.socket;
	if (*socket != INVALID_SOCKET && *socket != 0)
	{
		closesocket(*socket);
		*socket = INVALID_SOCKET;
	}
	if (request->transfer.file != INVALID_HANDLE_VALUE && request->transfer.file != 0 && !(request->flags & k_request_keeps_file))
	{
		CloseHandle(request->transfer.file);
		request->transfer.file = INVALID_HANDLE_VALUE;
	}
	if (request->flags & k_request_is_download)
	{
		forget_if_counted(this, request);
		if (request->download.close != 0)
			(this->*request->download.close)(request);
	}
	else
	{
		forget_if_counted(this, request);
		if (request->stream.close != 0)
			(this->*request->stream.close)((s_request *)request);
	}
	if (request->flags & k_request_own_event)
	{
		CloseHandle(request->event);
		request->event = 0;
		request->flags &= ~k_request_own_event;
	}
}

// Shuts down the request or download and returns its memory to the library heap or the title according to its allocation.
// @retail 0x3c2032
void c_client::web_request_free(s_web_request *request)
{
	web_request_shut_down(request);
	if (request->pooled != 0)
		heap_free(request);
	else
		memory_free_untagged(request);
}
