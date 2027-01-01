// Online library: downloads: web requests (GET, or POST with one block) whose answer goes to another task block by block, or stays in the
// buffer if it has to fit there (web_download_check_answer).
// Begin with web_download_start. From then on web_download_run does one step for each state k_download_.. (the table
// g_online_download_steps); the functions of the steps say their number. web_request_free is the clean-up; for a request that is a part of
// another task it is web_request_shut_down, which does not free the memory. The caller fills in s_download_calls: whom to ask and to tell, and up
// to three tasks that run before the request, for a block, and at the end. The callback `full` says when the task for a block gets what is in the
// buffer, which need not be full for that.
//
// Most steps return 0 even on failure. They put the error in request->result and go to k_download_end so that step 7 closes the
// connection. If step 4 fails it goes to k_download_done at once, and only the clean-up closes the connection. web_request_run_steps returns the
// error as soon as the state is k_download_done. Only step 1, which is the same function for both kinds of requests (web_request_wait_delay),
// returns its error itself.
// @flags /O1 /Oi
#include "xonline_lib.h"

// The steps of a download, by its state: k_download_wait_before and so on.
extern const request_step g_online_download_steps[k_download_done];

// Nothing more is to be received: goes on with the task for the end, or ends if there is none. Goes to `failed` with an error of the
// callback `notify`.
#define BEGIN_AFTER(request, result) \
	if (request->download.after != 0) \
	{ \
		if (request->download.notify != 0) \
		{ \
			result = (this->*request->download.notify)(k_notify_after, request, request->download.after); \
			if (FAILED(result)) \
				goto failed; \
		} \
		request->state = k_download_wait_after; \
	} \
	else \
		request->state = k_download_end

// Waits as long as the limits demand, or connects at once if there is nothing to wait for. Goes to `failed` with an error.
#define WAIT_OR_CONNECT(request, result) \
	if (request->delay != 0) \
	{ \
		network_set_timer(&request->timer, request->event, request->delay); \
		request->state = k_download_wait_delay; \
	} \
	else \
	{ \
		result = web_request_connect(request); \
		if (FAILED(result)) \
			goto failed; \
		request->state = k_download_connect; \
	}

// Connects to another server, for which a callback has written the request; the time of the state begins again. Leaves the step.
#define CONNECT_AGAIN(request, result) \
	result = web_request_connect(request); \
	if (FAILED(result)) \
		goto failed; \
	request->state = k_download_connect; \
	request->started = GetTickCount(); \
	return 0;

// Step 0: runs the task that has to end before the request, then connects, at once or after the delay. If the task says
// k_request_not_needed, there is no request, and the task for the end comes next.
// @retail 0x3b9076
HRESULT c_client::web_download_wait_before(s_web_request *request)
{
	HRESULT result = task_continue(request->download.before);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if (result == k_request_not_needed)
	{
		BEGIN_AFTER(request, result);
		return 0;
	}
	WAIT_OR_CONNECT(request, result)
	return 0;
failed:
	request->result = result;
	request->state = k_download_end;
	return 0;
}

// Step 6: runs the task that has to end after the request. Its error becomes the one of the request.
// @retail 0x3b9136
HRESULT c_client::web_download_wait_after(s_web_request *request)
{
	HRESULT result = task_continue(request->download.after);
	if (result != 0)
	{
		request->state = k_download_end;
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
	request->state = k_download_done;
	return 0;
}

// Does the step for the state of a download (run function of the task). Returns 0 until all is done, then the result of the request; before that
// also the errors that web_request_run_steps and step 1 return at once.
// @retail 0x3b9174
HRESULT c_client::web_download_run(s_web_request *request)
{
	return web_request_run_steps(request, g_online_download_steps, k_download_done);
}

// Starts a download that the caller has filled in. Builds the request in its buffer and selects the first step. A request with a body
// uses POST. Otherwise it uses GET. With a time, GET asks for the bytes from `offset` on if the file has not changed since that time.
// If address.service is 0, a callback or the task before the request supplies the header. Without that task the result is E_INVALIDARG.
// As in the original a request with address.service 0 cannot have a body: the whole buffer counts as filled by the header, so that a
// body gives k_e_insufficient_buffer. With k_no_service the server is outside the services and this function writes the header as
// usual. Returns k_e_insufficient_buffer if the request does not fit. On error it shuts down the request but does not free it.
// @retail 0x3b91a8
HRESULT c_client::web_download_start(const char *path, const char *headers, dword headers_size, const void *body, dword size,
	const s_time *time, qword offset, s_web_request *request)
{
	HRESULT result;
	request->run = (request_step)&c_client::web_download_run;
	request->cleanup = (request_step)&c_client::web_request_free;
	memset(&request->timer, 0, sizeof(request->timer));
	result = web_request_make_event(request, 0);
	if (FAILED(result))
		goto failed;
	SetEvent(request->event);
	request->flags |= k_request_is_download;
	// the first step: the task before, or the wait for the limits, or the connection
	s_download_calls *calls;
	calls = &request->download;
	if (calls->before != 0)
	{
		if (calls->notify != 0)
		{
			result = (this->*calls->notify)(k_notify_before, request, calls->before);
			if (FAILED(result))
				goto failed;
		}
		request->state = k_download_wait_before;
	}
	else
		WAIT_OR_CONNECT(request, result)
	// the head of the request goes into the buffer, and the body after it
	request->data.size = request->buffer_size;
	request->data.data = request->buffer;
	qword length;
	length = size;
	if (request->address.service != 0)
	{
		if (body != 0)
			result = web_request_print_post(request->address.service, path, request->address.address, (char *)request->buffer,
				&request->data.size, headers, headers_size, length, request->flags);
		else
			result = web_request_print_get(request->address.service, path, request->address.address, (char *)request->buffer,
				&request->data.size, headers, headers_size, time, offset, request->flags);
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
			result = k_e_insufficient_buffer;
			goto failed;
		}
		memmove(request->buffer + used, body, size);
	}
	request->started = GetTickCount();
	goto done;
failed:
	web_request_shut_down(request);
done:
	return result;
}

// Checks an answer that has to fit into the buffer (callback when its head is read). Returns k_e_bad_net_resp for a status of 400 or more,
// k_e_insufficient_buffer for an answer that is too large, else 0. If it is too large, buffer_size becomes the size that would be needed,
// without its upper 32 bits.
// @retail 0x3b9328
HRESULT c_client::web_download_check_answer(s_web_request *request)
{
	if (request->status >= k_http_bad_request)
		return k_e_bad_net_resp;
	if (request->total > request->buffer_size)
	{
		request->buffer_size = (dword)request->total;
		return k_e_insufficient_buffer;
	}
	return 0;
}

// Returns 1 until all is received, then 0 (callback). If the size is not known, `total` is that of the buffer until the connection ends: a full
// buffer ends the download, too.
// @retail 0x3b9377
long c_client::web_download_wants_more(s_web_request *request)
{
	return request->done >= request->total ? 0 : 1;
}

// Gets how much is received, in bytes and percent; each of the three may be left out. Returns k_online_not_started without the client, else 0.
// @retail 0x3b93a3
HRESULT c_client::web_download_get_progress(s_web_request *request, dword *percent, qword *done, qword *total)
{
	if (this == 0)
		return k_online_not_started;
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

// Step 2: when the connection is made the request is sent. If the server cannot be reached, the callback `failed` may write a request for
// another one and return k_request_again: then it connects once more.
// @retail 0x3b9441
HRESULT c_client::web_download_connected(s_web_request *request)
{
	HRESULT result = task_continue(&request->connection);
	if (result == 0)
		return 0;
	if (FAILED(result))
	{
		// is there another server?
		if (request->download.failed != 0 && (this->*request->download.failed)(result, request) == k_request_again)
		{
			CONNECT_AGAIN(request, result)
		}
		goto failed;
	}
	socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
	result = socket_transfer_start(&request->connection, k_socket_send);
	if (FAILED(result))
		goto failed;
	request->flags |= k_request_event_comes;
	request->state = k_download_send;
	return 0;
failed:
	request->result = result;
	request->state = k_download_end;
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
	if ((request->flags & k_request_shut_down_sending) || request->address.address_first == 0)
		shutdown(request->connection.socket, SD_SEND);
	request->data.size = request->buffer_size;
	socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
	result = socket_transfer_start(&request->connection, k_socket_receive);
	if (FAILED(result))
		goto failed;
	request->flags |= k_request_event_comes;
	if (request->flags & k_request_size_unknown)
		request->total = request->buffer_size;
	request->used = 0;
	request->state = k_download_receive;
	request->head = k_head_reading;
	return 0;
failed:
	request->result = result;
	request->state = k_download_end;
	return 0;
}

// Step 4 processes the received bytes and decides what to do next. When the header ends, `answered` can ask for another server
// by returning k_request_again. An early end of the connection gives k_e_connection_reset unless the size is unknown.
// If `more` returns 0, the task goes straight to the final task or the end. If it returns an error, the download fails.
// Otherwise a nonzero result from `full` hands the buffer to the block task. A zero result starts another receive.
// @retail 0x3b958e
HRESULT c_client::web_download_received(s_web_request *request)
{
	dword size, head_ended;
	HRESULT result = task_continue(&request->connection);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = socket_transfer_get_result(&request->connection, &size, 0, 0);
	if (FAILED(result))
		goto failed;

	// The head line by line, then the content. When the head ends, `used` is what the buffer has of the content by then; later all counts
	if (size != 0)
	{
		result = web_request_read_head(request, size, (long *)&head_ended);
		if (FAILED(result))
			goto failed;
		if (head_ended != 0)
		{
			result = (this->*request->download.answered)(request);
			if (FAILED(result))
				goto failed;
			if (result == k_request_again)
			{
				closesocket(request->connection.socket);
				request->connection.socket = INVALID_SOCKET;
				CONNECT_AGAIN(request, result)
			}
			request->done += request->used;
		}
		else if (!(request->head & k_head_open))
		{
			request->done += size;
			request->used += size;
		}
	}
	else if (request->flags & k_request_size_unknown)
		request->total = request->done;
	else
		result = k_e_connection_reset;
	if (FAILED(result))
		goto failed;

	// the end, the task for a block, or more
	result = (this->*request->download.more)(request);
	if (FAILED(result))
		goto failed;
	if (result == 0)
	{
		BEGIN_AFTER(request, result);
		return 0;
	}
	if ((this->*request->download.full)(request) != 0)
	{
		if (request->download.notify != 0)
		{
			result = (this->*request->download.notify)(k_notify_block, request, request->download.block);
			if (FAILED(result))
				goto failed;
		}
		request->state = k_download_block;
		return 0;
	}
	RECEIVE_MORE(request, result)
	return 0;
failed:             // Receive and callback errors end the download with the first error saved.
	request->result = result;
	request->state = k_download_done;     // as in the original not k_download_end: the connection stays open until the clean-up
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
		shutdown(request->connection.socket, SD_BOTH);
		BEGIN_AFTER(request, result);
		return 0;
	}
	RECEIVE_MORE(request, result)
	request->state = k_download_receive;
	return 0;
failed:
	request->result = result;
	request->state = k_download_end;
	return 0;
}

// Starts an HTTP GET, optionally requesting bytes from an offset if the file has not changed since the supplied time.
// @retail 0x3b9856
HRESULT c_client::web_download_get(const char *path, const char *headers, dword headers_size, const s_time *time, qword offset, s_web_request *request)
{
	return web_download_start(path, headers, headers_size, 0, 0, time, offset, request);
}
