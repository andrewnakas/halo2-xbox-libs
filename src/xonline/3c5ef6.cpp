// Online library: the steps of the search for a home gateway, the frame of the simple service tasks, requests by datagram, and
// reading files from the storage server (as an installation, or into memory).
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

typedef unsigned short wchar;

#pragma pack(push, 4)
struct s_time { dword low, high; };
struct s_file_attributes { dword attributes; s_time created; s_time accessed; s_time written; dword size_high; dword size; };

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int strlen(const char *);
	char *strcpy(char *, const char *);
	char *strcat(char *, const char *);
	unsigned int __cdecl wcslen(const wchar *);
	dword __stdcall GetLastError();
	void *__stdcall CreateEventA(void *, int, int, const char *);
	int __stdcall CloseHandle(void *);
	int __stdcall DeleteFileA(const char *);
	int __stdcall GetFileAttributesExA(const char *, int, s_file_attributes *);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, long *);
	void *__stdcall XLoadContentSignaturesEx(dword flags, const char *path);
	int __stdcall XCloseContentSignatures(void *);
}

struct __single_inheritance c_client;
struct s_task;
struct s_request;
struct s_gateway;
struct s_service_task;
struct s_datagram;
struct s_wait;
struct s_range;
struct s_install;

typedef HRESULT (c_client::*task_step)(s_task *);
typedef HRESULT (c_client::*request_step)(s_request *);
typedef HRESULT (c_client::*service_step)(s_service_task *);

union s_large { struct { dword low, high; }; qword value; };
struct s_buffer { dword length; const void *data; };
struct s_timer { dword unknown_00[5]; };
struct s_sha { dword state[0x74 / 4]; };
struct s_overlapped { dword unknown_00[4]; void *event; };

struct s_address { dword id; dword address; word port; };
struct s_options { dword flags; s_address address; };
struct s_socket_address { word family; word port; dword address; byte unknown_08[8]; };

struct s_receive                  // 0x38 bytes: an asynchronous transfer on a socket
{
	byte unknown_00[0x24];
	s_overlapped overlapped;      // 0x24
};

struct s_stream                   // who is told about the parts of an answer
{
	void *field_0;
	void (*received)();           // 0x4
	void (*notify)();             // 0x8
	void (*close)();              // 0xc
	void *before;                 // 0x10
	void *block;                  // 0x14
	void *after;                  // 0x18
	void *field_1c;
	void *field_20;
};

struct s_request                  // 0x150 bytes: a web request
{
	void *run;                    // 0x0
	void *cleanup;                // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT final;                // 0x10
	dword state;                  // 0x14
	dword flags;                  // 0x18
	dword timeout;                // 0x1c
	dword started;                // 0x20
	long method;                  // 0x24
	dword delay;                  // 0x28
	dword number;                 // 0x2c
	s_address address;            // 0x30
	byte unknown_3c[0xb0 - 0x3c];
	const void *buffer;           // 0xb0
	dword buffer_size;            // 0xb4
	dword status;                 // 0xb8
	byte unknown_bc[0xd0 - 0xbc];
	qword total;                  // 0xd0
	qword done;                   // 0xd8
	byte unknown_e0[0xf0 - 0xe0];
	dword used;                   // 0xf0
	dword head;                   // 0xf4
	byte *reply;                  // 0xf8
	dword reply_used;             // 0xfc
	dword reply_size;             // 0x100
	s_stream stream;              // 0x104
	byte unknown_128[0x140 - 0x128];
	byte wait[0x10];              // 0x140
};

struct s_gateway                  // 0x38f4 bytes: the task that opens a port of the gateway
{
	HRESULT (c_client::*run)(s_gateway *);
	void (c_client::*cleanup)(s_gateway *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10
	dword tries;                  // 0x14
	dword started;                // 0x18
	dword deadline;               // 0x1c
	s_timer timer;                // 0x20
	long socket;                  // 0x34
	union { dword address; byte address_bytes[4]; };   // 0x38
	word port;                    // 0x3c
	word outer_port;              // 0x3e
	word location_port;           // 0x40
	word control_port;            // 0x42
	s_overlapped overlapped;      // 0x44
	s_buffer data;                // 0x58
	s_receive receive;            // 0x60
	s_request request;            // 0x98
	long dialup;                  // 0x1e8
	char location[0x80];          // 0x1ec
	char control[0x80];           // 0x26c
	dword body_size;              // 0x2ec
	char body[0x600];             // 0x2f0
	dword received;               // 0x8f0
	char buffer[0x3000];          // 0x8f4
};

struct s_logon
{
	byte unknown_00[0x30];
	dword unknown_flags : 5;      // 0x30
	dword gateway_state : 2;      // 1 searching, 2 open, 3 failed
	dword more_flags : 25;
};

struct s_service_name { dword service; dword method; const char *path; const char *headers; dword headers_size; };

struct s_service_task             // 0x19c bytes: one request with a fixed address and body
{
	service_step run;
	service_step cleanup;
	void *event;                  // 0x8
	byte unknown_0c[4];
	s_request request;            // 0x10
	s_service_name *service;      // 0x160
	dword state;                  // 0x164
	HRESULT result;               // 0x168
	const void *body;             // 0x16c
	dword body_size;              // 0x170
	void *reply;                  // 0x174
	dword reply_size;             // 0x178
	s_task *before;               // 0x17c
	dword tag;                    // 0x180
	service_step steps[5];        // 0x184: in place of the usual ones
	void (c_client::*close)(s_service_task *);   // 0x198
};

struct s_datagram                 // 0xbc bytes: a request in one packet, repeated until the answer comes
{
	dword state;
	void *own_event;              // 0x4
	long socket;                  // 0x8
	s_buffer body;                // 0xc
	s_receive send;               // 0x14
	s_buffer reply;               // 0x4c
	s_receive receive;            // 0x54
	union { long tries; HRESULT result; };       // 0x8c
	union { dword timeout; dword size; };        // 0x90
	dword time;                   // 0x94
	s_timer timer;                // 0x98
	dword service;                // 0xac
	dword method;                 // 0xb0
	dword number;                 // 0xb4
	long raw;                     // 0xb8: the answer has no head
};

struct s_wait                     // the task that an installation waits for before it starts
{
	HRESULT (c_client::*run)(s_wait *);
	void *cleanup;
	void *event;                  // 0x8
	long kind;                    // 0xc
};

struct s_range                    // 0x34 bytes: puts together the request for a file
{
	HRESULT (c_client::*run)(s_range *);
	void (c_client::*cleanup)(s_range *);
	void *event;                  // 0x8
	void *name_task;              // 0xc
	void *rights_task;            // 0x10
	void *request;                // 0x14
	dword user;                   // 0x18
	const char *url;              // 0x1c
	char *body;                   // 0x20
	dword size;                   // 0x24
	dword space;                  // 0x28
};

struct s_names
{
	char name[0x100];
	char path[0x200];             // 0x100
	s_range range;                // 0x300
};

struct s_file_range : s_range     // with the place that the file goes to
{
	void *out;                    // 0x2c
	dword out_size;               // 0x30
	char buffer[4];               // 0x34: the answer, then the body of the request
};

struct s_file_task                // reading a file into memory
{
	s_request request;
	s_file_range range;           // 0x150
};

struct s_check { byte digest[0x14]; byte signature[0x64]; };

struct s_content_head { byte data[0x60]; };    // of the content's signature

struct s_install                  // 0x29fc0 bytes, here with the two tasks behind it: 0x2a2fc
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword field_10;
	byte unknown_14[6];
	byte flags_1a;                // 0x1a
	byte unknown_1b[0x30 - 0x1b];
	s_address address;            // 0x30
	byte unknown_3c[0xf8 - 0x3c];
	byte *notes;                  // 0xf8
	dword notes_size;             // 0xfc
	dword notes_total;            // 0x100
	byte unknown_104[0x118 - 0x104];
	void (c_client::*close)(s_install *);        // 0x118
	byte unknown_11c[0x140 - 0x11c];
	s_request request;            // 0x140
	byte unknown_290[0x2a0 - 0x290];
	int64 name;                   // 0x2a0: address of the name
	byte unknown_2a8[0x5f4 - 0x2a8];
	const char *path;             // 0x5f4
	byte unknown_5f8[0x608 - 0x5f8];
	s_content_head head;          // 0x608
	byte unknown_668[0x19c9c - 0x668];
	char output[0x8200];          // 0x19c9c
	s_check check;                // 0x21e9c
	byte check_reply[0x29fb0 - 0x21f14];   // 0x21f14
	s_range *upload;              // 0x29fb0
	byte unknown_29fb4[0xc];
	s_wait wait;                  // 0x29fc0
	s_names names;                // 0x29fd0
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_file_head                // 0x94 bytes: in front of a file
{
	byte unknown_00[8];
	s_time created;               // 0x8
	byte unknown_10[9];
	byte flag_19;                 // 0x19
	long kind;                    // 0x1a
	byte unknown_1e[0x86 - 0x1e];
	s_time written;               // 0x86
	byte unknown_8e[6];
};
#pragma pack(pop)

struct c_client
{
	byte unknown_0000[0xc4];
	s_logon *current;             // 0xc4
	byte unknown_00c8[0x1850 - 0xc8];
	dword field_1850;             // 0x1850

	HRESULT function_3c5ef6(s_gateway *task);
	HRESULT function_3c6472(dword address, word port, void *event, s_gateway *task);
	void function_3c64d5(s_service_task *task, HRESULT number);
	HRESULT function_3c64e3(s_service_task *task);
	void function_3c65ae(s_service_task *task);
	HRESULT function_3c65f4(s_datagram *task, const void **data, dword *size);
	void function_3c661e(s_service_task *task, s_service_name *service, void *event);
	HRESULT function_3c6669(dword method, const void *body, dword size, void *reply, dword reply_size, long tries, dword timeout, void *event, s_datagram *task, const s_options *address, long *shared_socket);
	void function_3c6891(s_datagram *task, long close);
	HRESULT function_3c690d(s_datagram *task);
	HRESULT function_3c6ae3(s_wait *task);
	void function_3c6b0b(s_install *task);
	void function_3c6b10(s_range *task);
	HRESULT function_3c6b41(s_request *request);
	HRESULT function_3c6c13(long kind, dword user, const wchar *name, const char *folder, dword, void *event, s_install **out);
	HRESULT function_3c6f4d(long kind, dword user, const wchar *name, void *buffer, dword size, dword flags, void *event, s_file_task **out);
	HRESULT function_3c70c5(s_file_task *task, void **data, dword *size, dword *total, s_time *created, s_time *written);
	HRESULT function_3c71b6(s_install *task, const byte *data);

	HRESULT function_3a38b7(dword service, s_address *address);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b1165(const void *head);
	void function_3b201f(s_install *task);
	HRESULT function_3b2e89(s_install *task, dword a, dword b, dword c, dword d, dword e, dword flags, dword timeout, s_wait *wait, dword h, void *event);
	HRESULT function_3b91a8(const char *path, const char *headers, dword headers_size, const void *body, dword size, long, qword position, s_install *request);
	HRESULT function_3b9856(const char *path, const char *headers, dword headers_size, long, qword position, s_request *request);
	HRESULT function_3b9d63(s_request *request, void **data, dword *size, s_large *done, qword *total, dword *status, qword *time);
	HRESULT function_3ba40f(dword service, long, const char *path, void *reply, dword reply_size, const char *headers, dword headers_size, const void *body, dword body_size, dword timeout, void *event, s_request *request, s_options *options, s_task *before);
	HRESULT function_3c164b(dword service, dword method, s_request *request, qword size, dword *delay, dword *number);
	void function_3c1756(dword service, dword method, dword number, s_request *request, long started);
	HRESULT function_3c1b68(void *request, dword size, long *body);
	HRESULT function_3c1ec3(const s_address *address, s_socket_address *out);
	void function_3c1f83(s_request *request);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c20d7(void *);
	HRESULT function_3c2282(s_receive *receive, dword *size, dword *flags, s_buffer **buffers);
	HRESULT function_3c248a(s_receive *receive, long send);
	void function_3c2507(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_receive *receive);
	HRESULT function_3c558b(s_gateway *task);
	HRESULT function_3c568b(s_gateway *task);
	void function_3c583a(s_gateway *task, word port);
	void function_3c58af(s_gateway *task);
	void function_3c5c99(s_gateway *task);
	HRESULT function_3c5d34(s_gateway *task);
	HRESULT function_3c5e55(s_gateway *task, dword status);
	HRESULT function_3c7394(long kind, long, dword user, const char *name, long, long, dword, dword, s_time *time, const byte *hash, char *out, dword *size);
	HRESULT function_3c75b1(long kind, const char *name, char *out, dword *size);
	HRESULT function_3c77a3(s_range *task);
	void function_3c791a(s_file_task *task);
	HRESULT function_3c7955(long kind, dword user, char *out, dword *size, void *event, void **task);
	HRESULT function_3c7b28(long kind, dword user, s_file_task *task, const wchar *name, char *file, dword file_size, dword space, dword head_size, const char *url, void *body, dword body_size, const void *data, dword size, dword flags, dword timeout, void *event, s_range *range, HRESULT (c_client::*)(s_range *), void (c_client::*)(s_file_task *), HRESULT (c_client::*)(s_request *));
	HRESULT function_3c8ab3(const wchar *name, long, long, void *event, void **task);
	void function_3cf990(s_timer *timer, void *event, dword milliseconds);

	__forceinline HRESULT start_request(s_service_task *task, s_service_name *service, s_task *before)
	{
		return function_3ba40f(service->service, task->request.method, service->path, task->reply, task->reply_size, service->headers, service->headers_size, task->body, task->body_size, 180000, task->event, &task->request, 0, before);
	}
};

int __cdecl function_3c1133(char *out, dword size, const char *format, ...);
void __stdcall function_2d61cb(void *event);
void __stdcall function_2d6f84(s_sha *sha, void *hash);
void __stdcall function_2d6f8a(s_sha *sha, const void *data, dword size);
void __stdcall function_2d6f90(s_sha *sha);
dword __stdcall function_3314b0();
void function_3b9328();
void function_3b9377();
void function_3b9b7b();
HRESULT __stdcall function_3c7640(dword count, long);
long __stdcall function_3cd188(long family, long type, long protocol);
long __stdcall function_3cd193(long socket);
long __stdcall function_3cd1b4(long socket, long level, long option, const void *value, long size);
long __stdcall function_3cd1dd(long socket, const s_socket_address *address, long size);
long __stdcall function_3cd206(long socket);
dword __stdcall function_3cd718();

extern const char *data_466d48, *data_466d4c;

#define LAST_ERROR() HRESULT_FROM_WIN32(GetLastError())
#define BAD_ANSWER 0x80151918
#define NO_NETWORK 0x80151919
#define REFUSED 0x8015191a
#define DONE 0x1500f0

__forceinline HRESULT socket_error()
{
	dword error = function_3cd718();
	return HRESULT_FROM_WIN32(error);
}

// sends the text that asks for the port
__forceinline HRESULT ask_for_port(c_client *client, s_gateway *task)
{
	char text[0x100];
	s_options options;
	memset(&options, 0, sizeof(options));
	options.flags = 0x58900000;
	options.address.id = 0xffffffff;
	options.address.address = task->address;
	options.address.port = task->control_port;
	memset(&task->request, 0, sizeof(task->request));
	int length = function_3c1133(text, sizeof(text), "HOST: %u.%u.%u.%u:%u\r\n%s", task->address_bytes[0], task->address_bytes[1], task->address_bytes[2], task->address_bytes[3], task->control_port, task->dialup != 0 ? data_466d4c : data_466d48);
	return client->function_3ba40f(-1, -1, task->control, task->buffer, sizeof(task->buffer), text, length, task->body, task->body_size, 5000, task->event, &task->request, &options, 0);
}

HRESULT c_client::function_3c5ef6(s_gateway *task)
{
	HRESULT result;
	dword size;
	s_large done;
	qword total;
	dword status;
	switch (task->state)
	{
	case 0:
		task->socket = function_3cd188(2, 2, 0);
		if (task->socket == -1)
		{
			task->result = NO_NETWORK;
			break;
		}
		function_3cd1b4(task->socket, 0xffff, 0x4001, this, 4);
		task->data.length = sizeof(task->buffer);
		task->data.data = task->buffer;
		function_3c2507(task->socket, &task->data, 1, 0, task->event, &task->receive);
		result = function_3c558b(task);
		if (FAILED(result))
		{
			task->result = result;
			break;
		}
		if (FAILED(function_3c248a(&task->receive, 0)))
		{
			task->result = NO_NETWORK;
			goto done;
		}
		task->state = 1;
	case 1:
		result = function_3b065b(&task->receive);
		if (result == DONE)
		{
			task->received = 0;
			function_3c2282(&task->receive, &task->received, 0, 0);
			size = task->received;
			result = BAD_ANSWER;
			if (size < sizeof(task->buffer))
			{
				task->buffer[size] = 0;
				result = function_3c568b(task);
			}
			if (result == BAD_ANSWER)
			{
				if (SUCCEEDED(function_3c248a(&task->receive, 0)))
					break;
				task->result = NO_NETWORK;
				goto done;
			}
			if (FAILED(result))
			{
				task->result = result;
				break;
			}
			{
				char text[0x80];
				s_request *request = &task->request;
				memset(request, 0, sizeof(*request));
				int length = function_3c1133(text, sizeof(text), "HOST: %u.%u.%u.%u:%u\r\nACCEPT-LANGUAGE: en\r\n", task->address_bytes[0], task->address_bytes[1], task->address_bytes[2], task->address_bytes[3], task->location_port);
				request->buffer = task->buffer;
				request->buffer_size = sizeof(task->buffer);
				function_3b064a(request);
				request->event = task->event;
				request->address.id = 0xffffffff;
				request->result = 0;
				request->final = 0;
				request->address.address = task->address;
				request->address.port = task->location_port;
				request->method = -1;
				request->delay = 0;
				request->flags = 0x43900000;
				request->timeout = 5000;
				s_stream *stream = &request->stream;
				stream->block = 0;
				stream->before = 0;
				stream->after = 0;
				stream->field_1c = 0;
				stream->field_20 = 0;
				stream->received = function_3b9328;
				stream->notify = function_3b9b7b;
				stream->close = function_3b9377;
				s_large position;
				position.low = 0;
				position.high = 0;
				if (FAILED(function_3b9856(task->location, text, length, 0, position.value, request)))
				{
bad:
					task->result = BAD_ANSWER;
					break;
				}
			}
			task->state = 2;
		}
		else if (FAILED(result))
			task->result = NO_NETWORK;
		else if (function_3314b0() >= task->deadline)
		{
			task->tries++;
			if (task->tries >= 6)
			{
				task->result = 0x80151917;
				break;
			}
			result = function_3c558b(task);
			if (FAILED(result))
				task->result = result;
		}
		break;
	case 2:
		result = function_3b065b(&task->request);
		if (result == DONE)
		{
			result = function_3b9d63(&task->request, 0, 0, &done, &total, &status, 0);
			function_3c1f83(&task->request);
			if (FAILED(result))
			goto bad;
			size = done.low;
			task->received = size;
			if (size >= sizeof(task->buffer))
			goto bad;
			task->buffer[size] = 0;
			if (status != 200)
			goto bad;
			if (FAILED(function_3c5d34(task)))
			goto bad;
			task->tries = 0;
			function_3c583a(task, task->outer_port);
			if (FAILED(ask_for_port(this, task)))
			goto bad;
			task->state = 3;
		}
		else if (FAILED(result))
		{
			function_3c1f83(&task->request);
			task->result = NO_NETWORK;
			goto done;
		}
		break;
	case 3:
		result = function_3b065b(&task->request);
		if (result == DONE || FAILED(result))
		{
			done.low = 0;
			function_3b9d63(&task->request, 0, 0, &done, &total, &status, 0);
			function_3c1f83(&task->request);
			size = done.low;
			task->received = size;
			if (size == 0 || size >= sizeof(task->buffer))
			goto bad;
			task->buffer[size] = 0;
			result = function_3c5e55(task, status);
			if (result == REFUSED)
			{
				task->tries++;
				if (task->tries > 5)
				goto bad;
				function_3c5c99(task);
				function_3c583a(task, task->outer_port);
				if (SUCCEEDED(ask_for_port(this, task)))
					break;
				goto bad;
			}
			else if (FAILED(result))
				goto bad;
			else
			{
				task->result = DONE;
				task->state = 99;
			}
		}
		break;
	}
done:
	if (task->result != 0)
	{
		if (task->result == DONE)
			current->gateway_state = 2;
		else
			current->gateway_state = 3;
		task->state = 99;
	}
	return task->result;
}

HRESULT c_client::function_3c6472(dword address, word port, void *event, s_gateway *task)
{
	function_3b064a(task);
	task->event = event;
	task->address = address;
	task->run = &c_client::function_3c5ef6;
	task->cleanup = &c_client::function_3c58af;
	task->port = port;
	task->outer_port = port;
	task->started = function_3314b0();
	task->result = 0;
	current->gateway_state = 1;
	function_3c5ef6(task);
	return 0;
}

void c_client::function_3c64d5(s_service_task *task, HRESULT number)
{
	task->request.method = number;
}

HRESULT c_client::function_3c64e3(s_service_task *task)
{
	HRESULT result = 0;
	service_step step = task->steps[task->state];
	if (step != 0)
		result = (this->*step)(task);
	else
	{
		switch (task->state)
		{
		case 0:
			result = start_request(task, task->service, task->before);
			if (result == 0)
				result = 0;
			task->state = 1;
			break;
		case 1:
			result = function_3b065b(&task->request);
			if (result == 0)
				break;
			task->state = 2;
			if (FAILED(result))
				break;
			result = 0;
			break;
		case 2:
			task->state = 3;
		case 3:
			result = task->result;
			if (SUCCEEDED(result))
				result = DONE;
			break;
		}
	}
	task->result = result;
	return result;
}

void c_client::function_3c65ae(s_service_task *task)
{
	if (task != 0)
	{
		dword tag = task->tag;
		function_3c1f83(&task->request);
		if (task->close != 0)
			(this->*task->close)(task);
		if (tag != 0)
			function_3c20d2(task, tag);
		else
			function_3c20d7(task);
	}
}

HRESULT c_client::function_3c65f4(s_datagram *task, const void **data, dword *size)
{
	if (data != 0)
		*data = task->reply.data;
	if (size != 0)
		*size = task->size;
	return task->result;
}

void c_client::function_3c661e(s_service_task *task, s_service_name *service, void *event)
{
	function_3b064a(task);
	task->state = 0;
	task->before = 0;
	task->run = &c_client::function_3c64e3;
	task->cleanup = (service_step)&c_client::function_3c65ae;
	task->event = event;
	task->service = service;
	task->request.method = service->method;
	if (event != 0)
		function_2d61cb(event);
}

HRESULT c_client::function_3c6669(dword method, const void *body, dword size, void *reply, dword reply_size, long tries, dword timeout, void *event, s_datagram *task, const s_options *address, long *shared_socket)
{
	HRESULT result;
	void *own_event = 0;
	s_socket_address target;
	long socket;
	dword delay;
	task->body.length = size;
	task->body.data = body;
	task->reply.length = reply_size;
	task->reply.data = reply;
	task->tries = tries;
	task->timeout = timeout;
	function_3c1ec3(&address->address, &target);
	if (event == 0)
	{
		own_event = CreateEventA(0, 0, 0, 0);
		if (own_event == 0)
		{
			result = LAST_ERROR();
			goto done;
		}
		event = own_event;
	}
	if (shared_socket != 0 && *shared_socket != -1)
		socket = *shared_socket;
	else
	{
		long made = function_3cd188(2, 2, 17);
		socket = made;
		if (made == -1)
			{ result = socket_error(); goto failed; }
		if (address->flags & 0x40000000)
			function_3cd1b4(socket, 0xffff, 0x4001, this, 4);
		if (shared_socket != 0)
			*shared_socket = socket;
	}
	if (function_3cd1dd(socket, &target, sizeof(target)) != 0)
		{ result = socket_error(); goto failed; }
	function_3c2507(socket, &task->reply, 1, 0, event, &task->receive);
	function_3c2507(socket, &task->body, 1, 0, event, &task->send);
	result = function_3c248a(&task->receive, 0);
	if (FAILED(result))
		goto failed;
	task->service = address->address.id;
	task->method = method;
	result = function_3c164b(task->service, method, 0, size, &delay, &task->number);
	if (FAILED(result))
		goto failed;
	if (delay > 0)
	{
		task->time = function_3314b0() + delay;
		task->state = 1;
	}
	else
	{
		task->time = function_3314b0();
		result = function_3c248a(&task->send, 1);
		if (FAILED(result))
			goto failed;
		task->state = 2;
		delay = task->timeout;
	}
	task->socket = socket;
	task->own_event = own_event;
	function_3cf990(&task->timer, task->send.overlapped.event, delay);
	return 0;
failed:
	if (socket != -1 && shared_socket == 0)
		function_3cd193(socket);
done:
	if (own_event != 0)
		CloseHandle(own_event);
	return result;
}

void c_client::function_3c6891(s_datagram *task, long close)
{
	if (task->state != 0)
	{
		function_3c1756(task->service, task->method, task->number, 0, (long)task->state > 1);
		if (task->own_event != 0)
		{
			CloseHandle(task->own_event);
			task->own_event = 0;
		}
		function_3cf990(&task->timer, 0, 0xffffffff);
		task->state = 0;
	}
	if (task->socket != -1)
	{
		if (close)
		{
			function_3cd193(task->socket);
			task->socket = -1;
		}
		else
			function_3cd206(task->socket);
	}
}

HRESULT c_client::function_3c690d(s_datagram *task)
{
	HRESULT result;
	dword size = 0;
	switch (task->state)
	{
	case 1:
		if ((long)(function_3314b0() - task->time) <= 0)
			return 0;
		task->time = function_3314b0();
		result = function_3c248a(&task->send, 1);
		if (FAILED(result))
			break;
		function_3cf990(&task->timer, task->send.overlapped.event, task->timeout);
		task->state = 2;
		return 0;
	case 2:
		result = function_3b065b(&task->send);
		if (result != 0)
		{
			if (FAILED(result))
				break;
			task->state = 3;
		}
	case 3:
		result = function_3b065b(&task->receive);
		if (result != 0)
		{
			dword received;
			dword flags;
			s_buffer *buffers;
			if (FAILED(result))
				break;
			result = function_3c2282(&task->receive, &received, &flags, &buffers);
			if (FAILED(result))
				break;
			if (task->raw)
			{
				size = received;
				result = DONE;
			}
			else
			{
				byte space[0x140];
				long body;
				s_request *request = (s_request *)space;
				memset(space, 0, sizeof(space));
				request->buffer = buffers->data;
				request->address.id = task->service;
				request->method = task->method;
				request->head = 1;
				result = function_3c1b68(request, received, &body);
				if (FAILED(result))
					break;
				if (body == 0)
				{
					result = 0x8015000a;
					break;
				}
				size = request->used;
				result = request->final;
				if (FAILED(result))
					break;
				result = DONE;
			}
			break;
		}
		if (function_3314b0() - task->time > task->timeout)
		{
			if (task->tries == 0)
			{
				result = 0x8007274c;
				break;
			}
			task->tries--;
			task->time = function_3314b0();
			result = function_3c248a(&task->send, 1);
			if (FAILED(result))
				break;
			function_3cf990(&task->timer, task->send.overlapped.event, task->timeout);
			task->state = 2;
		}
		return 0;
	case 4:
		return task->result;
	default:
		return 0x80004005;
	}
	task->state = 4;
	task->result = result;
	task->size = size;
	return result;
}

HRESULT c_client::function_3c6ae3(s_wait *task)
{
	switch (task->kind)
	{
	case 1:
		HRESULT result = function_3c7640(20, 0);
		if (result == 1)
			return 0;
		if (FAILED(result))
			return result;
	}
	return DONE;
}

void c_client::function_3c6b0b(s_install *task)
{
	function_3b201f(task);
}

void c_client::function_3c6b10(s_range *task)
{
	if (task->name_task != 0)
	{
		function_3b0670(task->name_task);
		task->name_task = 0;
	}
	if (task->rights_task != 0)
	{
		function_3b0670(task->rights_task);
		task->rights_task = 0;
	}
}

HRESULT c_client::function_3c6b41(s_request *request)
{
	if (request->reply_used == 0 || request->reply_used != request->reply_size || ((s_file_head *)request->reply)->kind != 1)
		return 0x8015c00e;
	return 0;
}

// the time of a package that is on the disk already
void __stdcall function_3c6b6f(dword kind, const char *path, s_time *out)
{
	char copy[0x100];
	s_file_attributes attributes;
	if (kind >= 3 && kind <= 5)
	{
		dword length = strlen(path);
		if (length <= sizeof(copy))
		{
			strcpy(copy, path);
			if (length != 0 && copy[length - 1] == '\\')
				copy[length - 1] = 0;
			void *signatures = XLoadContentSignaturesEx(0, copy);
			if (signatures != 0)
			{
				XCloseContentSignatures(signatures);
				if (GetFileAttributesExA(copy, 0, &attributes))
				{
					*out = attributes.written;
					return;
				}
			}
		}
	}
	out->low = 0;
	out->high = 0;
}

HRESULT c_client::function_3c6c13(long kind, dword user, const wchar *name, const char *folder, dword, void *event, s_install **out)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result;
	dword length;
	dword space;
	s_time time;
	s_install *task = (s_install *)function_3c20a0(0x2a2fc, 0x204c);
	if (task == 0)
	{
		result = 0x8007000e;
		goto failed;
	}
	{
		s_wait *wait = &task->wait;
		function_3b064a(wait);
		wait->event = event;
		wait->run = &c_client::function_3c6ae3;
		wait->cleanup = 0;
		wait->kind = kind;
		result = function_3b2e89(task, 0, field_1850, 0, 0, 12, 0x1000000, 30000, wait, 0, event);
		if (FAILED(result))
			goto failed;
		task->close = &c_client::function_3c6b0b;
		result = function_3a38b7(15, &task->address);
		if (FAILED(result))
			goto failed;
		s_names *names = (s_names *)(wait + 1);
		s_range *range = &names->range;
		char *path = names->path;
		length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, names->name, sizeof(names->name), 0, 0);
		if (length == 0)
			goto bad_name;
		task->name = (long)names->name;
		if (folder != 0)
			length = strlen(folder);
		else
			length = 0;
		if (length >= sizeof(names->path))
		{
bad_name:
			result = 0x8015c008;
			goto failed;
		}
		if (folder != 0 && length != 0)
		{
			strcpy(path, folder);
			char *end = path + length;
			if (end[-1] != '\\')
				*(word *)end = '\\';
		}
		else
		{
			length = sizeof(names->path);
			result = function_3c75b1(kind, names->name, path, &length);
			if (FAILED(result))
				goto failed;
		}
		task->path = path;
		strcpy(task->output, path);
		strcat(task->output, "cache.xcd");
		DeleteFileA(task->output);
		function_3c6b6f(kind, path, &time);
		result = function_3c8ab3(name, 0, 1, event, &range->name_task);
		if (FAILED(result))
			goto failed;
		length = sizeof(task->output);
		char *output = task->output;
		result = function_3c7394(kind, 2, user, names->name, 0, 0, 0, 0, &time, 0, output, &length);
		if (FAILED(result))
			goto failed;
		space = sizeof(task->output) - length;
		if (SUCCEEDED(function_3c7955(kind, user, task->output + length, &space, event, &range->rights_task)))
			length += space;
		function_3b064a(range);
		space = sizeof(task->output) - length;
		range->event = event;
		range->user = user;
		range->body = output;
		range->run = &c_client::function_3c77a3;
		range->cleanup = &c_client::function_3c6b10;
		range->request = task;
		const char *url = "/stfd/readfile.ashx";
		range->url = url;
		range->size = length;
		range->space = space;
		task->upload = range;
		s_large position;
		position.low = 0;
		position.high = 0;
		result = function_3b91a8(url, 0, 0, output, length, 0, position.value, task);
		if (FAILED(result))
			goto failed;
		task->flags_1a |= 8;
		task->notes_size = 0;
		task->notes = (byte *)output;
		task->notes_total = sizeof(s_file_head);
		*out = task;
		goto done;
	}
failed:
	if (task->upload != 0)
		function_3b0670(task->upload);
	function_3c20d7(task);
done:
	return result;
}

HRESULT c_client::function_3c6f4d(long kind, dword user, const wchar *name, void *buffer, dword size, dword flags, void *event, s_file_task **out)
{
	long team = kind == 3;
	if (this == 0)
		return 0x80150005;
	HRESULT result;
	char text[0x100];
	dword length = size + 0x510;
	if (team)
		length += 0x54;
	s_file_task *task = (s_file_task *)function_3c20a0(length, 0x20a9);
	if (task == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	{
		s_file_range *range = &task->range;
		range->out = buffer;
		range->out_size = size;
		buffer = range->buffer;
		size += 0x1f4;
		char *body = (char *)buffer + size;
		result = function_3a38b7(15, &task->request.address);
		if (FAILED(result))
			goto failed;
		length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
		if (length == 0)
		{
			result = 0x8015c008;
			goto failed;
		}
		length = 0x198;
		result = function_3c7394(kind, 2, user, text, 0, 0, 0, 0, 0, 0, body, &length);
		if (FAILED(result))
			goto failed;
		dword space = 0x198;
		if (team)
			space += 0x54;
		result = function_3c7b28(kind, user, task, name, body, length, space, sizeof(s_file_head), "/stfd/readfile.ashx", buffer, size, 0, 0, flags, 60000, event, range, &c_client::function_3c77a3, &c_client::function_3c791a, &c_client::function_3c6b41);
		if (FAILED(result))
		{
failed:
			function_3c20d7(task);
		}
		else
			*out = task;
	}
done:
	return result;
}

HRESULT c_client::function_3c70c5(s_file_task *task, void **data, dword *size, dword *total, s_time *created, s_time *written)
{
	HRESULT result = 0;
	if (FAILED(task->request.result))
	{
		result = task->request.result;
		goto done;
	}
	if (task->request.reply_used >= task->request.reply_size)
	{
		s_file_head *head = (s_file_head *)task->request.reply;
		if (head->kind != 1)
		{
			result = 0x8015c00e;
			goto done;
		}
		if (created != 0)
			*created = head->created;
		if (written != 0)
			*written = head->written;
	}
	else
	{
		if (created != 0)
		{
			created->low = 0;
			created->high = 0;
		}
		if (written != 0)
		{
			written->low = 0;
			written->high = 0;
		}
	}
	dword whole = (dword)task->request.total;
	dword copied = (dword)task->request.done;
	if (copied > task->range.out_size)
		copied = task->range.out_size;
	memcpy(task->range.out, task->request.buffer, copied);
	if (data != 0)
		*data = task->range.out;
	if (size != 0)
		*size = copied;
	if (total != 0)
		*total = whole;
	result = whole > copied ? 0x8007007a : result;
done:
	return result;
}

HRESULT c_client::function_3c71b6(s_install *task, const byte *data)
{
	HRESULT result;
	s_sha sha;
	if (task->notes_size != 0 && task->notes != 0)
	{
		s_file_head *head = (s_file_head *)task->notes;
		if (task->notes_size != task->notes_total || head->kind != 0 || head->flag_19 != 0)
		{
			result = 0x8015c00e;
			goto done;
		}
	}
	{
		s_check *check = &task->check;
		function_2d6f90(&sha);
		function_2d6f8a(&sha, data, 0x7c);
		function_2d6f84(&sha, check->digest);
		memcpy(check->signature, data + 0x80, sizeof(check->signature));
	}
	result = function_3ba40f(12, 1, "/xsig/VerifySignature.ashx", task->check_reply, 0x817d, 0, 0, &task->check, sizeof(task->check), 10000, task->event, &task->request, 0, 0);
	if (FAILED(result))
		goto done;
	result = function_3b1165(&(task->head = *(const s_content_head *)data));
	if (FAILED(result))
		goto done;
	return 0;
done:
	return result;
}
