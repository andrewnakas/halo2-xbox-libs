// Online library: downloads: web requests (GET, or POST with one block) whose answer goes to another task block by block.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define HTTP_BAD_REQUEST 400                 // the first of the errors

extern const request_step g_online_download_steps[DOWNLOAD_DONE];

// Step 0: runs the task that has to end before the request. It may say that no request is needed.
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
		function_3cf990(&request->timer, request->event, request->delay);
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

// Step 6: runs the task that has to end after the request.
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

// Step 7: closes the connection and whatever else the request has open.
// @retail 0x3b915c
HRESULT c_client::web_download_close(s_web_request *request)
{
	web_request_shut_down(request);
	request->state = DOWNLOAD_DONE;
	return 0;
}

// Run of a download: does the step for its state.
// @retail 0x3b9174
HRESULT c_client::web_download_run(s_web_request *request)
{
	return web_request_run_steps(request, g_online_download_steps, DOWNLOAD_DONE);
}

// Starts a download. With a body it is a POST, else a GET, on wish from a place in the file on.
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
	s_download_calls *stream = &request->download;
	if (stream->before != 0)
	{
		if (stream->notify != 0)
		{
			result = (this->*stream->notify)(NOTIFY_BEFORE, request, stream->before);
			if (FAILED(result))
				goto failed;
		}
		request->state = DOWNLOAD_WAIT_BEFORE;
	}
	else if (request->delay != 0)
	{
		function_3cf990(&request->timer, request->event, request->delay);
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

// Callback when the head of the answer is read: an error for a status from 400 on or an answer that is too large for the
// buffer. The size that is needed is stored.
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

// Callback: true until all is received.
// @retail 0x3b9377
long c_client::web_download_wants_more(s_web_request *request)
{
	return request->done >= request->total ? 0 : 1;
}

// How much is received, in bytes and percent.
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

// Step 2: when the connection is made the request is sent. If it fails a callback may give another server.
// @retail 0x3b9441
HRESULT c_client::web_download_connected(s_web_request *request)
{
	HRESULT result = task_continue(&request->receive);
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
	socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
	result = socket_transfer_start(&request->receive, 1);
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

// Step 3: when the request is sent the answer is received.
// @retail 0x3b94de
HRESULT c_client::web_download_sent(s_web_request *request)
{
	HRESULT result = task_continue(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if ((request->flags & REQUEST_SHUT_DOWN_SENDING) || request->address.address_first == 0)
		function_3cd19e(request->receive.socket, SHUT_DOWN_SENDING);
	request->data.size = request->buffer_size;
	socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
	result = socket_transfer_start(&request->receive, 0);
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

// Step 4: takes what was received; at the end, or when the buffer has to be emptied, the task for it comes next, else more is
// received.
// @retail 0x3b958e
HRESULT c_client::web_download_received(s_web_request *request)
{
	dword size, body;
	HRESULT result = task_continue(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = socket_transfer_get_result(&request->receive, &size, 0, 0);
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
				function_3cd193(request->receive.socket);
				request->receive.socket = -1;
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
	socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
	result = socket_transfer_start(&request->receive, 0);
	if (FAILED(result))
		goto failed;
	request->flags |= REQUEST_EVENT_COMES;
	return 0;
failed:
	request->result = result;
	request->state = DOWNLOAD_DONE;
	return 0;
}

// Step 5: when the task for the block is finished, receives more or ends.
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
		function_3cd19e(request->receive.socket, SHUT_DOWN_BOTH);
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
	socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
	result = socket_transfer_start(&request->receive, 0);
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

// Starts a download without a body.
// @retail 0x3b9856
HRESULT c_client::web_download_get(const char *path, const char *headers, dword headers_size, const s_time *time, qword offset, s_web_request *request)
{
	return web_download_start(path, (const char *)headers, headers_size, 0, 0, time, offset, (s_web_request *)request);
}
