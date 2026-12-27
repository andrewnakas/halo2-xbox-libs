// Online library: the list of users about whom feedback was sent lately, sending feedback (a task with one web request), and the
// steps of the web request that downloads (GET, or POST with one block): waiting, connecting, sending, receiving, its start, progress.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

typedef unsigned short wchar;

extern "C"
{
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int __cdecl wcslen(const wchar *);
	int __stdcall lstrlenW(const wchar *);
	int __stdcall WideCharToMultiByte(dword page, dword flags, const wchar *, int, char *, int, const char *, int *);
}

#define E_FAIL 0x80004005
#define E_OUTOFMEMORY 0x8007000e
#define E_INVALIDARG 0x80070057
#define E_BAD_NET_REPLY 0x8007003a           // ERROR_BAD_NET_RESP of Win32
#define E_BUFFER_TOO_SMALL 0x8007007a
#define E_CONNECTION_RESET 0x80072746        // the socket error WSAECONNRESET: the connection ended too early
#define ONLINE_DONE 0x1500f0                 // the task is finished
#define ONLINE_E_NO_CLIENT 0x80150005        // the library is not started

// results of the callbacks and of the tasks that a request waits for
#define REQUEST_AGAIN 0x15fffe               // a new request is in the buffer: connect once more
#define REQUEST_NOT_NEEDED 0x15ffff          // everything is there already: no request

// s_request.flags
#define REQUEST_SHUT_DOWN_SENDING 0x100000   // tell the server that nothing more is sent, whatever its address is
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
#define HTTP_OK 200
#define HTTP_BAD_REQUEST 400                 // the first of the errors

// s_request.state of a download
#define DOWNLOAD_WAIT_BEFORE 0
#define DOWNLOAD_WAIT_DELAY 1
#define DOWNLOAD_CONNECT 2
#define DOWNLOAD_SEND 3
#define DOWNLOAD_RECEIVE 4
#define DOWNLOAD_BLOCK 5                     // the task for a block has the full buffer
#define DOWNLOAD_WAIT_AFTER 6
#define DOWNLOAD_END 7
#define DOWNLOAD_DONE 8

#define FEEDBACK_SERVICE 8                   // number of the service in the table of the logon
#define FEEDBACK_HEAD 0x16                   // size of the message without its text
#define FEEDBACK_ANSWER_SIZE 0x9c
#define FEEDBACK_TAG 0x37                    // tags of the memory blocks
#define FEEDBACK_TASK_TAG 0x8036
#define SENT_USERS 20                        // are remembered for each user
#define MOST_TEXT 255                        // bytes of UTF-8
#define REQUEST_TIMEOUT 30000                // ms
#define CP_UTF8 65001

#pragma pack(push, 4)
struct __single_inheritance c_client;
struct s_request;
struct s_task;
struct s_feedback_task;

typedef HRESULT (c_client::*request_step)(s_request *);
typedef HRESULT (c_client::*request_notify)(long what, s_request *, s_task *);

struct s_buffer { dword length; byte *data; };
struct s_receive { byte unknown_00[0x10]; long socket; byte unknown_14[0x38 - 0x14]; };
struct s_timer { dword unknown_00[5]; };

struct s_stream                   // who is asked and told about the progress of a request
{
	HRESULT (c_client::*failed)(HRESULT result, s_request *);
	request_step answered;        // 0x4: the head of the answer is read
	request_step full;            // 0x8: true if the task for a block has to take the buffer now
	request_step more;            // 0xc: 0 when all is there
	request_notify notify;        // 0x10
	dword unknown_14;             // called when the request is closed
	s_task *before;               // 0x18: tasks to wait for before the start, before each block, at the end
	s_task *block;                // 0x1c
	s_task *after;                // 0x20
};

struct s_request                  // a web request; this file has the steps of a download
{
	request_step run;             // 0x0
	request_step cleanup;         // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT final;                // 0x10: error in the head of the answer; becomes the result at the end
	dword state;                  // 0x14: DOWNLOAD_..
	dword flags;                  // 0x18: REQUEST_..
	dword timeout;                // 0x1c: ms for each state
	dword started;                // 0x20: when the state began
	long method;                  // 0x24: its number in the table of limits
	dword delay;                  // 0x28: ms to wait first, by the limits
	dword number;                 // 0x2c: of this call in the table of limits
	dword service;                // 0x30
	union
	{
		byte address_first;       // 0x34: if it is 0 the sending side is shut down after the request
		dword address;
	};
	byte unknown_38[0x70 - 0x38];
	s_receive receive;            // 0x70
	s_buffer data;                // 0xa8
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	dword status;                 // 0xb8: HTTP status
	byte unknown_bc[0xd0 - 0xbc];
	qword total;                  // 0xd0: bytes to receive
	qword done;                   // 0xd8: received
	byte unknown_e0[0xf0 - 0xe0];
	dword used;                   // 0xf0: of the buffer
	dword head;                   // 0xf4: HEAD_..
	byte unknown_f8[0x104 - 0xf8];
	s_stream stream;              // 0x104
	long pooled;                  // 0x128
	s_timer timer;                // 0x12c
};

struct s_user { qword id; byte unknown_08[0x70 - 8]; };
struct s_user_id { qword id; dword flags; };

#pragma pack(push, 1)
struct s_sent { qword id; byte kinds; };   // a bit for each kind; kinds above 7 do not fit
struct s_sent_list                // 0xb5 bytes: the last users a user sent feedback about
{
	byte next;                    // the place that is used next
	s_sent sent[SENT_USERS];      // 0x1
};

struct s_feedback                 // the message
{
	qword from;
	qword about;                  // 0x8
	dword title_id;               // 0x10
	byte kind;                    // 0x14
	byte length;                  // 0x15: of the text
	char text[1];                 // 0x16: UTF-8
};
#pragma pack(pop)

struct s_feedback_text { const wchar *text; };

struct s_feedback_task            // 0x18 bytes
{
	HRESULT (c_client::*run)(s_feedback_task *);
	void (c_client::*cleanup)(s_feedback_task *);
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword status;                 // 0x10: HTTP status
	s_feedback *body;             // 0x14
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xd0 - 8];
	s_user *online_users;         // 0xd0
	byte unknown_d4[0x18a8 - 0xd4];
	s_sent_list sent_lists[4];    // 0x18a8

	HRESULT feedback_forget_sent(long player);
	long feedback_note_sent(long player, s_user_id about, dword kind);
	HRESULT feedback_run(s_feedback_task *task);
	void feedback_end(s_feedback_task *task);
	HRESULT feedback_make_task(s_feedback_task **out, dword size, void *event);
	HRESULT feedback_send(long player, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out);
	HRESULT web_download_wait_before(s_request *request);
	HRESULT web_request_wait_delay(s_request *request);
	HRESULT web_download_wait_after(s_request *request);
	HRESULT web_download_close(s_request *request);
	HRESULT web_download_run(s_request *request);
	void web_request_forget_call(s_request *request);
	HRESULT web_download_start(const char *path, const char *headers, dword headers_size, const void *body, dword size, long time, long offset_low, long offset_high, s_request *request);
	HRESULT web_download_check_answer(s_request *request);
	long web_download_wants_more(s_request *request);
	HRESULT web_download_get_progress(s_request *request, dword *percent, qword *done, qword *total);
	HRESULT web_download_connected(s_request *request);
	HRESULT web_download_sent(s_request *request);
	HRESULT web_download_received(s_request *request);

	void task_init(void *task);
	HRESULT task_continue(void *task);
	void task_close(void *task);
	HRESULT web_request_get_results(s_request *, byte **data, dword *size, qword *done, qword *total, dword *status, long);
	HRESULT web_request_send(dword service, long method, const char *path, byte *reply, dword *reply_size, const char *headers, dword headers_size, const void *body, dword body_size, dword timeout, void *event, long on_heap, s_request **out);
	HRESULT web_request_print_get(dword service, const char *path, dword address, byte *buffer, dword *size, const char *headers, dword headers_size, long time, long offset_low, long offset_high, dword flags);
	HRESULT web_request_print_post(dword service, const char *path, dword address, byte *buffer, dword *size, const char *headers, dword headers_size, qword length, dword flags);
	void web_request_end_call(dword service, long method, dword number, s_request *, long started);
	HRESULT web_request_read_head(s_request *request, dword size, dword *body);
	HRESULT web_request_make_event(s_request *request, void **event);
	HRESULT web_request_run_steps(s_request *request, const request_step *steps, dword count);
	HRESULT web_request_connect(s_request *request);
	void web_request_shut_down(s_request *request);
	HRESULT web_request_free(s_request *request);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *, dword tag);
	HRESULT socket_transfer_get_result(s_receive *receive, dword *size, long, long);
	HRESULT socket_transfer_start(s_receive *receive, long send);
	void socket_transfer_init(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_receive *receive);
	void function_3cf990(s_timer *timer, void *event, dword milliseconds);
};
#pragma pack(pop)

void __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();
long __stdcall function_3cd193(long socket);
long __stdcall function_3cd19e(long socket, long how);
extern const request_step g_online_download_steps[DOWNLOAD_DONE];

// Forgets about whom a player has sent feedback.
// @retail 0x3b8c8c
HRESULT c_client::feedback_forget_sent(long player)
{
	sent_lists[player].next = 0;
	for (dword i = 0; i < SENT_USERS; i++)
	{
		sent_lists[player].sent[i].id = 0;
		sent_lists[player].sent[i].kinds = 0;
	}
	return 0;
}

// Notes that a player sends feedback of this kind about a user; 0 if he did so before. The last 20 users are remembered, and
// for each a byte of kinds, so that kinds above 7 always count as new.
// @retail 0x3b8cbb
long c_client::feedback_note_sent(long player, s_user_id about, dword kind)
{
	dword i;
	for (i = 0; i < SENT_USERS; i++)
		if (sent_lists[player].sent[i].id == about.id)
			break;
	if (i == SENT_USERS)
	{
		i = sent_lists[player].next;
		sent_lists[player].sent[i].id = about.id;
		sent_lists[player].sent[i].kinds = 0;
		sent_lists[player].next = (byte)(sent_lists[player].next + 1) % SENT_USERS;
	}
	if (i < SENT_USERS && (sent_lists[player].sent[i].kinds & (1 << kind)))
		return 0;
	sent_lists[player].sent[i].kinds |= 1 << kind;
	return 1;
}

// Run: waits for the web request.
// @retail 0x3b8d80
HRESULT c_client::feedback_run(s_feedback_task *task)
{
	HRESULT result;
	if (task->request == 0)
	{
		result = ONLINE_DONE;
		goto done;
	}
	result = task_continue(task->request);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			byte *data = 0;
			dword size = 0;
			dword status = 0;
			qword done, total;
			result = web_request_get_results(task->request, &data, &size, &done, &total, &status, 0);
			task->status = status;
			if (data == 0 || status != HTTP_OK)
				result = E_FAIL;
		}
		if (task->request != 0)
		{
			task_close(task->request);
			task->request = 0;
		}
		if (FAILED(result))
			goto done;
	}
	if (result != ONLINE_DONE)
		result = 0;
done:
	return result;
}

// Clean-up of the task.
// @retail 0x3b8e19
void c_client::feedback_end(s_feedback_task *task)
{
	if (task->request != 0)
	{
		task_close(task->request);
		task->request = 0;
	}
	if (task->body != 0)
		memory_free(task->body, FEEDBACK_TAG);
	memory_free(task, FEEDBACK_TASK_TAG);
}

// Makes the task with memory for its message.
// @retail 0x3b8e55
HRESULT c_client::feedback_make_task(s_feedback_task **out, dword size, void *event)
{
	HRESULT result = 0;
	*out = (s_feedback_task *)memory_allocate_cleared(sizeof(s_feedback_task), FEEDBACK_TASK_TAG);
	if (*out == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	task_init(*out);
	(*out)->run = &c_client::feedback_run;
	(*out)->cleanup = &c_client::feedback_end;
	(*out)->event = event;
	(*out)->body = 0;
	if (size > 0)
	{
		(*out)->body = (s_feedback *)memory_allocate_cleared(size, FEEDBACK_TAG);
		if ((*out)->body == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
	}
	(*out)->request = 0;
	(*out)->status = 0;
	goto done;
failed:
	if (*out != 0)
	{
		if ((*out)->body != 0)
			memory_free((*out)->body, FEEDBACK_TAG);
		memory_free(*out, FEEDBACK_TASK_TAG);
	}
done:
	return result;
}

// Sends feedback about a user, with a text of up to 255 bytes. What was sent before is not sent again; the task is then
// finished at once.
// @retail 0x3b8efe
HRESULT c_client::feedback_send(long player, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	dword size = 0;
	dword length = 0;
	s_feedback_task *task = 0;
	*out = 0;
	if (feedback_note_sent(player, about, kind) == 1)
	{
		size = FEEDBACK_HEAD;
		if (text->text != 0)
		{
			length = WideCharToMultiByte(CP_UTF8, 0, text->text, lstrlenW(text->text) + 1, 0, 0, 0, 0);
			if (length > MOST_TEXT)
				length = MOST_TEXT;
			size = length + FEEDBACK_HEAD;
		}
	}
	result = feedback_make_task(&task, size, event);
	if (FAILED(result))
		goto failed;
	if (size == 0)
		function_2d61cb(event);
	else
	{
		s_feedback *body = task->body;
		body->title_id = title_id;
		body->from = online_users[player].id;
		body->about = about.id;
		body->kind = (byte)kind;
		body->length = 0;
		if (text->text != 0)
		{
			int count = wcslen(text->text) + 1;
			body->length = (byte)length;
			WideCharToMultiByte(CP_UTF8, 0, text->text, count, body->text, length, 0, 0);
		}
		dword reply_size = FEEDBACK_ANSWER_SIZE;
		result = web_request_send(FEEDBACK_SERVICE, 0, "/fbserver/fbserver.ashx", 0, &reply_size, 0, 0, task->body, size, REQUEST_TIMEOUT, event, 0, &task->request);
	}
	if (SUCCEEDED(result))
	{
		*out = task;
		goto done;
	}
failed:
	if (task != 0)
		task_close(task);
done:
	return result;
}

// Step 0: runs the task that has to end before the request. It may say that no request is needed.
// @retail 0x3b9076
HRESULT c_client::web_download_wait_before(s_request *request)
{
	HRESULT result = task_continue(request->stream.before);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if (result == REQUEST_NOT_NEEDED)
	{
		if (request->stream.after == 0)
		{
			request->state = DOWNLOAD_END;
			return 0;
		}
		if (request->stream.notify != 0)
		{
			result = (this->*request->stream.notify)(NOTIFY_AFTER, request, request->stream.after);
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

// Step 1, for both kinds of requests: waits the time that the limits demand, then connects.
// @retail 0x3b9105
HRESULT c_client::web_request_wait_delay(s_request *request)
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

// Step 6: runs the task that has to end after the request.
// @retail 0x3b9136
HRESULT c_client::web_download_wait_after(s_request *request)
{
	HRESULT result = task_continue(request->stream.after);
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
HRESULT c_client::web_download_close(s_request *request)
{
	web_request_shut_down(request);
	request->state = DOWNLOAD_DONE;
	return 0;
}

// Run of a download: does the step for its state.
// @retail 0x3b9174
HRESULT c_client::web_download_run(s_request *request)
{
	return web_request_run_steps(request, g_online_download_steps, DOWNLOAD_DONE);
}

// Takes the request out of the table of limits, if it is among the last 8 calls of its method.
// @retail 0x3b9187
void c_client::web_request_forget_call(s_request *request)
{
	web_request_end_call(request->service, request->method, request->number, request, request->state > DOWNLOAD_WAIT_DELAY);
}

// Starts a download. With a body it is a POST, else a GET, on wish from a place in the file on.
// @retail 0x3b91a8
HRESULT c_client::web_download_start(const char *path, const char *headers, dword headers_size, const void *body, dword size, long time, long offset_low, long offset_high, s_request *request)
{
	HRESULT result;
	request->run = &c_client::web_download_run;
	request->cleanup = &c_client::web_request_free;
	memset(&request->timer, 0, sizeof(request->timer));
	result = web_request_make_event(request, 0);
	if (FAILED(result))
		goto failed;
	function_2d61cb(request->event);
	request->flags |= REQUEST_IS_DOWNLOAD;
	s_stream *stream = &request->stream;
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
	request->data.length = request->buffer_size;
	request->data.data = request->buffer;
	qword length;
	length = size;
	if (request->service != 0)
	{
		if (body != 0)
			result = web_request_print_post(request->service, path, request->address, request->buffer, &request->data.length, headers, headers_size, length, request->flags);
		else
			result = web_request_print_get(request->service, path, request->address, request->buffer, &request->data.length, headers, headers_size, time, offset_low, offset_high, request->flags);
	}
	else if (request->stream.before == 0)
		result = E_INVALIDARG;
	if (FAILED(result))
		goto failed;
	if (body != 0 && (dword)length != 0)
	{
		dword used = request->data.length;
		request->data.length = used + size;
		if (request->data.length > request->buffer_size)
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
HRESULT c_client::web_download_check_answer(s_request *request)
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
long c_client::web_download_wants_more(s_request *request)
{
	return request->done >= request->total ? 0 : 1;
}

// How much is received, in bytes and percent.
// @retail 0x3b93a3
HRESULT c_client::web_download_get_progress(s_request *request, dword *percent, qword *done, qword *total)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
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
HRESULT c_client::web_download_connected(s_request *request)
{
	HRESULT result = task_continue(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
	{
		if (request->stream.failed != 0 && (this->*request->stream.failed)(result, request) == REQUEST_AGAIN)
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
HRESULT c_client::web_download_sent(s_request *request)
{
	HRESULT result = task_continue(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if ((request->flags & REQUEST_SHUT_DOWN_SENDING) || request->address_first == 0)
		function_3cd19e(request->receive.socket, SHUT_DOWN_SENDING);
	request->data.length = request->buffer_size;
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
HRESULT c_client::web_download_received(s_request *request)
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
		result = web_request_read_head(request, size, &body);
		if (FAILED(result))
			goto failed;
		if (body != 0)
		{
			result = (this->*request->stream.answered)(request);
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
	result = (this->*request->stream.more)(request);
	if (FAILED(result))
		goto failed;
	if (result == 0)
	{
		if (request->stream.after != 0)
		{
			if (request->stream.notify != 0)
			{
				result = (this->*request->stream.notify)(NOTIFY_AFTER, request, request->stream.after);
				if (FAILED(result))
					goto failed;
			}
			request->state = DOWNLOAD_WAIT_AFTER;
		}
		else
			request->state = DOWNLOAD_END;
		return 0;
	}
	if ((this->*request->stream.full)(request) != 0)
	{
		if (request->stream.notify != 0)
		{
			result = (this->*request->stream.notify)(NOTIFY_BLOCK, request, request->stream.block);
			if (FAILED(result))
				goto failed;
		}
		request->state = DOWNLOAD_BLOCK;
		return 0;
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
	request->state = DOWNLOAD_DONE;
	return 0;
}
