// Online library: the usual web request: a POST, the answer goes into a buffer. Three ways in:
//   web_request_send    makes a request with a body in memory, starts it and hands it to the caller
//   web_request_init    the same for a request that is part of another task
//   web_request_start   starts a request that the caller has filled in, as for a body from a file (storage_upload.cpp)
// From then on web_request_run does one step for each state k_request_state_.. (the table g_online_request_steps); the functions of the
// steps say their number. 0 means that it wants to be called again. When it has ended, or when a part of the answer is ready
// (k_request_part_ready), the caller reads the answer with web_request_get_results. Clean-up is web_request_free; a request that is part of
// another task only needs web_request_shut_down. What both kinds of requests share is in web_request_frame.cpp and web_request_head.cpp.
//
// The body comes block by block, from memory or from a file. s_upload_calls says from where: `notify` asks for the next block, and the
// task `block` runs until it is there. A step that fails puts the error into request->result, and the state goes to k_request_state_end;
// only step 1 is different.
// @flags /O1 /Oi
#include "xonline_lib.h"

// s_request.state of the usual request
#define k_request_state_wait_before 0
#define k_request_state_wait_delay 1
#define k_request_state_connect 2
#define k_request_state_block 3                // waits for the next block of the body
#define k_request_state_send 4
#define k_request_state_receive 5
#define k_request_state_receive_part 6         // the same with k_request_by_parts
#define k_request_state_part_full 7            // until the caller has read the part
#define k_request_state_wait_after 8
#define k_request_state_end 9
#define k_request_state_done 10

#define k_request_tag 0x2022                   // tag of the memory block
#define WHOLE_DWORDS(size) (((size) + 3) & ~3)   // rounded up: a file is read to such an address

// The steps of a request, by its state: k_request_state_wait_before and so on.
extern const request_step g_online_request_steps[k_request_state_done];

// Step 1, for both kinds of requests (the numbers of the states are the same so far): waits the time that the limits demand, then
// connects. As in the original the request does not end if the connection cannot begin: the error is returned once, but the state
// goes on, and a caller that calls again waits for a connection that does not exist.
// @retail 0x3b9105
HRESULT c_client::web_request_wait_delay(s_web_request *request)
{
	if (GetTickCount() - request->started >= request->delay)
	{
		request->delay = 0;
		HRESULT result = web_request_connect(request);
		request->state = k_download_connect;
		return result;
	}
	return 0;
}

// Forgets a request that has ended in the table of limits, if it is still among the last 8 calls of its method; that there was a call, and
// when, stays noted.
// @retail 0x3b9187
void c_client::web_request_forget_call(s_web_request *request)
{
	web_request_end_call(request->address.service, request->method, request->number, request, request->state > k_download_wait_delay);
}

// Nothing more is to be received: goes on with the task for the end, or ends if there is none. Goes to `failed` with an error of the
// callback `notify`.
#define BEGIN_AFTER(request, result) \
	if (request->stream.after != 0) \
	{ \
		if (request->stream.notify != 0) \
		{ \
			result = (this->*request->stream.notify)(k_notify_after, request, request->stream.after); \
			if (FAILED(result)) \
				goto failed; \
		} \
		request->state = k_request_state_wait_after; \
	} \
	else \
		request->state = k_request_state_end;

// Step 0: runs the task that has to end before the request, then connects, at once or after the delay. If the task says
// k_request_not_needed, there is no request, and the task for the end comes next.
// @retail 0x3b987b
HRESULT c_client::web_request_wait_before(s_request *request)
{
	HRESULT result = task_continue(request->stream.before);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if (result == k_request_not_needed)
	{
		// no request: on to the task for the end, or to the end. The same as BEGIN_AFTER, which gives other code here
		result = 0;
		if (request->stream.after != 0)
		{
			if (request->stream.notify != 0)
			{
				result = (this->*request->stream.notify)(k_notify_after, request, request->stream.after);
				if (FAILED(result))
					goto failed;
				result = 0;
			}
			request->state = k_request_state_wait_after;
			goto done;
		}
		request->state = k_request_state_end;
		goto done;
	}
	if (request->delay != 0)
	{
		network_set_timer(&request->timer, request->event, request->delay);
		request->state = k_request_state_wait_delay;
		return 0;
	}
	result = web_request_connect(request);
	if (FAILED(result))
		goto failed;
	request->state = k_request_state_connect;
	return 0;
failed:
	request->result = result;
	request->state = k_request_state_end;
done:
	return result;
}

// Tells the owner of the body that the next block is wanted, and goes on with the task for it. Goes to `failed` with an error of the
// callback `notify`.
#define BEGIN_BLOCK(request, result) \
	s_upload_calls *calls; \
	calls = &request->stream; \
	if (calls->notify != 0) \
	{ \
		result = (this->*calls->notify)(k_notify_block, request, calls->block); \
		if (FAILED(result)) \
			goto failed; \
	} \
	request->state = k_request_state_block

// Step 2: when the connection is made, asks for the first block of the body; it goes out together with the head.
// @retail 0x3b990e
HRESULT c_client::web_request_connected(s_request *request)
{
	HRESULT result = task_continue(&request->connection);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	request->flags |= k_request_head_unsent;
	request->done = 0;
	request->sent = 0;
	request->used = 0;
	request->head = request->data.size;
	BEGIN_BLOCK(request, result);
	return 0;
failed:
	request->result = result;
	request->state = k_request_state_end;
	return result;
}

// Step 8: runs the task that has to end after the request. Its error becomes the one of the request.
// @retail 0x3b998c
HRESULT c_client::web_request_wait_after(s_request *request)
{
	HRESULT result = task_continue(request->stream.after);
	if (result != 0)
	{
		request->state = k_request_state_end;
		if (FAILED(result))
		{
			request->result = result;
			return result;
		}
	}
	return 0;
}

// Step 9: closes the connection and whatever else the request has open. The answer stays until the clean-up.
// @retail 0x3b99b4
HRESULT c_client::web_request_close(s_request *request)
{
	web_request_shut_down(request);
	request->state = k_request_state_done;
	return request->result;
}

// Does the step for the state of a request (run function of the task). Returns 0 until all is done, then the result of the request; in between
// also k_request_part_ready, when the caller has to take a part of the answer, and the error of a step that has just failed.
// @retail 0x3b99cd
HRESULT c_client::web_request_run(s_request *request)
{
	return web_request_run_steps(request, g_online_request_steps, k_request_state_done);
}

// Starts a request that is filled in already: writes the head and a first part of the body into the buffer, and begins with the first
// step that is needed. `body` may be 0; it comes in front of the request->size bytes that the callbacks bring. If address.service is 0 the
// task before writes the request (E_INVALIDARG if there is none); the head then counts as large as the buffer, so that there must be no `body`.
// After an error the request is shut down but not freed; for k_e_insufficient_buffer request->data.size says how much is needed: for the head
// alone if even that does not fit, else for both.
// @retail 0x3b99e0
HRESULT c_client::web_request_start(const char *path, const char *headers, dword headers_size, const void *body, dword size, s_request *request)
{
	HRESULT result;
	qword length;
	request->run = &c_client::web_request_run;
	request->cleanup = (request_step)&c_client::web_request_free;
	memset(&request->timer, 0, sizeof(request->timer));
	result = web_request_make_event(request, 0);
	if (FAILED(result))
		goto failed;
	SetEvent(request->event);
	request->flags &= ~k_request_is_download;
	// the first step: the task before, or the wait for the limits, or the connection
	s_upload_calls *calls;
	calls = &request->stream;
	if (calls->before != 0)
	{
		if (calls->notify != 0)
		{
			result = (this->*calls->notify)(k_notify_before, request, calls->before);
			if (FAILED(result))
				goto failed;
		}
		request->state = k_request_state_wait_before;
	}
	else if (request->delay != 0)
	{
		network_set_timer(&request->timer, request->event, request->delay);
		request->state = k_request_state_wait_delay;
	}
	else
	{
		result = web_request_connect(request);
		if (FAILED(result))
			goto failed;
		request->state = k_request_state_connect;
	}
	// the head of the request goes into the buffer, and `body` after it
	length = request->size;
	request->data.size = request->buffer_size;
	request->data.data = request->buffer;
	if (body != 0)
		length += size;
	if (request->address.service != 0)
		result = web_request_print_post(request->address.service, path, request->address.address, (char *)request->buffer, &request->data.size,
			headers, headers_size, length, request->flags);
	else if (request->stream.before == 0)
		result = E_INVALIDARG;
	if (FAILED(result))
		goto failed;
	if (body != 0 && size != 0)
	{
		dword offset = request->data.size;
		request->data.size = offset + size;
		if (request->data.size > request->buffer_size)
		{
			result = k_e_insufficient_buffer;
			goto failed;
		}
		memmove(request->buffer + offset, body, size);
	}
	request->started = GetTickCount();
	return result;
failed:
	web_request_shut_down(request);
	return result;
}

// Returns 1 until the whole body is sent, then 0 (callback). A first part that web_request_start has put after the head does not count here.
// @retail 0x3b9b4f
HRESULT c_client::web_request_has_more(s_request *request)
{
	if (request->sent >= request->size)
		return 0;
	return 1;
}

// Does nothing: the callback for requests that need none. Returns 0.
// @retail 0x3b9b7b
HRESULT c_client::web_request_no_callback(s_request *request)
{
	return 0;
}

// Copies the next part of the body from memory after what is in the buffer (callback before each block).
// @retail 0x3b9b80
HRESULT c_client::web_request_copy_block(long what, s_request *request, s_task *)
{
	if (what == k_notify_block)
	{
		dword size = request->buffer_size - request->data.size;
		byte *to = request->data.data + request->data.size;
		dword left = request->transfer.size - request->used;
		const byte *from = (const byte *)((byte *)request->transfer.data + request->used);
		if (left < size)
			size = left;
		memcpy(to, from, size);
		request->used += size;
		request->data.size += size;
		request->wait.state = k_part_comes;
	}
	return 0;
}

// Returns k_online_done at once, because a block that comes from memory is always there (run function of the task for a block).
// @retail 0x3b9be5
HRESULT c_client::web_request_block_ready(s_task *)
{
	return k_online_done;
}

// Waits for the part of the file that is being read. It was read to an address that can be divided by 4; moves it down to the end of what is
// in the buffer. An error goes into request->result.
// @retail 0x3b9bed
HRESULT c_client::web_request_file_read(s_request *request)
{
	dword size;
	HRESULT result = task_continue(&request->transfer);
	if (result == 0)
		return 0;
	if (SUCCEEDED(result))
		result = file_transfer_get_result(&request->transfer, &size, 0);
	if (FAILED(result))
		request->result = result;
	else
	{
		request->done += size;
		dword length = request->data.size;
		dword offset = WHOLE_DWORDS(length);
		if (offset != length)
		{
			byte *to = request->data.data + length;
			memmove(to, to - length + offset, size);
		}
		request->data.size += size;
		request->data.data = request->buffer;
	}
	request->wait.state = k_part_ready;
	return 0;
}

// Waits until a block is read from a file (run function of the task for a block). Returns 0 until then, k_online_done when it is there, or the
// error. Returns E_FAIL if it is called once more before the next block was asked for.
// @retail 0x3b9c7e
HRESULT c_client::web_request_file_run(s_task *wait)
{
	HRESULT result = 0;
	s_request *request = (s_request *)((byte *)wait - (dword)&((s_request *)0)->wait);   // the request that has this task
	if (request->wait.state == k_part_comes)
		result = web_request_file_read(request);
	else
	{
		request->wait.state = k_part_ready;
		request->result = E_FAIL;
	}
	if (request->wait.state == k_part_ready)
	{
		result = request->result;
		if (SUCCEEDED(result))
			result = k_online_done;
	}
	return result;
}

// Gets how much of the body is sent, in bytes and percent; each of the three may be left out. The head does not count, nor a first part that
// web_request_start has put after it. Returns k_online_not_started without the client, else 0.
// @retail 0x3b9cc5
HRESULT c_client::web_request_get_progress(s_request *request, dword *percent, qword *sent, qword *size)
{
	if (this == 0)
		return k_online_not_started;
	if (sent != 0)
		*sent = request->sent;
	if (size != 0)
		*size = request->size;
	if (percent != 0)
	{
		if (request->size != 0)
		{
			*percent = (dword)(request->sent * 100 / request->size);
			if (*percent > 100)
				*percent = 100;
		}
		else
			*percent = 0;
	}
	return 0;
}

// Gives the answer of a request with its status, sizes in bytes and date; each may be left out. `size` is what is in the buffer now, `done`
// what has come so far, `total` the size of the whole content. With k_request_size_unknown `total` is the size of the buffer until the server says
// how much it is or, if it never does, until the connection ends. Bytes that went to request->reply do not count. If the answer comes in
// parts the buffer is free for the next one after this. Returns the result of the request, or k_online_not_started without the client.
// @retail 0x3b9d63
HRESULT c_client::web_request_get_results(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, qword *date)
{
	if (this == 0)
		return k_online_not_started;
	task_no_op((long)request);      // does nothing
	if (data != 0)
		*data = request->buffer;
	if (size != 0)
		*size = request->used;
	if (done != 0)
		*done = request->done;
	if (total != 0)
		*total = request->total;
	if (status != 0)
		*status = request->status;
	if (date != 0)
		*date = request->date_value;
	request->flags &= ~k_request_part_full;
	return request->result;
}

// Begins to send what is in request->data.
__forceinline HRESULT send_data(c_client *client, s_request *request)
{
	client->socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
	return client->socket_transfer_start(&request->connection, k_socket_send);
}

// Step 3: runs the task for the block; when it is there, sends it.
// @retail 0x3b9dff
HRESULT c_client::web_request_send_block(s_request *request)
{
	HRESULT result = task_continue(request->stream.block);
	if (result == 0)
		return 0;
	if (SUCCEEDED(result))
		result = send_data(this, request);
	if (FAILED(result))
	{
		request->result = result;
		request->state = k_request_state_end;
		return result;
	}
	request->flags |= k_request_event_comes;
	request->state = k_request_state_send;
	return 0;
}

// Begins to receive into the whole buffer.
__forceinline HRESULT receive_first(c_client *client, s_request *request)
{
	request->data.data = request->buffer;
	request->data.size = request->buffer_size;
	client->socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
	return client->socket_transfer_start(&request->connection, k_socket_receive);
}

// Step 4: when something is sent: sends the rest of the block, asks for the next one, or begins to receive the answer.
// @retail 0x3b9e65
HRESULT c_client::web_request_block_sent(s_request *request)
{
	dword size;
	dword sent;
	HRESULT result = task_continue(&request->connection);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = socket_transfer_get_result(&request->connection, &size, 0, 0);
	if (FAILED(result))
		goto failed;
	// the bytes of the head do not count as sent. As in the original it is not tested whether the first send has covered the whole head:
	// if it has not, the difference is below 0 and the progress of the request too large by 4 GB
	sent = size;
	if (request->flags & k_request_head_unsent)
	{
		sent -= request->head;
		request->head = 0;
		request->flags &= ~k_request_head_unsent;
	}
	request->sent += sent;
	result = (this->*request->stream.more)(request);
	if (FAILED(result))
		goto failed;
	if (result == 0)
	{
		// that was all of the body: now the answer
		if ((request->flags & k_request_shut_down_sending) || !request->address.address_first)
			shutdown(request->connection.socket, SD_SEND);
		result = receive_first(this, request);
		if (FAILED(result))
			goto failed;
		request->flags |= k_request_event_comes;
		request->done = 0;
		if (request->flags & k_request_size_unknown)
			request->total = request->buffer_size;
		else
			request->total = 0;
		request->used = 0;
		request->head = k_head_reading;
		request->state = request->flags & k_request_by_parts ? k_request_state_receive_part : k_request_state_receive;
	}
	else if (size < request->data.size)
	{
		// not the whole block went out: the rest of it
		request->data.data += size;
		request->data.size -= size;
		result = send_data(this, request);
		if (FAILED(result))
			goto failed;
		request->flags |= k_request_event_comes;
	}
	else
	{
		// the next block
		request->data.data = request->buffer;
		request->data.size = 0;
		BEGIN_BLOCK(request, result);
	}
	return 0;
failed:
	request->result = result;
	request->state = k_request_state_end;
	return result;
}

// Takes what was received: first the lines of the head, then the bytes of the content. Leaves the step with 0 as long as nothing has come, and
// goes to `failed` with an error: that of the connection, of the head or of the callback `received`, or k_e_connection_reset for a connection
// that ends early, unless the size is not known: then what has come is all.
#define TAKE_RECEIVED(request, result) \
	dword size, head_ended; \
	HRESULT result = task_continue(&request->connection); \
	if (result == 0) \
		return 0; \
	if (FAILED(result)) \
		goto failed; \
	result = socket_transfer_get_result(&request->connection, &size, 0, 0); \
	if (FAILED(result)) \
		goto failed; \
	if (size != 0) \
	{ \
		result = web_request_read_head(request, size, (long *)&head_ended); \
		if (FAILED(result)) \
			goto failed; \
		if (head_ended != 0) \
		{ \
			result = (this->*request->stream.received)(request); \
			if (FAILED(result)) \
				goto failed; \
			request->done += request->used; \
		} \
		else if (!(request->head & k_head_open)) \
		{ \
			request->done += size; \
			request->used += size; \
		} \
	} \
	else if (request->flags & k_request_size_unknown) \
		request->total = request->done; \
	else \
		result = k_e_connection_reset; \
	if (FAILED(result)) \
		goto failed;

// Whether all of the content is there, or as much as the buffer holds. Of `done` only the lower half is compared with the size of the buffer;
// that is enough, because without k_request_by_parts not more than the buffer holds is received.
#define IS_COMPLETE_OR_FULL(request) \
	(!(request->head & k_head_open) && (request->done >= request->total || (dword)request->done >= request->buffer_size))

// Step 5: receives until the answer is complete or the buffer is full. A full buffer is no error: if the size is known the caller sees that
// `done` is less than `total`. A connection that ends early is one (k_e_connection_reset), unless the size is not known.
// @retail 0x3ba024
HRESULT c_client::web_request_received(s_request *request)
{
	TAKE_RECEIVED(request, result)
	if (IS_COMPLETE_OR_FULL(request))
	{
		shutdown(request->connection.socket, SD_BOTH);
		BEGIN_AFTER(request, result)
	}
	else
	{
		RECEIVE_MORE(request, result)
	}
	return 0;
failed:
	request->result = result;
	request->state = k_request_state_end;
	return result;
}

// Step 6: receives as step 5 does, for an answer that comes in parts. When the buffer is full, or all is there, it returns
// k_request_part_ready: the caller has to take the part with web_request_get_results. As in the original it is `done`, which counts from the
// first part on, that is compared with the size of the buffer: after the first part each piece that arrives is handed over at once, however
// small it is; but nothing here sets k_request_by_parts, so that this step never runs.
// @retail 0x3ba1c7
HRESULT c_client::web_request_part_received(s_request *request)
{
	TAKE_RECEIVED(request, result)
	if (IS_COMPLETE_OR_FULL(request))
	{
		if (request->done >= request->total)
			shutdown(request->connection.socket, SD_BOTH);
		request->flags |= k_request_part_full;
		request->state = k_request_state_part_full;
		return k_request_part_ready;
	}
	RECEIVE_MORE(request, result)
	return 0;
failed:
	request->result = result;
	request->state = k_request_state_end;
	return result;
}

// Step 7: when the caller has taken the part, receives the next one or ends.
// @retail 0x3ba360
HRESULT c_client::web_request_part_taken(s_request *request)
{
	HRESULT result = 0;
	if (!(request->flags & k_request_part_full))
	{
		request->used = 0;
		if (request->done < request->total)
		{
			result = receive_first(this, request);
			if (FAILED(result))
			{
				request->result = result;
				request->state = k_request_state_end;
			}
			else
			{
				request->flags |= k_request_event_comes;
				request->state = k_request_state_receive_part;
			}
		}
		else
			request->state = k_request_state_end;
	}
	return result;
}

// Starts a request whose buffer holds only the head at first; see web_request_start.
// @retail 0x3ba3f3
HRESULT c_client::web_request_start_without_block(const char *path, const char *headers, dword headers_size, s_request *request)
{
	return web_request_start(path, headers, headers_size, 0, 0, request);
}

// Fills in a request whose body is in memory and starts it. The caller has cleared it. The address is that of the service, or the one in
// `options`. `reply` also holds the head and the blocks of the body while they are sent, so it must have room for the head. `timeout` is
// in ms, for each state; a longer delay by the limits is cut to it. `before` is a task that has to end first, or 0. `body` is not copied here:
// it has to stay until it is sent. Returns 0, an error of service_get_info, k_online_too_often, or an error of web_request_start.
// @retail 0x3ba40f
HRESULT c_client::web_request_init(dword service, long method, const char *path, byte *reply, dword reply_size, const char *headers,
	dword headers_size, const byte *body, dword body_size, dword timeout, void *event, s_request *request, s_request_options *options,
	s_task *before)
{
	HRESULT result;
	// the callbacks for a body in memory
	task_init(&request->wait);
	request->wait.event = event;
	request->wait.run = &c_client::web_request_block_ready;
	request->wait.state = k_part_comes;
	s_upload_calls *calls = &request->stream;
	calls->more = &c_client::web_request_has_more;
	calls->received = &c_client::web_request_no_callback;
	calls->notify = &c_client::web_request_copy_block;
	calls->close = 0;
	calls->before = before;
	calls->block = &request->wait;
	calls->after = 0;
	// the request itself: address, buffer, limits, body
	task_init(request);
	request->event = event;
	request->result = 0;
	request->server_result = 0;
	if (options != 0 && options->address.service != 0)
		request->address = options->address;
	else
	{
		result = service_get_info(service, (s_service_info *)&request->address);
		if (FAILED(result))
			goto done;
	}
	if (options != 0)
		request->flags = options->flags;
	request->buffer = reply;
	request->buffer_size = reply_size;
	request->timeout = timeout;
	request->sent = 0;
	request->used = 0;
	request->method = method;
	result = web_request_begin_call(service, method, request, headers_size + body_size, &request->delay, &request->number);
	if (FAILED(result))
		goto done;
	request->flags |= k_request_counted;
	if (request->delay > timeout)
		request->delay = timeout;
	request->transfer.data = (void *)body;
	request->transfer.size = body_size;
	request->size = body_size;
	result = web_request_start_without_block(path, headers, headers_size, request);
done:
	return result;
}

// Makes and starts a request with a body in memory, which has to stay until it is sent. The answer goes into the caller's buffer, or after the
// request if `reply` is 0. If the start fails, *out is not set, and a request from the heap of the library is not freed; for
// k_e_insufficient_buffer *reply_size says how much is needed. The other results are those of web_request_init, E_OUTOFMEMORY and
// k_online_not_started.
// @retail 0x3ba54a
HRESULT c_client::web_request_send(dword service, long method, const char *path, byte *reply, dword *reply_size, const char *headers,
	dword headers_size, const byte *body, dword body_size, dword timeout, void *event, long on_heap, s_request **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result;
	dword size = *reply_size;
	s_request *request = (s_request *)(on_heap != 0 ? heap_allocate(sizeof(s_request) + (reply != 0 ? 0 : size), k_request_tag)
		: memory_allocate(sizeof(s_request) + (reply != 0 ? 0 : size), k_request_tag));
	if (request == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(request, 0, sizeof(*request));
	request->pooled = on_heap;
	result = web_request_init(service, method, path, reply != 0 ? reply : (byte *)(request + 1), size, headers, headers_size, body, body_size,
		timeout, event, request, 0, 0);
	if (FAILED(result))
	{
		if (result == k_e_insufficient_buffer)
			*reply_size = request->data.size;
		if (on_heap != 0)
			heap_free(0);       // as in the original 0 instead of the request, whose memory is lost
		else
			memory_free_untagged(request);
	}
	else
		*out = request;
done:
	return result;
}

// Starts to read the next sectors of the file into the buffer, as many as fit after what is there (callback before each block).
// @retail 0x3ba635
HRESULT c_client::web_request_read_block(long what, s_request *request, s_task *)
{
	HRESULT result = 0;
	if (what == k_notify_block)
	{
		dword offset = WHOLE_DWORDS(request->data.size);
		file_transfer_init(request->transfer.file, request->buffer + offset, (request->buffer_size - offset) & ~k_sector_mask,
			*(s_large *)&request->done, request->event, &request->transfer);
		result = file_transfer_start(&request->transfer, k_file_read);
		if (SUCCEEDED(result))
			request->wait.state = k_part_comes;
	}
	return result;
}
