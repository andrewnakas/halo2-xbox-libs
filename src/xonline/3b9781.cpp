// Online library: web requests to the services. One step of the download (3b8c8c.cpp), then the steps of the usual request, a POST (connect,
// send, receive, hand over a filled buffer), its start, queries of its progress and its results, and sending a file as the body.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
}

#define E_FAIL 0x80004005
#define E_OUTOFMEMORY 0x8007000e
#define E_INVALIDARG 0x80070057
#define E_BUFFER_TOO_SMALL 0x8007007a
#define E_CONNECTION_RESET 0x80072746        // the socket error WSAECONNRESET: the connection ended too early
#define ONLINE_DONE 0x1500f0                 // the task is finished
#define ONLINE_E_NO_CLIENT 0x80150005        // the library is not started

// results of the callbacks and of the tasks that a request waits for
#define REQUEST_PART_READY 0x15fffd          // the buffer is full: the caller has to take it
#define REQUEST_NOT_NEEDED 0x15ffff          // everything is there already: no request

// s_request.flags
#define REQUEST_HEAD_UNSENT 2                // the first block, with the head, is not sent yet
#define REQUEST_COUNTED 0x10000              // has a place in the table of limits
#define REQUEST_SHUT_DOWN_SENDING 0x100000   // tell the server that nothing more is sent, whatever its address is
#define REQUEST_PART_FULL 0x200000           // cleared when the caller reads the results: the buffer is free again
#define REQUEST_BY_PARTS 0x400000            // the answer is larger than the buffer and comes in parts
#define REQUEST_SIZE_UNKNOWN 0x800000        // the answer ends with the connection
#define REQUEST_EVENT_COMES 0x20000000       // a transfer is under way that will set the event
#define REQUEST_IS_DOWNLOAD 0x80000000       // the kind of request with web_download_run

// s_request.head while the answer is read
#define HEAD_READING 1
#define HEAD_OPEN 3                          // the head, or the part of the content that goes elsewhere, is not through

// s_stream.notify: what happens next
#define NOTIFY_BEFORE 0                      // the task before the request is about to run
#define NOTIFY_BLOCK 1                       // the task for a block
#define NOTIFY_AFTER 2                       // the task after the request

#define SHUT_DOWN_SENDING 1                  // SD_SEND of the sockets
#define SHUT_DOWN_BOTH 2                     // SD_BOTH

// s_download.state of a download
#define DOWNLOAD_WAIT_BEFORE 0
#define DOWNLOAD_WAIT_DELAY 1
#define DOWNLOAD_CONNECT 2
#define DOWNLOAD_SEND 3
#define DOWNLOAD_RECEIVE 4
#define DOWNLOAD_BLOCK 5                     // the task for a block has the full buffer
#define DOWNLOAD_WAIT_AFTER 6
#define DOWNLOAD_END 7
#define DOWNLOAD_DONE 8

// s_request.state of the usual request
#define REQUEST_STATE_WAIT_BEFORE 0
#define REQUEST_STATE_WAIT_DELAY 1
#define REQUEST_STATE_CONNECT 2
#define REQUEST_STATE_BLOCK 3                // waits for the next block of the body
#define REQUEST_STATE_SEND 4
#define REQUEST_STATE_RECEIVE 5
#define REQUEST_STATE_RECEIVE_PART 6
#define REQUEST_STATE_PART_FULL 7
#define REQUEST_STATE_WAIT_AFTER 8
#define REQUEST_STATE_END 9
#define REQUEST_STATE_DONE 10

// s_request.wait.state
#define PART_COMES 0                         // the next part of the body is on its way
#define PART_READY 1

#define REQUEST_TAG 0x2022                   // tag of the memory block
#define SECTOR_MASK 0x1ff

#pragma pack(push, 4)
struct __single_inheritance c_client;
struct s_request;
struct s_task;

typedef HRESULT (c_client::*request_step)(s_request *);
typedef HRESULT (c_client::*request_notify)(long what, s_request *, s_task *);
typedef HRESULT (c_client::*task_step)(s_task *);

struct s_task                     // the head of every task; this one is the wait for a part of the body
{
	task_step run;
	task_step cleanup;
	void *event;                  // 0x8
	long state;                   // 0xc: PART_..
};

struct s_buffer { dword length; byte *data; };

struct s_address                  // of a service
{
	dword id;
	byte address_first;           // 0x4: if it is 0 the sending side is shut down after the request
	byte address_rest[3];
	dword port;                   // 0x8
};

struct s_options { dword flags; s_address address; };

struct s_stream                   // where the body comes from, and who is told
{
	request_step more;            // 0x0: 1 while there is something to send
	request_step received;        // 0x4: the head of the answer is read
	request_notify notify;        // 0x8
	request_step close;           // 0xc: the request is closed
	s_task *before;               // 0x10: tasks to wait for before the start, before each block, at the end
	s_task *block;                // 0x14
	s_task *after;                // 0x18
};

struct s_receive { byte unknown_00[0x10]; long socket; byte unknown_14[0x38 - 0x14]; };
struct s_transfer                 // reading a file; or the whole body in memory
{
	byte unknown_00[0x10];
	const byte *body;             // 0x10
	dword body_size;              // 0x14
	byte unknown_18[4];
	void *file;                   // 0x1c
	byte unknown_20[0x34 - 0x20];
};
struct s_timer { dword unknown_00[5]; };

struct s_request                  // 0x150 bytes, then the buffer when the caller has none
{
	request_step run;             // 0x0
	request_step cleanup;         // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT final;                // 0x10: error in the head of the answer; becomes the result at the end
	dword state;                  // 0x14: REQUEST_STATE_..
	dword flags;                  // 0x18: REQUEST_..
	dword timeout;                // 0x1c: ms for each state
	dword started;                // 0x20: when the state began
	long method;                  // 0x24: its number in the table of limits
	dword delay;                  // 0x28: ms to wait first, by the limits
	dword number;                 // 0x2c: of this call in the table of limits
	s_address address;            // 0x30
	s_transfer transfer;          // 0x3c
	s_receive receive;            // 0x70
	s_buffer data;                // 0xa8
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	dword status;                 // 0xb8: HTTP status
	byte unknown_bc[8];
	qword date;                   // 0xc4: the time in the head of the answer
	byte unknown_cc[4];
	qword total;                  // 0xd0: bytes to receive
	qword done;                   // 0xd8: received; while a file is sent: read from it
	qword sent;                   // 0xe0
	qword size;                   // 0xe8: bytes to send
	dword used;                   // 0xf0: of the buffer; while sending: taken from the body
	dword head;                   // 0xf4: bytes in front of the body; for the answer HEAD_..
	byte unknown_f8[0x104 - 0xf8];
	s_stream stream;              // 0x104
	byte unknown_120[8];
	long pooled;                  // 0x128
	s_timer timer;                // 0x12c
	s_task wait;                  // 0x140
};

struct s_download                 // the same record with the callbacks of a download
{
	request_step run;             // 0x0
	request_step cleanup;         // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT final;                // 0x10
	dword state;                  // 0x14: DOWNLOAD_..
	dword flags;                  // 0x18
	byte unknown_1c[0x70 - 0x1c];
	s_receive receive;            // 0x70
	s_buffer data;                // 0xa8
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	byte unknown_b8[0xf0 - 0xb8];
	dword used;                   // 0xf0
	byte unknown_f4[0x110 - 0xf4];
	HRESULT (c_client::*more)(s_download *);   // 0x110
	HRESULT (c_client::*notify)(long what, s_download *, s_task *);   // 0x114
	byte unknown_118[8];
	s_task *block;                // 0x120
	s_task *after;                // 0x124
};

struct c_client
{
	long references;

	HRESULT web_download_block_done(s_download *request);
	HRESULT web_download_get(const char *path, long headers, long headers_size, long time, long offset_low, long offset_high, s_download *request);
	HRESULT web_request_wait_before(s_request *request);
	HRESULT web_request_connected(s_request *request);
	HRESULT web_request_wait_after(s_request *request);
	HRESULT web_request_close(s_request *request);
	HRESULT web_request_run(s_request *request);
	HRESULT web_request_start(const char *path, const char *headers, dword headers_size, const void *body, dword size, s_request *request);
	HRESULT web_request_has_more(s_request *request);
	HRESULT web_request_no_callback(s_request *request);
	HRESULT web_request_copy_block(long what, s_request *request, s_task *);
	HRESULT web_request_block_ready(s_task *);
	HRESULT web_request_file_read(s_request *request);
	HRESULT web_request_file_run(s_task *wait);
	HRESULT web_request_get_progress(s_request *request, dword *percent, qword *sent, qword *size);
	HRESULT web_request_get_results(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, qword *date);
	HRESULT web_request_send_block(s_request *request);
	HRESULT web_request_block_sent(s_request *request);
	HRESULT web_request_received(s_request *request);
	HRESULT web_request_part_received(s_request *request);
	HRESULT web_request_part_taken(s_request *request);
	HRESULT web_request_start_without_block(const char *path, const char *headers, dword headers_size, s_request *request);
	HRESULT web_request_init(dword service, long method, const char *path, byte *reply, dword reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, s_request *request, s_options *options, s_task *before);
	HRESULT web_request_send(dword service, long method, const char *path, byte *reply, dword *reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, long on_heap, s_request **out);
	HRESULT web_request_read_block(long what, s_request *request, s_task *);

	HRESULT service_get_info(dword service, s_address *address);
	void task_init(void *task);
	void task_no_op(void *task);
	HRESULT task_continue(void *task);
	HRESULT web_download_start(const char *, long, long, long, long, long, long, long, s_download *);
	HRESULT web_request_print_post(dword service, const char *path, dword address, byte *buffer, dword *size, const char *headers, dword headers_size, qword length, dword flags);
	HRESULT web_request_begin_call(dword service, long method, s_request *request, qword size, dword *delay, dword *number);
	HRESULT web_request_read_head(s_request *request, dword size, dword *body);
	HRESULT web_request_make_event(s_request *request, void **event);
	HRESULT web_request_run_steps(s_request *request, const request_step *steps, dword count);
	HRESULT web_request_connect(s_request *request);
	void web_request_shut_down(s_request *request);
	HRESULT web_request_free(s_request *request);
	void *memory_allocate(dword size, dword tag);
	void memory_free_untagged(void *);
	void *heap_allocate(dword size, dword tag);
	void heap_free(void *);
	HRESULT file_transfer_start(s_transfer *transfer, long read);
	void file_transfer_init(void *file, void *data, dword size, qword position, void *event, s_transfer *transfer);
	HRESULT file_transfer_get_result(s_transfer *transfer, dword *size, byte **data);
	HRESULT socket_transfer_get_result(s_receive *receive, dword *size, long, long);
	HRESULT socket_transfer_start(s_receive *receive, long send);
	void socket_transfer_init(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_receive *receive);
	void function_3cf990(s_timer *timer, void *event, dword milliseconds);
};
#pragma pack(pop)

void __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();
long __stdcall function_3cd19e(long socket, long how);
extern const request_step g_online_request_steps[REQUEST_STATE_DONE];

// Step 5: when the task for the block is finished, receives more or ends.
// @retail 0x3b9781
HRESULT c_client::web_download_block_done(s_download *request)
{
	HRESULT result = task_continue(request->block);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = (this->*request->more)(request);
	if (FAILED(result))
		goto failed;
	if (result == 0)
	{
		function_3cd19e(request->receive.socket, SHUT_DOWN_BOTH);
		if (request->after != 0)
		{
			if (request->notify != 0)
			{
				result = (this->*request->notify)(NOTIFY_AFTER, request, request->after);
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
	request->data.length = request->buffer_size - request->used;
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
HRESULT c_client::web_download_get(const char *path, long headers, long headers_size, long time, long offset_low, long offset_high, s_download *request)
{
	return web_download_start(path, headers, headers_size, 0, 0, time, offset_low, offset_high, request);
}

// Step 0: runs the task that has to end before the request. It may say that no request is needed.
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
		function_3cf990(&request->timer, request->event, request->delay);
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

// Step 2: when the connection is made the first block of the body is asked for; it goes out together with the head.
// @retail 0x3b990e
HRESULT c_client::web_request_connected(s_request *request)
{
	HRESULT result = task_continue(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	request->flags |= REQUEST_HEAD_UNSENT;
	request->done = 0;
	request->sent = 0;
	request->used = 0;
	request->head = request->data.length;
	s_stream *stream = &request->stream;
	if (stream->notify != 0)
	{
		result = (this->*stream->notify)(NOTIFY_BLOCK, request, stream->block);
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

// Step 8: runs the task that has to end after the request.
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

// Step 9: closes the connection and whatever else the request has open.
// @retail 0x3b99b4
HRESULT c_client::web_request_close(s_request *request)
{
	web_request_shut_down(request);
	request->state = REQUEST_STATE_DONE;
	return request->result;
}

// Run of a request: does the step for its state.
// @retail 0x3b99cd
HRESULT c_client::web_request_run(s_request *request)
{
	return web_request_run_steps(request, g_online_request_steps, REQUEST_STATE_DONE);
}

// Starts a request that is filled in already: writes the head and a first part of the body into the buffer.
// @retail 0x3b99e0
HRESULT c_client::web_request_start(const char *path, const char *headers, dword headers_size, const void *body, dword size, s_request *request)
{
	HRESULT result;
	qword length;
	request->run = &c_client::web_request_run;
	request->cleanup = &c_client::web_request_free;
	memset(&request->timer, 0, sizeof(request->timer));
	result = web_request_make_event(request, 0);
	if (FAILED(result))
		goto failed;
	function_2d61cb(request->event);
	request->flags &= ~REQUEST_IS_DOWNLOAD;
	s_stream *stream = &request->stream;
	if (stream->before != 0)
	{
		if (stream->notify != 0)
		{
			result = (this->*stream->notify)(NOTIFY_BEFORE, request, stream->before);
			if (FAILED(result))
				goto failed;
		}
		request->state = REQUEST_STATE_WAIT_BEFORE;
	}
	else if (request->delay != 0)
	{
		function_3cf990(&request->timer, request->event, request->delay);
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
	request->data.length = request->buffer_size;
	request->data.data = request->buffer;
	if (body != 0)
		length += size;
	if (request->address.id != 0)
		result = web_request_print_post(request->address.id, path, *(dword *)&request->address.address_first, request->buffer, &request->data.length, headers, headers_size, length, request->flags);
	else if (request->stream.before == 0)
		result = E_INVALIDARG;
	if (FAILED(result))
		goto failed;
	if (body != 0 && size != 0)
	{
		dword offset = request->data.length;
		request->data.length = offset + size;
		if (request->data.length > request->buffer_size)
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

// Callback: true until the whole body is sent.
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
		dword size = request->buffer_size - request->data.length;
		byte *to = request->data.data + request->data.length;
		dword left = request->transfer.body_size - request->used;
		const byte *from = request->transfer.body + request->used;
		if (left < size)
			size = left;
		memcpy(to, from, size);
		request->used += size;
		request->data.length += size;
		request->wait.state = PART_COMES;
	}
	return 0;
}

// Run of the wait for a block that comes from memory: it is there at once.
// @retail 0x3b9be5
HRESULT c_client::web_request_block_ready(s_task *)
{
	return ONLINE_DONE;
}

// A part of the file is read: moves it to the end of what is in the buffer.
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
		dword length = request->data.length;
		dword offset = (length + 3) & ~3;
		if (offset != length)
		{
			byte *to = request->data.data + length;
			memmove(to, to - length + offset, size);
		}
		request->data.length += size;
		request->data.data = request->buffer;
	}
	request->wait.state = PART_READY;
	return 0;
}

// Run of the wait for a block that comes from a file.
// @retail 0x3b9c7e
HRESULT c_client::web_request_file_run(s_task *wait)
{
	HRESULT result = 0;
	s_request *request = (s_request *)((byte *)wait - 0x140);   // the request that has this wait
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

// How much of the body is sent, in bytes and percent.
// @retail 0x3b9cc5
HRESULT c_client::web_request_get_progress(s_request *request, dword *percent, qword *sent, qword *size)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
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

// The answer of a request with its status, sizes and date. If it comes in parts the buffer is free for the next one after this.
// @retail 0x3b9d63
HRESULT c_client::web_request_get_results(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, qword *date)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	task_no_op(request);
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
		*date = request->date;
	request->flags &= ~REQUEST_PART_FULL;
	return request->result;
}

// Step 3: when the block is there it is sent.
// @retail 0x3b9dff
HRESULT c_client::web_request_send_block(s_request *request)
{
	HRESULT result = task_continue(request->stream.block);
	if (result == 0)
		return 0;
	if (SUCCEEDED(result))
	{
		socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
		result = socket_transfer_start(&request->receive, 1);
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

// Step 4: sends the rest of the block, asks for the next one, or receives the answer.
// @retail 0x3b9e65
HRESULT c_client::web_request_block_sent(s_request *request)
{
	dword size;
	dword sent;
	HRESULT result = task_continue(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = socket_transfer_get_result(&request->receive, &size, 0, 0);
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
			function_3cd19e(request->receive.socket, SHUT_DOWN_SENDING);
		request->data.data = request->buffer;
		request->data.length = request->buffer_size;
		socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
		result = socket_transfer_start(&request->receive, 0);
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
	else if (size < request->data.length)
	{
		request->data.data += size;
		request->data.length -= size;
		socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
		result = socket_transfer_start(&request->receive, 1);
		if (FAILED(result))
			goto failed;
		request->flags |= REQUEST_EVENT_COMES;
	}
	else
	{
		request->data.data = request->buffer;
		request->data.length = 0;
		s_stream *stream = &request->stream;
		if (stream->notify != 0)
		{
			result = (this->*stream->notify)(NOTIFY_BLOCK, request, stream->block);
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

// Step 5: receives until the answer is complete or the buffer is full.
// @retail 0x3ba024
HRESULT c_client::web_request_received(s_request *request)
{
	dword size;
	dword body;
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
		result = web_request_read_head(request, size, &body);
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
		function_3cd19e(request->receive.socket, SHUT_DOWN_BOTH);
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
		request->data.length = request->buffer_size - request->used;
		socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
		result = socket_transfer_start(&request->receive, 0);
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

// Step 6: the same for an answer that comes in parts; when the buffer is full the caller is told to take it.
// @retail 0x3ba1c7
HRESULT c_client::web_request_part_received(s_request *request)
{
	dword size;
	dword body;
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
		result = web_request_read_head(request, size, &body);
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
			function_3cd19e(request->receive.socket, SHUT_DOWN_BOTH);
		request->flags |= REQUEST_PART_FULL;
		request->state = REQUEST_STATE_PART_FULL;
		return REQUEST_PART_READY;
	}
	request->data.data = request->buffer + request->used;
	request->data.length = request->buffer_size - request->used;
	socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
	result = socket_transfer_start(&request->receive, 0);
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
			request->data.length = request->buffer_size;
			socket_transfer_init(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
			result = socket_transfer_start(&request->receive, 0);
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

// Starts a request whose buffer holds only the head at first.
// @retail 0x3ba3f3
HRESULT c_client::web_request_start_without_block(const char *path, const char *headers, dword headers_size, s_request *request)
{
	return web_request_start(path, headers, headers_size, 0, 0, request);
}

// Fills in a request whose body is in memory, looks up the address of the service and starts it.
// @retail 0x3ba40f
HRESULT c_client::web_request_init(dword service, long method, const char *path, byte *reply, dword reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, s_request *request, s_options *options, s_task *before)
{
	HRESULT result;
	task_init(&request->wait);
	request->wait.event = event;
	request->wait.run = &c_client::web_request_block_ready;
	request->wait.state = PART_COMES;
	s_stream *stream = &request->stream;
	stream->more = &c_client::web_request_has_more;
	stream->received = &c_client::web_request_no_callback;
	stream->notify = &c_client::web_request_copy_block;
	stream->close = 0;
	stream->before = before;
	stream->block = &request->wait;
	stream->after = 0;
	task_init(request);
	request->event = event;
	request->result = 0;
	request->final = 0;
	if (options != 0 && options->address.id != 0)
		request->address = options->address;
	else
	{
		result = service_get_info(service, &request->address);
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
	request->transfer.body = body;
	request->transfer.body_size = body_size;
	request->size = body_size;
	result = web_request_start_without_block(path, headers, headers_size, request);
done:
	return result;
}

// Makes and starts a request with a body in memory. The answer goes into the caller's buffer or behind the request. If the
// start fails, a request from the heap of the library is not freed.
// @retail 0x3ba54a
HRESULT c_client::web_request_send(dword service, long method, const char *path, byte *reply, dword *reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, long on_heap, s_request **out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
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
			*reply_size = request->data.length;
		if (on_heap != 0)
			heap_free(0);       // retail does not free the request here
		else
			memory_free_untagged(request);
	}
	else
		*out = request;
done:
	return result;
}

// Callback before each block: starts to read the next sectors of the file into the buffer.
// @retail 0x3ba635
HRESULT c_client::web_request_read_block(long what, s_request *request, s_task *)
{
	HRESULT result = 0;
	if (what == NOTIFY_BLOCK)
	{
		dword offset = (request->data.length + 3) & ~3;
		file_transfer_init(request->transfer.file, request->buffer + offset, (request->buffer_size - offset) & ~SECTOR_MASK, request->done, request->event, &request->transfer);
		result = file_transfer_start(&request->transfer, 1);
		if (SUCCEEDED(result))
			request->wait.state = PART_COMES;
	}
	return result;
}
