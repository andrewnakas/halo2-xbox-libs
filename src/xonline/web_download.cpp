// Online library: downloads: web requests (GET, or POST with one block) whose answer goes to another task block by block.
// Begin with web_download_start. From then on web_download_run does one step for each state DOWNLOAD_.. (the table
// g_online_download_steps); the functions of the steps say their number. web_request_free is the clean-up. The caller fills in
// s_download_calls: whom to ask and to tell, and up to three tasks that run before the request, for each full buffer, and at the end.
//
// Each step returns 0 also when it has failed: the error goes into request->result and the state to DOWNLOAD_END. Then
// web_request_run_steps returns it as soon as the state is DOWNLOAD_DONE.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern const request_step g_online_download_steps[DOWNLOAD_DONE];

// Step 0: runs the task that has to end before the request, then connects, at once or after the delay. If the task says
// REQUEST_NOT_NEEDED, there is no request, and the task for the end comes next.
// @retail 0x3b9076
HRESULT c_client::web_download_wait_before(s_web_request *request)
{
	HRESULT result = task_continue(request->download.before);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if (result == REQUEST_NOT_NEEDED)
	{
		if (request->download.after == 0)
		{
			request->state = DOWNLOAD_END;
			return 0;
		}
		if (request->download.notify != 0)
		{
			result = (this->*request->download.notify)(NOTIFY_AFTER, request, request->download.after);
			if (FAILED(result))
				goto failed;
		}
		request->state = DOWNLOAD_WAIT_AFTER;
		return 0;
	}
	if (request->delay != 0)
	{
		network_set_timer(&request->timer, request->event, request->delay);
		request->state = DOWNLOAD_WAIT_DELAY;
		return 0;
	}
	result = web_request_connect(request);
	if (FAILED(result))
		goto failed;
	request->state = DOWNLOAD_CONNECT;
	return 0;
failed:
	request->result = result;
	request->state = DOWNLOAD_END;
	return 0;
}

// Step 6: runs the task that has to end after the request. Its error becomes the one of the request.
// @retail 0x3b9136
HRESULT c_client::web_download_wait_after(s_web_request *request)
{
	HRESULT result = task_continue(request->download.after);
	if (result != 0)
	{
		request->state = DOWNLOAD_END;
		if (FAILED(result))
			request->result = result;
	}
	return 0;
}

// Step 7: closes the connection and whatever else the request has open. The request itself stays until its clean-up.
// @retail 0x3b915c
HRESULT c_client::web_download_close(s_web_request *request)
{
	web_request_shut_down(request);
	request->state = DOWNLOAD_DONE;
	return 0;
}

// Run of a download: does the step for its state. Returns 0 until all is done, then the result of the request.
// @retail 0x3b9174
HRESULT c_client::web_download_run(s_web_request *request)
{
	return web_request_run_steps(request, g_online_download_steps, DOWNLOAD_DONE);
}

// Starts a download that is filled in already: writes the request into its buffer and begins with the first step that is needed.
// With a body it is a POST. Else it is a GET, and with a time it asks only for the bytes from `offset` on, if the file has not
// changed since. An address without a service means that a callback or the task before writes the request (E_INVALIDARG if there is
// no such task). After an error the request is shut down but not freed; E_BUFFER_TOO_SMALL if it does not fit into the buffer.
// @retail 0x3b91a8
HRESULT c_client::web_download_start(const char *path, const char *headers, dword headers_size, const void *body, dword size, const s_time *time, qword offset, s_web_request *request)
{
	HRESULT result;
	request->run = (request_step)&c_client::web_download_run;
	request->cleanup = (request_step)&c_client::web_request_free;
	memset(&request->timer, 0, sizeof(request->timer));
	result = web_request_make_event(request, 0);
	if (FAILED(result))
		goto failed;
	function_2d61cb(request->event);
	request->flags |= REQUEST_IS_DOWNLOAD;
	s_download_calls *calls = &request->download;
	if (calls->before != 0)
	{
		if (calls->notify != 0)
		{
			result = (this->*calls->notify)(NOTIFY_BEFORE, request, calls->before);
			if (FAILED(result))
				goto failed;
		}
		request->state = DOWNLOAD_WAIT_BEFORE;
	}
	else if (request->delay != 0)
	{
		network_set_timer(&request->timer, request->event, request->delay);
		request->state = DOWNLOAD_WAIT_DELAY;
	}
	else
	{
		result = web_request_connect(request);
		if (FAILED(result))
			goto failed;
		request->state = DOWNLOAD_CONNECT;
	}
	request->data.size = request->buffer_size;
	request->data.data = request->buffer;
	qword length;
	length = size;
	if (request->address.service != 0)
	{
		if (body != 0)
			result = web_request_print_post(request->address.service, path, request->address.address, (char *)request->buffer, &request->data.size, headers, headers_size, length, request->flags);
		else
			result = web_request_print_get(request->address.service, path, request->address.address, (char *)request->buffer, &request->data.size, headers, headers_size, time, offset, request->flags);
	}
	else if (request->download.before == 0)
		result = E_INVALIDARG;
	if (FAILED(result))
		goto failed;
	if (body != 0 && (dword)length != 0)
	{
		dword used = request->data.size;
		request->data.size = used + size;
		if (request->data.size > request->buffer_size)
		{
			result = E_BUFFER_TOO_SMALL;
			goto failed;
		}
		memmove(request->buffer + used, body, size);
	}
	request->started = function_3314b0();
	goto done;
failed:
	web_request_shut_down(request);
done:
	return result;
}

// Callback when the head of the answer is read, for downloads that have to fit into the buffer: E_BAD_NET_REPLY for a status from 400
// on, E_BUFFER_TOO_SMALL for an answer that is too large. buffer_size is then the size that would be needed.
// @retail 0x3b9328
HRESULT c_client::web_download_check_answer(s_web_request *request)
{
	if (request->status >= HTTP_BAD_REQUEST)
		return E_BAD_NET_REPLY;
	if (request->total > request->buffer_size)
	{
		request->buffer_size = (dword)request->total;
		return E_BUFFER_TOO_SMALL;
	}
	return 0;
}

// Callback: 1 until all is received.
// @retail 0x3b9377
long c_client::web_download_wants_more(s_web_request *request)
{
	return request->done >= request->total ? 0 : 1;
}

// How much is received, in bytes and percent; each of the three may be left out. ONLINE_NOT_STARTED without the client, else 0.
// @retail 0x3b93a3
HRESULT c_client::web_download_get_progress(s_web_request *request, dword *percent, qword *done, qword *total)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (done != 0)
		*done = request->done;
	if (total != 0)
		*total = request->total;
	if (percent != 0)
	{
		if (request->total != 0)
		{
			*percent = (dword)(request->done * 100 / request->total);
			if (*percent > 100)
				*percent = 100;
		}
		else
			*percent = 0;
	}
	return 0;
}

// Step 2: when the connection is made the request is sent. If there is none, a callback may write a request for another server: then it
// connects again.
// @retail 0x3b9441
HRESULT c_client::web_download_connected(s_web_request *request)
{
	HRESULT result = task_continue(&request->connection);
	if (result == 0)
		return 0;
	if (FAILED(result))
	{
		if (request->download.failed != 0 && (this->*request->download.failed)(result, request) == REQUEST_AGAIN)
		{
			result = web_request_connect(request);
			if (FAILED(result))
				goto failed;
			request->state = DOWNLOAD_CONNECT;
			request->started = function_3314b0();
			return 0;
		}
		goto failed;
	}
	socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
	result = socket_transfer_start(&request->connection, 1);
	if (FAILED(result))
		goto failed;
	request->flags |= REQUEST_EVENT_COMES;
	request->state = DOWNLOAD_SEND;
	return 0;
failed:
	request->result = result;
	request->state = DOWNLOAD_END;
	return 0;
}

// Step 3: when the request is sent, begins to receive the answer.
// @retail 0x3b94de
HRESULT c_client::web_download_sent(s_web_request *request)
{
	HRESULT result = task_continue(&request->connection);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if ((request->flags & REQUEST_SHUT_DOWN_SENDING) || request->address.address_first == 0)
		shutdown(request->connection.socket, SHUT_DOWN_SENDING);
	request->data.size = request->buffer_size;
	socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
	result = socket_transfer_start(&request->connection, 0);
	if (FAILED(result))
		goto failed;
	request->flags |= REQUEST_EVENT_COMES;
	if (request->flags & REQUEST_SIZE_UNKNOWN)
		request->total = request->buffer_size;
	request->used = 0;
	request->state = DOWNLOAD_RECEIVE;
	request->head = HEAD_READING;
	return 0;
failed:
	request->result = result;
	request->state = DOWNLOAD_END;
	return 0;
}

// Step 4: takes what was received. When all is there, the task for the end comes next; when the buffer has to be emptied, the task for
// a block; else more is received. A connection that ends early is an error (E_CONNECTION_RESET), unless the size is not known. The
// callback for the head may ask for another server with REQUEST_AGAIN.
// @retail 0x3b958e
HRESULT c_client::web_download_received(s_web_request *request)
{
	dword size, body;
	HRESULT result = task_continue(&request->connection);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = socket_transfer_get_result(&request->connection, &size, 0, 0);
	if (FAILED(result))
		goto failed;
	if (size != 0)
	{
		result = web_request_read_head(request, size, (long *)&body);
		if (FAILED(result))
			goto failed;
		if (body != 0)
		{
			result = (this->*request->download.answered)(request);
			if (FAILED(result))
				goto failed;
			if (result == REQUEST_AGAIN)
			{
				closesocket(request->connection.socket);
				request->connection.socket = INVALID_SOCKET;
				result = web_request_connect(request);
				if (FAILED(result))
					goto failed;
				request->state = DOWNLOAD_CONNECT;
				request->started = function_3314b0();
				return 0;
			}
			request->done += request->used;
		}
		else if (!(request->head & HEAD_OPEN))
		{
			request->done += size;
			request->used += size;
		}
	}
	else if (request->flags & REQUEST_SIZE_UNKNOWN)
		request->total = request->done;
	else
		result = E_CONNECTION_RESET;
	if (FAILED(result))
		goto failed;
	result = (this->*request->download.more)(request);
	if (FAILED(result))
		goto failed;
	if (result == 0)
	{
		if (request->download.after != 0)
		{
			if (request->download.notify != 0)
			{
				result = (this->*request->download.notify)(NOTIFY_AFTER, request, request->download.after);
				if (FAILED(result))
					goto failed;
			}
			request->state = DOWNLOAD_WAIT_AFTER;
		}
		else
			request->state = DOWNLOAD_END;
		return 0;
	}
	if ((this->*request->download.full)(request) != 0)
	{
		if (request->download.notify != 0)
		{
			result = (this->*request->download.notify)(NOTIFY_BLOCK, request, request->download.block);
			if (FAILED(result))
				goto failed;
		}
		request->state = DOWNLOAD_BLOCK;
		return 0;
	}
	request->data.data = request->buffer + request->used;
	request->data.size = request->buffer_size - request->used;
	socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
	result = socket_transfer_start(&request->connection, 0);
	if (FAILED(result))
		goto failed;
	request->flags |= REQUEST_EVENT_COMES;
	return 0;
failed:
	request->result = result;
	request->state = DOWNLOAD_DONE;     // as in the original: not DOWNLOAD_END, so that only the clean-up closes the connection
	return 0;
}

// Step 5: when the task for the block has taken the buffer, receives more, or goes on with the end. The task sets request->used to what
// it has left in the buffer.
// @retail 0x3b9781
HRESULT c_client::web_download_block_done(s_web_request *request)
{
	HRESULT result = task_continue(request->download.block);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = (this->*request->download.more)(request);
	if (FAILED(result))
		goto failed;
	if (result == 0)
	{
		shutdown(request->connection.socket, SHUT_DOWN_BOTH);
		if (request->download.after != 0)
		{
			if (request->download.notify != 0)
			{
				result = (this->*request->download.notify)(NOTIFY_AFTER, request, request->download.after);
				if (FAILED(result))
					goto failed;
			}
			request->state = DOWNLOAD_WAIT_AFTER;
		}
		else
			request->state = DOWNLOAD_END;
		return 0;
	}
	request->data.data = request->buffer + request->used;
	request->data.size = request->buffer_size - request->used;
	socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
	result = socket_transfer_start(&request->connection, 0);
	if (FAILED(result))
		goto failed;
	request->flags |= REQUEST_EVENT_COMES;
	request->state = DOWNLOAD_RECEIVE;
	return 0;
failed:
	request->result = result;
	request->state = DOWNLOAD_END;
	return 0;
}

// Starts a download with GET; see web_download_start.
// @retail 0x3b9856
HRESULT c_client::web_download_get(const char *path, const char *headers, dword headers_size, const s_time *time, qword offset, s_web_request *request)
{
	return web_download_start(path, headers, headers_size, 0, 0, time, offset, request);
}
