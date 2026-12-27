// Online library: the usual web request: a POST, the answer goes into a buffer. Two ways in:
//   web_request_send   makes the request, starts it and hands it to the caller
//   web_request_init   the same for a request that is part of another task
// From then on web_request_run does one step for each state REQUEST_STATE_.. (the table g_online_request_steps); the functions of the
// steps say their number. When it returns something other than 0 the caller reads the answer with web_request_get_results; clean-up is
// web_request_free. What both kinds of requests share stands in web_request_frame.cpp and web_request_head.cpp.
//
// The body comes block by block, from memory or from a file. s_upload_calls says from where: `notify` asks for the next block, and the
// task `block` runs until it is there. A step that fails puts the error into request->result, and the state goes to REQUEST_STATE_END.
// @flags /O1 /Oi
#include "xonline_lib.h"

// s_request.state of the usual request
#define REQUEST_STATE_WAIT_BEFORE 0
#define REQUEST_STATE_WAIT_DELAY 1
#define REQUEST_STATE_CONNECT 2
#define REQUEST_STATE_BLOCK 3                // waits for the next block of the body
#define REQUEST_STATE_SEND 4
#define REQUEST_STATE_RECEIVE 5
#define REQUEST_STATE_RECEIVE_PART 6         // the same with REQUEST_BY_PARTS
#define REQUEST_STATE_PART_FULL 7            // until the caller has read the part
#define REQUEST_STATE_WAIT_AFTER 8
#define REQUEST_STATE_END 9
#define REQUEST_STATE_DONE 10

// s_request.wait.state
#define PART_COMES 0                         // the next part of the body is on its way
#define PART_READY 1

#define REQUEST_TAG 0x2022                   // tag of the memory block
#define WHOLE_DWORDS(size) (((size) + 3) & ~3)   // rounded up: a file is read to such an address

extern const request_step g_online_request_steps[REQUEST_STATE_DONE];

// Step 1, for both kinds of requests (the numbers of the states are the same so far): waits the time that the limits demand, then
// connects. If that cannot begin the error is only returned, and the state goes on as in the original.
// @retail 0x3b9105
HRESULT c_client::web_request_wait_delay(s_web_request *request)
{
	if (function_3314b0() - request->started >= request->delay)
	{
		request->delay = 0;
		HRESULT result = web_request_connect(request);
		request->state = DOWNLOAD_CONNECT;
		return result;
	}
	return 0;
}

// The request is over: takes it out of the table of limits, if it is among the last 8 calls of its method.
// @retail 0x3b9187
void c_client::web_request_forget_call(s_web_request *request)
{
	web_request_end_call(request->address.service, request->method, request->number, request, request->state > DOWNLOAD_WAIT_DELAY);
}

// Step 0: runs the task that has to end before the request, then connects, at once or after the delay. If the task says
// REQUEST_NOT_NEEDED, there is no request, and the task for the end comes next.
// @retail 0x3b987b
HRESULT c_client::web_request_wait_before(s_request *request)
{
	HRESULT result = task_continue(request->stream.before);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if (result == REQUEST_NOT_NEEDED)
	{
		result = 0;
		if (request->stream.after != 0)
		{
			if (request->stream.notify != 0)
			{
				result = (this->*request->stream.notify)(NOTIFY_AFTER, request, request->stream.after);
				if (FAILED(result))
					goto failed;
				result = 0;
			}
			request->state = REQUEST_STATE_WAIT_AFTER;
			goto done;
		}
		request->state = REQUEST_STATE_END;
		goto done;
	}
	if (request->delay != 0)
	{
		network_set_timer(&request->timer, request->event, request->delay);
		request->state = REQUEST_STATE_WAIT_DELAY;
		return 0;
	}
	result = web_request_connect(request);
	if (FAILED(result))
		goto failed;
	request->state = REQUEST_STATE_CONNECT;
	return 0;
failed:
	request->result = result;
	request->state = REQUEST_STATE_END;
done:
	return result;
}

// Step 2: when the connection is made, asks for the first block of the body; it goes out together with the head.
// @retail 0x3b990e
HRESULT c_client::web_request_connected(s_request *request)
{
	HRESULT result = task_continue(&request->connection);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	request->flags |= REQUEST_HEAD_UNSENT;
	request->done = 0;
	request->sent = 0;
	request->used = 0;
	request->head = request->data.size;
	s_upload_calls *calls = &request->stream;
	if (calls->notify != 0)
	{
		result = (this->*calls->notify)(NOTIFY_BLOCK, request, calls->block);
		if (FAILED(result))
			goto failed;
	}
	request->state = REQUEST_STATE_BLOCK;
	return 0;
failed:
	request->result = result;
	request->state = REQUEST_STATE_END;
	return result;
}

// Step 8: runs the task that has to end after the request. Its error becomes the one of the request.
// @retail 0x3b998c
HRESULT c_client::web_request_wait_after(s_request *request)
{
	HRESULT result = task_continue(request->stream.after);
	if (result != 0)
	{
		request->state = REQUEST_STATE_END;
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
	request->state = REQUEST_STATE_DONE;
	return request->result;
}

// Run of a request: does the step for its state. Returns 0 until all is done, then the result of the request; in between also
// REQUEST_PART_READY, when the caller has to take a part of the answer.
// @retail 0x3b99cd
HRESULT c_client::web_request_run(s_request *request)
{
	return web_request_run_steps(request, g_online_request_steps, REQUEST_STATE_DONE);
}

// Starts a request that is filled in already: writes the head and a first part of the body into the buffer, and begins with the first
// step that is needed. `body` may be 0; it comes in front of the request->size bytes that the callbacks bring. An address without a
// service means that the task before writes the request (E_INVALIDARG if there is none). After an error the request is shut down but
// not freed; for E_BUFFER_TOO_SMALL request->data.size says how much is needed.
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
	function_2d61cb(request->event);
	request->flags &= ~REQUEST_IS_DOWNLOAD;
	s_upload_calls *calls = &request->stream;
	if (calls->before != 0)
	{
		if (calls->notify != 0)
		{
			result = (this->*calls->notify)(NOTIFY_BEFORE, request, calls->before);
			if (FAILED(result))
				goto failed;
		}
		request->state = REQUEST_STATE_WAIT_BEFORE;
	}
	else if (request->delay != 0)
	{
		network_set_timer(&request->timer, request->event, request->delay);
		request->state = REQUEST_STATE_WAIT_DELAY;
	}
	else
	{
		result = web_request_connect(request);
		if (FAILED(result))
			goto failed;
		request->state = REQUEST_STATE_CONNECT;
	}
	length = request->size;
	request->data.size = request->buffer_size;
	request->data.data = request->buffer;
	if (body != 0)
		length += size;
	if (request->address.service != 0)
		result = web_request_print_post(request->address.service, path, request->address.address, (char *)request->buffer, &request->data.size, headers, headers_size, length, request->flags);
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
			result = E_BUFFER_TOO_SMALL;
			goto failed;
		}
		memmove(request->buffer + offset, body, size);
	}
	request->started = function_3314b0();
	return result;
failed:
	web_request_shut_down(request);
	return result;
}

// Callback: 1 until the whole body is sent.
// @retail 0x3b9b4f
HRESULT c_client::web_request_has_more(s_request *request)
{
	if (request->sent >= request->size)
		return 0;
	return 1;
}

// Callback that does nothing.
// @retail 0x3b9b7b
HRESULT c_client::web_request_no_callback(s_request *request)
{
	return 0;
}

// Callback before each block: copies the next part of the body from memory behind what is in the buffer.
// @retail 0x3b9b80
HRESULT c_client::web_request_copy_block(long what, s_request *request, s_task *)
{
	if (what == NOTIFY_BLOCK)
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
		request->wait.state = PART_COMES;
	}
	return 0;
}

// Run of the task for a block that comes from memory: it is there at once.
// @retail 0x3b9be5
HRESULT c_client::web_request_block_ready(s_task *)
{
	return ONLINE_DONE;
}

// Waits for the part of the file that is being read. It was read to a whole number of dwords; moves it down to the end of what is in the
// buffer. An error goes into request->result.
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
	request->wait.state = PART_READY;
	return 0;
}

// Run of the task for a block that comes from a file: 0 until it is read, then ONLINE_DONE or the error.
// @retail 0x3b9c7e
HRESULT c_client::web_request_file_run(s_task *wait)
{
	HRESULT result = 0;
	s_request *request = (s_request *)((byte *)wait - (dword)&((s_request *)0)->wait);   // the request that has this task
	if (request->wait.state == PART_COMES)
		result = web_request_file_read(request);
	else
	{
		request->wait.state = PART_READY;
		request->result = E_FAIL;
	}
	if (request->wait.state == PART_READY)
	{
		result = request->result;
		if (SUCCEEDED(result))
			result = ONLINE_DONE;
	}
	return result;
}

// How much of the body is sent, in bytes and percent; each of the three may be left out. ONLINE_NOT_STARTED without the client, else 0.
// @retail 0x3b9cc5
HRESULT c_client::web_request_get_progress(s_request *request, dword *percent, qword *sent, qword *size)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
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

// The answer of a request with its status, sizes in bytes and date; each may be left out. `size` is what is in the buffer now, `done`
// what has come so far, `total` the size of the whole content. If the answer comes in parts the buffer is free for the next one after
// this. Returns the result of the request, or ONLINE_NOT_STARTED without the client.
// @retail 0x3b9d63
HRESULT c_client::web_request_get_results(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, qword *date)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	task_no_op((long)request);      // does nothing, as in the original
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
	request->flags &= ~REQUEST_PART_FULL;
	return request->result;
}

// Step 3: runs the task for the block; when it is there, sends it.
// @retail 0x3b9dff
HRESULT c_client::web_request_send_block(s_request *request)
{
	HRESULT result = task_continue(request->stream.block);
	if (result == 0)
		return 0;
	if (SUCCEEDED(result))
	{
		socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
		result = socket_transfer_start(&request->connection, 1);
	}
	if (FAILED(result))
	{
		request->result = result;
		request->state = REQUEST_STATE_END;
		return result;
	}
	request->flags |= REQUEST_EVENT_COMES;
	request->state = REQUEST_STATE_SEND;
	return 0;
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
	sent = size;
	if (request->flags & REQUEST_HEAD_UNSENT)
	{
		sent -= request->head;
		request->head = 0;
		request->flags &= ~REQUEST_HEAD_UNSENT;
	}
	request->sent += sent;
	result = (this->*request->stream.more)(request);
	if (FAILED(result))
		goto failed;
	if (result == 0)
	{
		if ((request->flags & REQUEST_SHUT_DOWN_SENDING) || !request->address.address_first)
			shutdown(request->connection.socket, SHUT_DOWN_SENDING);
		request->data.data = request->buffer;
		request->data.size = request->buffer_size;
		socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
		result = socket_transfer_start(&request->connection, 0);
		if (FAILED(result))
			goto failed;
		request->flags |= REQUEST_EVENT_COMES;
		request->done = 0;
		if (request->flags & REQUEST_SIZE_UNKNOWN)
			request->total = request->buffer_size;
		else
			request->total = 0;
		request->used = 0;
		request->head = HEAD_READING;
		request->state = request->flags & REQUEST_BY_PARTS ? REQUEST_STATE_RECEIVE_PART : REQUEST_STATE_RECEIVE;
	}
	else if (size < request->data.size)
	{
		request->data.data += size;
		request->data.size -= size;
		socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
		result = socket_transfer_start(&request->connection, 1);
		if (FAILED(result))
			goto failed;
		request->flags |= REQUEST_EVENT_COMES;
	}
	else
	{
		request->data.data = request->buffer;
		request->data.size = 0;
		s_upload_calls *calls = &request->stream;
		if (calls->notify != 0)
		{
			result = (this->*calls->notify)(NOTIFY_BLOCK, request, calls->block);
			if (FAILED(result))
				goto failed;
		}
		request->state = REQUEST_STATE_BLOCK;
	}
	return 0;
failed:
	request->result = result;
	request->state = REQUEST_STATE_END;
	return result;
}

// Step 5: receives until the answer is complete or the buffer is full. A full buffer is no error: the caller sees that `done` is less
// than `total`. A connection that ends early is one (E_CONNECTION_RESET), unless the size is not known.
// @retail 0x3ba024
HRESULT c_client::web_request_received(s_request *request)
{
	dword size;
	dword body;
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
			result = (this->*request->stream.received)(request);
			if (FAILED(result))
				goto failed;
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
	if (!(request->head & HEAD_OPEN) && (request->done >= request->total || (dword)request->done >= request->buffer_size))
	{
		shutdown(request->connection.socket, SHUT_DOWN_BOTH);
		if (request->stream.after != 0)
		{
			if (request->stream.notify != 0)
			{
				result = (this->*request->stream.notify)(NOTIFY_AFTER, request, request->stream.after);
				if (FAILED(result))
					goto failed;
			}
			request->state = REQUEST_STATE_WAIT_AFTER;
		}
		else
			request->state = REQUEST_STATE_END;
	}
	else
	{
		request->data.data = request->buffer + request->used;
		request->data.size = request->buffer_size - request->used;
		socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
		result = socket_transfer_start(&request->connection, 0);
		if (FAILED(result))
			goto failed;
		request->flags |= REQUEST_EVENT_COMES;
	}
	return 0;
failed:
	request->result = result;
	request->state = REQUEST_STATE_END;
	return result;
}

// Step 6: the same for an answer that comes in parts. When the buffer is full, or all is there, it returns REQUEST_PART_READY: the caller
// has to take the part with web_request_get_results.
// @retail 0x3ba1c7
HRESULT c_client::web_request_part_received(s_request *request)
{
	dword size;
	dword body;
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
			result = (this->*request->stream.received)(request);
			if (FAILED(result))
				goto failed;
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
	if (!(request->head & HEAD_OPEN) && (request->done >= request->total || (dword)request->done >= request->buffer_size))
	{
		if (request->done >= request->total)
			shutdown(request->connection.socket, SHUT_DOWN_BOTH);
		request->flags |= REQUEST_PART_FULL;
		request->state = REQUEST_STATE_PART_FULL;
		return REQUEST_PART_READY;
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
	request->state = REQUEST_STATE_END;
	return result;
}

// Step 7: when the caller has taken the part, receives the next one or ends.
// @retail 0x3ba360
HRESULT c_client::web_request_part_taken(s_request *request)
{
	HRESULT result = 0;
	if (!(request->flags & REQUEST_PART_FULL))
	{
		request->used = 0;
		if (request->done < request->total)
		{
			request->data.data = request->buffer;
			request->data.size = request->buffer_size;
			socket_transfer_init(request->connection.socket, &request->data, 1, 0, request->event, &request->connection);
			result = socket_transfer_start(&request->connection, 0);
			if (FAILED(result))
			{
				request->result = result;
				request->state = REQUEST_STATE_END;
			}
			else
			{
				request->flags |= REQUEST_EVENT_COMES;
				request->state = REQUEST_STATE_RECEIVE_PART;
			}
		}
		else
			request->state = REQUEST_STATE_END;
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
// in ms, for each state; a longer delay by the limits is cut to it. `before` is a task that has to end first, or 0. Returns 0, an error
// of service_get_info, ONLINE_TOO_OFTEN, or an error of web_request_start.
// @retail 0x3ba40f
HRESULT c_client::web_request_init(dword service, long method, const char *path, byte *reply, dword reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, s_request *request, s_request_options *options, s_task *before)
{
	HRESULT result;
	task_init(&request->wait);
	request->wait.event = event;
	request->wait.run = &c_client::web_request_block_ready;
	request->wait.state = PART_COMES;
	s_upload_calls *calls = &request->stream;
	calls->more = &c_client::web_request_has_more;
	calls->received = &c_client::web_request_no_callback;
	calls->notify = &c_client::web_request_copy_block;
	calls->close = 0;
	calls->before = before;
	calls->block = &request->wait;
	calls->after = 0;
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
	request->flags |= REQUEST_COUNTED;
	if (request->delay > timeout)
		request->delay = timeout;
	request->transfer.data = (void *)body;
	request->transfer.size = body_size;
	request->size = body_size;
	result = web_request_start_without_block(path, headers, headers_size, request);
done:
	return result;
}

// Makes and starts a request with a body in memory. The answer goes into the caller's buffer, or behind the request if `reply` is 0. If
// the start fails, *out is not set, and a request from the heap of the library is not freed; for E_BUFFER_TOO_SMALL *reply_size says how
// much is needed. The other results are those of web_request_init, E_OUTOFMEMORY and ONLINE_NOT_STARTED.
// @retail 0x3ba54a
HRESULT c_client::web_request_send(dword service, long method, const char *path, byte *reply, dword *reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, long on_heap, s_request **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result;
	dword size = *reply_size;
	s_request *request = (s_request *)(on_heap != 0 ? heap_allocate(sizeof(s_request) + (reply != 0 ? 0 : size), REQUEST_TAG) : memory_allocate(sizeof(s_request) + (reply != 0 ? 0 : size), REQUEST_TAG));
	if (request == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(request, 0, sizeof(*request));
	request->pooled = on_heap;
	result = web_request_init(service, method, path, reply != 0 ? reply : (byte *)(request + 1), size, headers, headers_size, body, body_size, timeout, event, request, 0, 0);
	if (FAILED(result))
	{
		if (result == E_BUFFER_TOO_SMALL)
			*reply_size = request->data.size;
		if (on_heap != 0)
			heap_free(0);       // as in the original: the request is lost
		else
			memory_free_untagged(request);
	}
	else
		*out = request;
done:
	return result;
}

// Callback before each block: starts to read the next sectors of the file into the buffer, as many as fit behind what is there.
// @retail 0x3ba635
HRESULT c_client::web_request_read_block(long what, s_request *request, s_task *)
{
	HRESULT result = 0;
	if (what == NOTIFY_BLOCK)
	{
		dword offset = WHOLE_DWORDS(request->data.size);
		file_transfer_init(request->transfer.file, request->buffer + offset, (request->buffer_size - offset) & ~SECTOR_MASK, *(s_large *)&request->done, request->event, &request->transfer);
		result = file_transfer_start(&request->transfer, 1);
		if (SUCCEEDED(result))
			request->wait.state = PART_COMES;
	}
	return result;
}
