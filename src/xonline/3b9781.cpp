// Online library: web requests to the services. One step of the older request task, then the steps of the newer one (connect,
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

#pragma pack(push, 4)
struct __single_inheritance c_client;
struct s_request;
struct s_task;

typedef HRESULT (c_client::*request_step)(s_request *);
typedef HRESULT (c_client::*request_notify)(long what, s_request *, s_task *);
typedef HRESULT (c_client::*task_step)(s_task *);

struct s_task                     // the head of every task
{
	task_step run;
	task_step cleanup;
	void *event;                  // 0x8
	long state;                   // 0xc
};

struct s_buffer { dword length; byte *data; };

struct s_address { dword id; byte secure; byte unknown_5[3]; dword field_8; };

struct s_options { dword flags; s_address address; };

struct s_stream                   // where the body comes from, and who is told
{
	request_step more;            // 0x0: 1 while there is something to send
	request_step received;        // 0x4
	request_notify notify;        // 0x8
	request_step close;           // 0xc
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
	HRESULT final;                // 0x10
	dword state;                  // 0x14
	dword flags;                  // 0x18
	dword timeout;                // 0x1c
	dword started;                // 0x20
	long field_24;
	dword delay;                  // 0x28
	dword field_2c;
	s_address address;            // 0x30
	s_transfer transfer;          // 0x3c
	s_receive receive;            // 0x70
	s_buffer data;                // 0xa8
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	dword status;                 // 0xb8
	byte unknown_bc[8];
	qword time;                   // 0xc4
	byte unknown_cc[4];
	qword total;                  // 0xd0: bytes to receive
	qword done;                   // 0xd8
	qword sent;                   // 0xe0
	qword size;                   // 0xe8: bytes to send
	dword used;                   // 0xf0
	dword head;                   // 0xf4: bytes of the head; or the state of the answer's head
	byte unknown_f8[0x104 - 0xf8];
	s_stream stream;              // 0x104
	byte unknown_120[8];
	long pooled;                  // 0x128
	s_timer timer;                // 0x12c
	s_task wait;                  // 0x140
};

struct s_old_request              // the older task
{
	request_step run;             // 0x0
	request_step cleanup;         // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT final;                // 0x10
	dword state;                  // 0x14
	dword flags;                  // 0x18
	byte unknown_1c[0x70 - 0x1c];
	s_receive receive;            // 0x70
	s_buffer data;                // 0xa8
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	byte unknown_b8[0xf0 - 0xb8];
	dword used;                   // 0xf0
	byte unknown_f4[0x110 - 0xf4];
	HRESULT (c_client::*more)(s_old_request *);   // 0x110
	HRESULT (c_client::*notify)(long what, s_old_request *, s_task *);   // 0x114
	byte unknown_118[8];
	s_task *block;                // 0x120
	s_task *after;                // 0x124
};

struct c_client
{
	long references;

	HRESULT function_3b9781(s_old_request *request);
	HRESULT function_3b9856(const char *, long, long, long, long, long, s_old_request *);
	HRESULT function_3b987b(s_request *request);
	HRESULT function_3b990e(s_request *request);
	HRESULT function_3b998c(s_request *request);
	HRESULT function_3b99b4(s_request *request);
	HRESULT function_3b99cd(s_request *request);
	HRESULT function_3b99e0(const char *path, const char *headers, dword headers_size, const void *body, dword size, s_request *request);
	HRESULT function_3b9b4f(s_request *request);
	HRESULT function_3b9b7b(s_request *request);
	HRESULT function_3b9b80(long what, s_request *request, s_task *);
	HRESULT function_3b9be5(s_task *);
	HRESULT function_3b9bed(s_request *request);
	HRESULT function_3b9c7e(s_task *wait);
	HRESULT function_3b9cc5(s_request *request, dword *percent, qword *sent, qword *size);
	HRESULT function_3b9d63(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, qword *time);
	HRESULT function_3b9dff(s_request *request);
	HRESULT function_3b9e65(s_request *request);
	HRESULT function_3ba024(s_request *request);
	HRESULT function_3ba1c7(s_request *request);
	HRESULT function_3ba360(s_request *request);
	HRESULT function_3ba3f3(const char *path, const char *headers, dword headers_size, s_request *request);
	HRESULT function_3ba40f(dword service, long, const char *path, byte *reply, dword reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, s_request *request, s_options *options, s_task *before);
	HRESULT function_3ba54a(dword service, long, const char *path, byte *reply, dword *reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, long pool, s_request **out);
	HRESULT function_3ba635(long what, s_request *request, s_task *);

	HRESULT function_3a38b7(dword service, s_address *address);
	void function_3b064a(void *task);
	void function_3b0658(void *task);
	HRESULT function_3b065b(void *task);
	HRESULT function_3b91a8(const char *, long, long, long, long, long, long, long, s_old_request *);
	HRESULT function_3c1515(dword id, const char *path, dword, byte *buffer, dword *size, const char *headers, dword headers_size, qword length, dword flags);
	HRESULT function_3c164b(dword service, long, s_request *request, qword size, dword *delay, dword *);
	HRESULT function_3c1b68(s_request *request, dword size, dword *body);
	HRESULT function_3c1d7f(s_request *request, void **event);
	HRESULT function_3c1dd5(s_request *request, const request_step *steps, dword count);
	HRESULT function_3c1ef3(s_request *request);
	void function_3c1f83(s_request *request);
	HRESULT function_3c2032(s_request *request);
	void *function_3c209b(dword size, dword tag);
	void function_3c20d7(void *);
	void *function_3c20e5(dword size, dword tag);
	void function_3c210d(void *);
	HRESULT function_3c2195(s_transfer *transfer, long write);
	void function_3c21f5(void *file, void *data, dword size, qword position, void *event, s_transfer *transfer);
	HRESULT function_3c224d(s_transfer *transfer, dword *size, byte **data);
	HRESULT function_3c2282(s_receive *receive, dword *size, long, long);
	HRESULT function_3c248a(s_receive *receive, long send);
	void function_3c2507(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_receive *receive);
	void function_3cf990(s_timer *timer, void *event, dword milliseconds);
};
#pragma pack(pop)

void __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();
long __stdcall function_3cd19e(long socket, long how);
extern const request_step data_56b618[10];

HRESULT c_client::function_3b9781(s_old_request *request)
{
	HRESULT result = function_3b065b(request->block);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = (this->*request->more)(request);
	if (FAILED(result))
		goto failed;
	if (result == 0)
	{
		function_3cd19e(request->receive.socket, 2);
		if (request->after != 0)
		{
			if (request->notify != 0)
			{
				result = (this->*request->notify)(2, request, request->after);
				if (FAILED(result))
					goto failed;
			}
			request->state = 6;
		}
		else
			request->state = 7;
		return 0;
	}
	request->data.data = request->buffer + request->used;
	request->data.length = request->buffer_size - request->used;
	function_3c2507(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
	result = function_3c248a(&request->receive, 0);
	if (FAILED(result))
		goto failed;
	request->flags |= 0x20000000;
	request->state = 4;
	return 0;
failed:
	request->result = result;
	request->state = 7;
	return 0;
}

HRESULT c_client::function_3b9856(const char *a, long b, long c, long d, long e, long f, s_old_request *request)
{
	return function_3b91a8(a, b, c, 0, 0, d, e, f, request);
}

HRESULT c_client::function_3b987b(s_request *request)
{
	HRESULT result = function_3b065b(request->stream.before);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	if (result == 0x15ffff)
	{
		result = 0;
		if (request->stream.after != 0)
		{
			if (request->stream.notify != 0)
			{
				result = (this->*request->stream.notify)(2, request, request->stream.after);
				if (FAILED(result))
					goto failed;
				result = 0;
			}
			request->state = 8;
			goto done;
		}
		request->state = 9;
		goto done;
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
	request->state = 9;
done:
	return result;
}

HRESULT c_client::function_3b990e(s_request *request)
{
	HRESULT result = function_3b065b(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	request->flags |= 2;
	request->done = 0;
	request->sent = 0;
	request->used = 0;
	request->head = request->data.length;
	s_stream *stream = &request->stream;
	if (stream->notify != 0)
	{
		result = (this->*stream->notify)(1, request, stream->block);
		if (FAILED(result))
			goto failed;
	}
	request->state = 3;
	return 0;
failed:
	request->result = result;
	request->state = 9;
	return result;
}

HRESULT c_client::function_3b998c(s_request *request)
{
	HRESULT result = function_3b065b(request->stream.after);
	if (result != 0)
	{
		request->state = 9;
		if (FAILED(result))
		{
			request->result = result;
			return result;
		}
	}
	return 0;
}

HRESULT c_client::function_3b99b4(s_request *request)
{
	function_3c1f83(request);
	request->state = 10;
	return request->result;
}

HRESULT c_client::function_3b99cd(s_request *request)
{
	return function_3c1dd5(request, data_56b618, 10);
}

HRESULT c_client::function_3b99e0(const char *path, const char *headers, dword headers_size, const void *body, dword size, s_request *request)
{
	HRESULT result;
	qword length;
	request->run = &c_client::function_3b99cd;
	request->cleanup = &c_client::function_3c2032;
	memset(&request->timer, 0, sizeof(request->timer));
	result = function_3c1d7f(request, 0);
	if (FAILED(result))
		goto failed;
	function_2d61cb(request->event);
	request->flags &= ~0x80000000;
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
	length = request->size;
	request->data.length = request->buffer_size;
	request->data.data = request->buffer;
	if (body != 0)
		length += size;
	if (request->address.id != 0)
		result = function_3c1515(request->address.id, path, *(dword *)&request->address.secure, request->buffer, &request->data.length, headers, headers_size, length, request->flags);
	else if (request->stream.before == 0)
		result = 0x80070057;
	if (FAILED(result))
		goto failed;
	if (body != 0 && size != 0)
	{
		dword offset = request->data.length;
		request->data.length = offset + size;
		if (request->data.length > request->buffer_size)
		{
			result = 0x8007007a;
			goto failed;
		}
		memmove(request->buffer + offset, body, size);
	}
	request->started = function_3314b0();
	return result;
failed:
	function_3c1f83(request);
	return result;
}

HRESULT c_client::function_3b9b4f(s_request *request)
{
	if (request->sent >= request->size)
		return 0;
	return 1;
}

HRESULT c_client::function_3b9b7b(s_request *request)
{
	return 0;
}

HRESULT c_client::function_3b9b80(long what, s_request *request, s_task *)
{
	if (what == 1)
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
		request->wait.state = 0;
	}
	return 0;
}

HRESULT c_client::function_3b9be5(s_task *)
{
	return 0x1500f0;
}

HRESULT c_client::function_3b9bed(s_request *request)
{
	dword size;
	HRESULT result = function_3b065b(&request->transfer);
	if (result == 0)
		return 0;
	if (SUCCEEDED(result))
		result = function_3c224d(&request->transfer, &size, 0);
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
	request->wait.state = 1;
	return 0;
}

HRESULT c_client::function_3b9c7e(s_task *wait)
{
	HRESULT result = 0;
	s_request *request = (s_request *)((byte *)wait - 0x140);
	if (request->wait.state == 0)
		result = function_3b9bed(request);
	else
	{
		request->wait.state = 1;
		request->result = 0x80004005;
	}
	if (request->wait.state == 1)
	{
		result = request->result;
		if (SUCCEEDED(result))
			result = 0x1500f0;
	}
	return result;
}

HRESULT c_client::function_3b9cc5(s_request *request, dword *percent, qword *sent, qword *size)
{
	if (this == 0)
		return 0x80150005;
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

HRESULT c_client::function_3b9d63(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, qword *time)
{
	if (this == 0)
		return 0x80150005;
	function_3b0658(request);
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
	if (time != 0)
		*time = request->time;
	request->flags &= ~0x200000;
	return request->result;
}

HRESULT c_client::function_3b9dff(s_request *request)
{
	HRESULT result = function_3b065b(request->stream.block);
	if (result == 0)
		return 0;
	if (SUCCEEDED(result))
	{
		function_3c2507(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
		result = function_3c248a(&request->receive, 1);
	}
	if (FAILED(result))
	{
		request->result = result;
		request->state = 9;
		return result;
	}
	request->flags |= 0x20000000;
	request->state = 4;
	return 0;
}

HRESULT c_client::function_3b9e65(s_request *request)
{
	dword size;
	dword sent;
	HRESULT result = function_3b065b(&request->receive);
	if (result == 0)
		return 0;
	if (FAILED(result))
		goto failed;
	result = function_3c2282(&request->receive, &size, 0, 0);
	if (FAILED(result))
		goto failed;
	sent = size;
	if (request->flags & 2)
	{
		sent -= request->head;
		request->head = 0;
		request->flags &= ~2;
	}
	request->sent += sent;
	result = (this->*request->stream.more)(request);
	if (FAILED(result))
		goto failed;
	if (result == 0)
	{
		if ((request->flags & 0x100000) || !request->address.secure)
			function_3cd19e(request->receive.socket, 1);
		request->data.data = request->buffer;
		request->data.length = request->buffer_size;
		function_3c2507(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
		result = function_3c248a(&request->receive, 0);
		if (FAILED(result))
			goto failed;
		request->flags |= 0x20000000;
		request->done = 0;
		if (request->flags & 0x800000)
			request->total = request->buffer_size;
		else
			request->total = 0;
		request->used = 0;
		request->head = 1;
		request->state = request->flags & 0x400000 ? 6 : 5;
	}
	else if (size < request->data.length)
	{
		request->data.data += size;
		request->data.length -= size;
		function_3c2507(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
		result = function_3c248a(&request->receive, 1);
		if (FAILED(result))
			goto failed;
		request->flags |= 0x20000000;
	}
	else
	{
		request->data.data = request->buffer;
		request->data.length = 0;
		s_stream *stream = &request->stream;
		if (stream->notify != 0)
		{
			result = (this->*stream->notify)(1, request, stream->block);
			if (FAILED(result))
				goto failed;
		}
		request->state = 3;
	}
	return 0;
failed:
	request->result = result;
	request->state = 9;
	return result;
}

HRESULT c_client::function_3ba024(s_request *request)
{
	dword size;
	dword body;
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
			result = (this->*request->stream.received)(request);
			if (FAILED(result))
				goto failed;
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
	if (!(request->head & 3) && (request->done >= request->total || (dword)request->done >= request->buffer_size))
	{
		function_3cd19e(request->receive.socket, 2);
		if (request->stream.after != 0)
		{
			if (request->stream.notify != 0)
			{
				result = (this->*request->stream.notify)(2, request, request->stream.after);
				if (FAILED(result))
					goto failed;
			}
			request->state = 8;
		}
		else
			request->state = 9;
	}
	else
	{
		request->data.data = request->buffer + request->used;
		request->data.length = request->buffer_size - request->used;
		function_3c2507(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
		result = function_3c248a(&request->receive, 0);
		if (FAILED(result))
			goto failed;
		request->flags |= 0x20000000;
	}
	return 0;
failed:
	request->result = result;
	request->state = 9;
	return result;
}

HRESULT c_client::function_3ba1c7(s_request *request)
{
	dword size;
	dword body;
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
			result = (this->*request->stream.received)(request);
			if (FAILED(result))
				goto failed;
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
	if (!(request->head & 3) && (request->done >= request->total || (dword)request->done >= request->buffer_size))
	{
		if (request->done >= request->total)
			function_3cd19e(request->receive.socket, 2);
		request->flags |= 0x200000;
		request->state = 7;
		return 0x15fffd;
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
	request->state = 9;
	return result;
}

HRESULT c_client::function_3ba360(s_request *request)
{
	HRESULT result = 0;
	if (!(request->flags & 0x200000))
	{
		request->used = 0;
		if (request->done < request->total)
		{
			request->data.data = request->buffer;
			request->data.length = request->buffer_size;
			function_3c2507(request->receive.socket, &request->data, 1, 0, request->event, &request->receive);
			result = function_3c248a(&request->receive, 0);
			if (FAILED(result))
			{
				request->result = result;
				request->state = 9;
			}
			else
			{
				request->flags |= 0x20000000;
				request->state = 6;
			}
		}
		else
			request->state = 9;
	}
	return result;
}

HRESULT c_client::function_3ba3f3(const char *path, const char *headers, dword headers_size, s_request *request)
{
	return function_3b99e0(path, headers, headers_size, 0, 0, request);
}

HRESULT c_client::function_3ba40f(dword service, long field_4, const char *path, byte *reply, dword reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, s_request *request, s_options *options, s_task *before)
{
	HRESULT result;
	function_3b064a(&request->wait);
	request->wait.event = event;
	request->wait.run = &c_client::function_3b9be5;
	request->wait.state = 0;
	s_stream *stream = &request->stream;
	stream->more = &c_client::function_3b9b4f;
	stream->received = &c_client::function_3b9b7b;
	stream->notify = &c_client::function_3b9b80;
	stream->close = 0;
	stream->before = before;
	stream->block = &request->wait;
	stream->after = 0;
	function_3b064a(request);
	request->event = event;
	request->result = 0;
	request->final = 0;
	if (options != 0 && options->address.id != 0)
		request->address = options->address;
	else
	{
		result = function_3a38b7(service, &request->address);
		if (FAILED(result))
			return result;
	}
	if (options != 0)
		request->flags = options->flags;
	request->buffer = reply;
	request->buffer_size = reply_size;
	request->timeout = timeout;
	request->sent = 0;
	request->used = 0;
	request->field_24 = field_4;
	result = function_3c164b(service, field_4, request, headers_size + body_size, &request->delay, &request->field_2c);
	if (FAILED(result))
		return result;
	request->flags |= 0x10000;
	if (request->delay > request->timeout)
		request->delay = request->timeout;
	request->transfer.body = body;
	request->transfer.body_size = body_size;
	request->size = body_size;
	return function_3ba3f3(path, headers, headers_size, request);
}

HRESULT c_client::function_3ba54a(dword service, long field_4, const char *path, byte *reply, dword *reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, long pool, s_request **out)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result;
	dword size = *reply_size;
	s_request *request = (s_request *)(pool != 0 ? function_3c20e5(sizeof(s_request) + (reply != 0 ? 0 : size), 0x2022) : function_3c209b(sizeof(s_request) + (reply != 0 ? 0 : size), 0x2022));
	if (request == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	memset(request, 0, sizeof(*request));
	request->pooled = pool;
	result = function_3ba40f(service, field_4, path, reply != 0 ? reply : (byte *)(request + 1), size, headers, headers_size, body, body_size, timeout, event, request, 0, 0);
	if (FAILED(result))
	{
		if (result == 0x8007007a)
			*reply_size = request->data.length;
		if (pool != 0)
			function_3c210d(0);
		else
			function_3c20d7(request);
	}
	else
		*out = request;
done:
	return result;
}

HRESULT c_client::function_3ba635(long what, s_request *request, s_task *)
{
	HRESULT result = 0;
	if (what == 1)
	{
		dword offset = (request->data.length + 3) & ~3;
		function_3c21f5(request->transfer.file, request->buffer + offset, (request->buffer_size - offset) & ~0x1ff, request->done, request->event, &request->transfer);
		result = function_3c2195(&request->transfer, 1);
		if (SUCCEEDED(result))
			request->wait.state = 0;
	}
	return result;
}
