// Online library: the list of users about whom feedback was sent lately, sending feedback (a task with one web request), and the
// steps of the older web request task: waiting, connecting, sending, receiving, its start and the queries of its progress.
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
	request_step answered;        // 0x4
	request_step full;            // 0x8
	request_step more;            // 0xc: 0 when all is there
	request_notify notify;        // 0x10
	dword unknown_14;
	s_task *before;               // 0x18: tasks to wait for before the start, before each block, at the end
	s_task *block;                // 0x1c
	s_task *after;                // 0x20
};

struct s_request                  // the older web request task
{
	request_step run;             // 0x0
	request_step cleanup;         // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT final;                // 0x10
	dword state;                  // 0x14
	dword flags;                  // 0x18
	dword timeout;                // 0x1c
	dword started;                // 0x20
	long field_24;
	dword delay;                  // 0x28
	dword field_2c;
	dword address;                // 0x30
	union
	{
		byte secure;              // 0x34
		dword path_flags;
	};
	byte unknown_38[0x70 - 0x38];
	s_receive receive;            // 0x70
	s_buffer data;                // 0xa8
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	dword status;                 // 0xb8
	byte unknown_bc[0xd0 - 0xbc];
	qword total;                  // 0xd0: bytes to receive
	qword done;                   // 0xd8
	byte unknown_e0[0xf0 - 0xe0];
	dword used;                   // 0xf0
	dword head;                   // 0xf4: state of the answer's head
	byte unknown_f8[0x104 - 0xf8];
	s_stream stream;              // 0x104
	long pooled;                  // 0x128
	s_timer timer;                // 0x12c
};

struct s_user { qword id; byte unknown_08[0x70 - 8]; };
struct s_user_id { qword id; dword flags; };

#pragma pack(push, 1)
struct s_sent { qword id; byte kinds; };
struct s_sent_list                // 0xb5 bytes: the last users a user sent feedback about
{
	byte next;
	s_sent sent[20];              // 0x1
};

struct s_feedback                 // the message
{
	qword from;
	qword about;                  // 0x8
	dword title_id;               // 0x10
	byte kind;                    // 0x14
	byte length;                  // 0x15
	char text[1];                 // 0x16
};
#pragma pack(pop)

struct s_feedback_text { const wchar *text; };

struct s_feedback_task            // 0x18 bytes
{
	HRESULT (c_client::*run)(s_feedback_task *);
	void (c_client::*cleanup)(s_feedback_task *);
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword status;                 // 0x10
	s_feedback *body;             // 0x14
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xd0 - 8];
	s_user *users;                // 0xd0
	byte unknown_d4[0x18a8 - 0xd4];
	s_sent_list sent_lists[4];    // 0x18a8

	HRESULT function_3b8c8c(long user);
	long function_3b8cbb(long user, s_user_id about, dword kind);
	HRESULT function_3b8d80(s_feedback_task *task);
	void function_3b8e19(s_feedback_task *task);
	HRESULT function_3b8e55(s_feedback_task **out, dword size, void *event);
	HRESULT function_3b8efe(long user, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out);
	HRESULT function_3b9076(s_request *request);
	HRESULT function_3b9105(s_request *request);
	HRESULT function_3b9136(s_request *request);
	HRESULT function_3b915c(s_request *request);
	HRESULT function_3b9174(s_request *request);
	void function_3b9187(s_request *request);
	HRESULT function_3b91a8(const char *path, const char *headers, dword headers_size, const void *body, dword size, long, long, long, s_request *request);
	HRESULT function_3b9328(s_request *request);
	long function_3b9377(s_request *request);
	HRESULT function_3b93a3(s_request *request, dword *percent, qword *done, qword *total);
	HRESULT function_3b9441(s_request *request);
	HRESULT function_3b94de(s_request *request);
	HRESULT function_3b958e(s_request *request);

	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b9d63(s_request *, byte **data, dword *size, qword *done, qword *total, dword *status, long);
	HRESULT function_3ba54a(dword service, long, const char *path, byte *reply, dword *reply_size, const char *headers, dword headers_size, const void *body, dword body_size, dword timeout, void *event, long pool, s_request **out);
	HRESULT function_3c133c(dword address, const char *path, dword, byte *buffer, dword *size, const char *headers, dword headers_size, long, long, long, dword flags);
	HRESULT function_3c1515(dword address, const char *path, dword, byte *buffer, dword *size, const char *headers, dword headers_size, qword length, dword flags);
	void function_3c1756(dword address, long, dword, s_request *, long started);
	HRESULT function_3c1b68(s_request *request, dword size, dword *body);
	HRESULT function_3c1d7f(s_request *request, void **event);
	HRESULT function_3c1dd5(s_request *request, const request_step *steps, dword count);
	HRESULT function_3c1ef3(s_request *request);
	void function_3c1f83(s_request *request);
	HRESULT function_3c2032(s_request *request);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	HRESULT function_3c2282(s_receive *receive, dword *size, long, long);
	HRESULT function_3c248a(s_receive *receive, long send);
	void function_3c2507(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_receive *receive);
	void function_3cf990(s_timer *timer, void *event, dword milliseconds);
};
#pragma pack(pop)

void __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();
long __stdcall function_3cd193(long socket);
long __stdcall function_3cd19e(long socket, long how);
extern const request_step data_56b5f8[8];

HRESULT c_client::function_3b8c8c(long user)
{
	sent_lists[user].next = 0;
	for (dword i = 0; i < 20; i++)
	{
		sent_lists[user].sent[i].id = 0;
		sent_lists[user].sent[i].kinds = 0;
	}
	return 0;
}

long c_client::function_3b8cbb(long user, s_user_id about, dword kind)
{
	dword i;
	for (i = 0; i < 20; i++)
		if (sent_lists[user].sent[i].id == about.id)
			break;
	if (i == 20)
	{
		i = sent_lists[user].next;
		sent_lists[user].sent[i].id = about.id;
		sent_lists[user].sent[i].kinds = 0;
		sent_lists[user].next = (byte)(sent_lists[user].next + 1) % 20;
	}
	if (i < 20 && (sent_lists[user].sent[i].kinds & (1 << kind)))
		return 0;
	sent_lists[user].sent[i].kinds |= 1 << kind;
	return 1;
}

HRESULT c_client::function_3b8d80(s_feedback_task *task)
{
	HRESULT result;
	if (task->request == 0)
	{
		result = 0x1500f0;
		goto done;
	}
	result = function_3b065b(task->request);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			byte *data = 0;
			dword size = 0;
			dword status = 0;
			qword done, total;
			result = function_3b9d63(task->request, &data, &size, &done, &total, &status, 0);
			task->status = status;
			if (data == 0 || status != 200)
				result = 0x80004005;
		}
		if (task->request != 0)
		{
			function_3b0670(task->request);
			task->request = 0;
		}
		if (FAILED(result))
			goto done;
	}
	if (result != 0x1500f0)
		result = 0;
done:
	return result;
}

void c_client::function_3b8e19(s_feedback_task *task)
{
	if (task->request != 0)
	{
		function_3b0670(task->request);
		task->request = 0;
	}
	if (task->body != 0)
		function_3c20d2(task->body, 0x37);
	function_3c20d2(task, 0x8036);
}

HRESULT c_client::function_3b8e55(s_feedback_task **out, dword size, void *event)
{
	HRESULT result = 0;
	*out = (s_feedback_task *)function_3c20a0(sizeof(s_feedback_task), 0x8036);
	if (*out == 0)
	{
		result = 0x8007000e;
		goto failed;
	}
	function_3b064a(*out);
	(*out)->run = &c_client::function_3b8d80;
	(*out)->cleanup = &c_client::function_3b8e19;
	(*out)->event = event;
	(*out)->body = 0;
	if (size > 0)
	{
		(*out)->body = (s_feedback *)function_3c20a0(size, 0x37);
		if ((*out)->body == 0)
		{
			result = 0x8007000e;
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
			function_3c20d2((*out)->body, 0x37);
		function_3c20d2(*out, 0x8036);
	}
done:
	return result;
}

HRESULT c_client::function_3b8efe(long user, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	dword size = 0;
	dword length = 0;
	s_feedback_task *task = 0;
	*out = 0;
	if (function_3b8cbb(user, about, kind) == 1)
	{
		size = 0x16;
		if (text->text != 0)
		{
			length = WideCharToMultiByte(65001, 0, text->text, lstrlenW(text->text) + 1, 0, 0, 0, 0);
			if (length > 255)
				length = 255;
			size = length + 0x16;
		}
	}
	result = function_3b8e55(&task, size, event);
	if (FAILED(result))
		goto failed;
	if (size == 0)
		function_2d61cb(event);
	else
	{
		s_feedback *body = task->body;
		body->title_id = title_id;
		body->from = users[user].id;
		body->about = about.id;
		body->kind = (byte)kind;
		body->length = 0;
		if (text->text != 0)
		{
			int count = wcslen(text->text) + 1;
			body->length = (byte)length;
			WideCharToMultiByte(65001, 0, text->text, count, body->text, length, 0, 0);
		}
		dword reply_size = 0x9c;
		result = function_3ba54a(8, 0, "/fbserver/fbserver.ashx", 0, &reply_size, 0, 0, task->body, size, 30000, event, 0, &task->request);
	}
	if (SUCCEEDED(result))
	{
		*out = task;
		goto done;
	}
failed:
	if (task != 0)
		function_3b0670(task);
done:
	return result;
}

HRESULT c_client::function_3b9076(s_request *request)
{
	HRESULT result = function_3b065b(request->stream.before);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if (result == 0x15ffff)
	{
		if (request->stream.after == 0)
		{
			request->state = 7;
			return 0;
		}
		if (request->stream.notify != 0)
		{
			result = (this->*request->stream.notify)(2, request, request->stream.after);
			if (FAILED(result))
				goto failed;
		}
		request->state = 6;
		return 0;
	}
	if (request->delay != 0)
	{
		function_3cf990(&request->timer, request->event, request->delay);
		request->state = 1;
		return 0;
	}
	result = function_3c1ef3(request);
	if (FAILED(result))
		goto failed;
	request->state = 2;
	return 0;
failed:
	request->result = result;
	request->state = 7;
	return 0;
}

HRESULT c_client::function_3b9105(s_request *request)
{
	if (function_3314b0() - request->started >= request->delay)
	{
		request->delay = 0;
		HRESULT result = function_3c1ef3(request);
		request->state = 2;
		return result;
	}
	return 0;
}

HRESULT c_client::function_3b9136(s_request *request)
{
	HRESULT result = function_3b065b(request->stream.after);
	if (result != 0)
	{
		request->state = 7;
		if (FAILED(result))
			request->result = result;
	}
	return 0;
}

HRESULT c_client::function_3b915c(s_request *request)
{
	function_3c1f83(request);
	request->state = 8;
	return 0;
}

HRESULT c_client::function_3b9174(s_request *request)
{
	return function_3c1dd5(request, data_56b5f8, 8);
}

void c_client::function_3b9187(s_request *request)
{
	function_3c1756(request->address, request->field_24, request->field_2c, request, request->state > 1);
}

HRESULT c_client::function_3b91a8(const char *path, const char *headers, dword headers_size, const void *body, dword size, long field_1c, long field_20, long field_24, s_request *request)
{
	HRESULT result;
	request->run = &c_client::function_3b9174;
	request->cleanup = &c_client::function_3c2032;
	memset(&request->timer, 0, sizeof(request->timer));
	result = function_3c1d7f(request, 0);
	if (FAILED(result))
		goto failed;
	function_2d61cb(request->event);
	request->flags |= 0x80000000;
	s_stream *stream = &request->stream;
	if (stream->before != 0)
	{
		if (stream->notify != 0)
		{
			result = (this->*stream->notify)(0, request, stream->before);
			if (FAILED(result))
				goto failed;
		}
		request->state = 0;
	}
	else if (request->delay != 0)
	{
		function_3cf990(&request->timer, request->event, request->delay);
		request->state = 1;
	}
	else
	{
		result = function_3c1ef3(request);
		if (FAILED(result))
			goto failed;
		request->state = 2;
	}
	request->data.length = request->buffer_size;
	request->data.data = request->buffer;
	qword length;
	length = size;
	if (request->address != 0)
	{
		if (body != 0)
			result = function_3c1515(request->address, path, request->path_flags, request->buffer, &request->data.length, headers, headers_size, length, request->flags);
		else
			result = function_3c133c(request->address, path, request->path_flags, request->buffer, &request->data.length, headers, headers_size, field_1c, field_20, field_24, request->flags);
	}
	else if (request->stream.before == 0)
		result = 0x80070057;
	if (FAILED(result))
		goto failed;
	if (body != 0 && (dword)length != 0)
	{
		dword used = request->data.length;
		request->data.length = used + size;
		if (request->data.length > request->buffer_size)
		{
			result = 0x8007007a;
			goto failed;
		}
		memmove(request->buffer + used, body, size);
	}
	request->started = function_3314b0();
	goto done;
failed:
	function_3c1f83(request);
done:
	return result;
}

HRESULT c_client::function_3b9328(s_request *request)
{
	if (request->status >= 400)
		return 0x8007003a;
	if (request->total > request->buffer_size)
	{
		request->buffer_size = (dword)request->total;
		return 0x8007007a;
	}
	return 0;
}

long c_client::function_3b9377(s_request *request)
{
	return request->done >= request->total ? 0 : 1;
}

HRESULT c_client::function_3b93a3(s_request *request, dword *percent, qword *done, qword *total)
{
	if (this == 0)
		return 0x80150005;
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

HRESULT c_client::function_3b9441(s_request *request)
{
	HRESULT result = function_3b065b(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
	{
		if (request->stream.failed != 0 && (this->*request->stream.failed)(result, request) == 0x15fffe)
		{
			result = function_3c1ef3(request);
			if (FAILED(result))
				goto failed;
			request->state = 2;
			request->started = function_3314b0();
			return 0;
		}
		goto failed;
	}
	function_3c2507(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
	result = function_3c248a(&request->receive, 1);
	if (FAILED(result))
		goto failed;
	request->flags |= 0x20000000;
	request->state = 3;
	return 0;
failed:
	request->result = result;
	request->state = 7;
	return 0;
}

HRESULT c_client::function_3b94de(s_request *request)
{
	HRESULT result = function_3b065b(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if ((request->flags & 0x100000) || request->secure == 0)
		function_3cd19e(request->receive.socket, 1);
	request->data.length = request->buffer_size;
	function_3c2507(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
	result = function_3c248a(&request->receive, 0);
	if (FAILED(result))
		goto failed;
	request->flags |= 0x20000000;
	if (request->flags & 0x800000)
		request->total = request->buffer_size;
	request->used = 0;
	request->state = 4;
	request->head = 1;
	return 0;
failed:
	request->result = result;
	request->state = 7;
	return 0;
}

HRESULT c_client::function_3b958e(s_request *request)
{
	dword size, body;
	HRESULT result = function_3b065b(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = function_3c2282(&request->receive, &size, 0, 0);
	if (FAILED(result))
		goto failed;
	if (size != 0)
	{
		result = function_3c1b68(request, size, &body);
		if (FAILED(result))
			goto failed;
		if (body != 0)
		{
			result = (this->*request->stream.answered)(request);
			if (FAILED(result))
				goto failed;
			if (result == 0x15fffe)
			{
				function_3cd193(request->receive.socket);
				request->receive.socket = -1;
				result = function_3c1ef3(request);
				if (FAILED(result))
					goto failed;
				request->state = 2;
				request->started = function_3314b0();
				return 0;
			}
			request->done += request->used;
		}
		else if (!(request->head & 3))
		{
			request->done += size;
			request->used += size;
		}
	}
	else if (request->flags & 0x800000)
		request->total = request->done;
	else
		result = 0x80072746;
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
				result = (this->*request->stream.notify)(2, request, request->stream.after);
				if (FAILED(result))
					goto failed;
			}
			request->state = 6;
		}
		else
			request->state = 7;
		return 0;
	}
	if ((this->*request->stream.full)(request) != 0)
	{
		if (request->stream.notify != 0)
		{
			result = (this->*request->stream.notify)(1, request, request->stream.block);
			if (FAILED(result))
				goto failed;
		}
		request->state = 5;
		return 0;
	}
	request->data.data = request->buffer + request->used;
	request->data.length = request->buffer_size - request->used;
	function_3c2507(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
	result = function_3c248a(&request->receive, 0);
	if (FAILED(result))
		goto failed;
	request->flags |= 0x20000000;
	return 0;
failed:
	request->result = result;
	request->state = 8;
	return 0;
}
