// Online library: the parts under the web requests. Text of the request head, the limits on how often a service is asked, taking
// a link apart, reading the head of an answer, the frame of a request task (steps, time-out, connecting, clean-up), memory, and
// asynchronous transfers of files and sockets.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	unsigned int strlen(const char *);
	long __cdecl atol(const char *);
	int64 __cdecl _atoi64(const char *);
	int __cdecl _strnicmp(const char *, const char *, unsigned int);
	int __cdecl _vsnprintf(char *, unsigned int, const char *, char *);
	unsigned long __cdecl _rotr(unsigned long, int);
	unsigned short __cdecl _byteswap_ushort(unsigned short);
	dword __stdcall GetLastError();
	int __stdcall CloseHandle(void *);
	void *__stdcall CreateEventA(void *, int, int, const char *);
	char *__stdcall lstrcpynA(char *, const char *, int);
}
#pragma intrinsic(_rotr, _byteswap_ushort)

#pragma pack(push, 4)
struct __single_inheritance c_client;
struct s_request;
struct s_task;

typedef HRESULT (c_client::*request_step)(s_request *);

struct s_time { dword low, high; };

struct s_date                     // the parts of a time, as the system calls give them
{
	word year;
	word month;                   // 0x2
	word weekday;                 // 0x4
	word day;                     // 0x6
	word hour;                    // 0x8
	word minute;                  // 0xa
	word second;                  // 0xc
	word milliseconds;            // 0xe
};

struct s_overlapped { dword internal, internal_high; dword offset; dword offset_high; void *event; };

struct s_task                     // the head of every task
{
	HRESULT (c_client::*run)(s_task *);
	void (c_client::*cleanup)(s_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
};

struct s_transfer                 // 0x34 bytes: an asynchronous read or write of a file
{
	HRESULT (c_client::*run)(s_transfer *);
	void (c_client::*cleanup)(s_transfer *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	void *data;                   // 0x10
	dword size;                   // 0x14
	dword done;                   // 0x18
	void *file;                   // 0x1c
	s_overlapped overlapped;      // 0x20
};

struct s_buffer { dword length; byte *data; };

struct s_receive                  // 0x38 bytes: the same for a socket: sending, receiving or connecting
{
	HRESULT (c_client::*run)(s_receive *);
	void (c_client::*cleanup)(s_receive *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	long socket;                  // 0x10
	s_buffer *buffers;            // 0x14
	dword count;                  // 0x18
	dword done;                   // 0x1c
	dword flags;                  // 0x20
	s_overlapped overlapped;      // 0x24
};

struct s_timer { dword unknown_00[5]; };

struct s_address { dword service; dword address; word port; };

struct s_socket_address           // as the socket functions want it
{
	word family;
	word port;                    // 0x2
	dword address;                // 0x4
	byte unknown_08[8];
};

struct s_request                  // 0x150 bytes
{
	request_step run;             // 0x0
	request_step cleanup;         // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT final;                // 0x10: an error that the head of the answer names; becomes the result at the end
	dword state;                  // 0x14
	dword flags;                  // 0x18
	dword timeout;                // 0x1c: milliseconds for each state; 0 = none
	dword started;                // 0x20: when the present state began
	dword method;                 // 0x24: of the service
	dword delay;                  // 0x28: milliseconds to wait before the start, so that the method is not called too often
	dword number;                 // 0x2c: which call of the method this is
	s_address address;            // 0x30
	s_transfer transfer;          // 0x3c
	s_receive receive;            // 0x70
	s_buffer data;                // 0xa8
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	dword status;                 // 0xb8: of HTTP
	s_time modified;              // 0xbc: Last-Modified
	s_time date;                  // 0xc4: Date
	byte unknown_cc[4];
	qword total;                  // 0xd0: bytes to receive
	qword done;                   // 0xd8
	qword sent;                   // 0xe0
	qword size;                   // 0xe8
	dword used;                   // 0xf0: bytes in the buffer
	dword head;                   // 0xf4: HEAD_...
	byte *reply;                  // 0xf8: takes the first bytes of the content, if REQUEST_FILLS_REPLY is set
	dword reply_used;             // 0xfc
	dword reply_size;             // 0x100
	byte unknown_104[0x110 - 0x104];
	request_step close;           // 0x110: is called at the end
	byte unknown_114[4];
	request_step download_close;       // 0x118: the same for REQUEST_IS_DOWNLOAD
	byte unknown_11c[0x128 - 0x11c];
	long pooled;                  // 0x128: from the heap of the client
	s_timer timer;                // 0x12c
};

struct s_call { dword time; dword delay; s_request *request; };   // when, how long it has to wait, and what to tell it

struct s_method                   // 0x6c bytes: how often one method of a service was called lately
{
	dword flags;                  // LIMIT_...
	dword delay;                  // 0x4: milliseconds between two calls; the server sets it
	dword count;                  // 0x8: all calls so far
	s_call calls[8];              // 0xc: the last ones, a ring
};

struct s_service { dword count; s_method *methods; };

struct s_version { word low; word high; };

struct s_socket_set { dword count; long sockets[64]; };
struct s_wait { long seconds; long microseconds; };

struct c_client
{
	byte unknown_00[0x98];
	void *heap;                   // 0x98

	HRESULT web_request_print_date(char *out, dword *size, const s_time *time);
	int web_request_read_date(const char *text, s_time *out);
	HRESULT web_request_print_get(dword service, const char *path, dword address, char *out, dword *size, const char *headers, dword headers_size, const s_time *time, qword offset, dword flags);
	HRESULT web_request_print_post(dword service, const char *path, dword address, char *out, dword *size, const char *headers, dword headers_size, qword content_size, dword flags);
	HRESULT web_request_begin_call(dword service, dword method, s_request *request, qword size, dword *delay, dword *number);
	void web_request_end_call(dword service, dword method, dword number, s_request *request, long started);
	HRESULT web_url_find_path(const char *url, dword length, const char **path, dword *path_length);
	HRESULT web_url_read_address(const char *url, dword length, dword *address, word *port);
	long web_request_read_line(char *line, s_request *request);
	HRESULT web_request_read_head(s_request *request, dword size, long *body);
	HRESULT web_request_make_event(s_request *request, void **event);
	HRESULT web_request_run_steps(s_request *request, const request_step *steps, dword count);
	HRESULT web_request_get_address(const s_address *address, s_socket_address *out);
	HRESULT web_request_connect(s_request *request);
	void web_request_shut_down(s_request *request);
	void web_request_free(s_request *request);
	void memory_free(void *, dword tag);
	void memory_free_untagged(void *);
	void heap_free(void *);
	HRESULT file_transfer_run(s_transfer *transfer);
	void file_transfer_free(s_transfer *transfer);
	HRESULT file_transfer_start(s_transfer *transfer, long read);
	void file_transfer_init(void *file, void *data, dword size, qword position, void *event, s_transfer *transfer);
	HRESULT file_transfer_get_result(s_transfer *transfer, dword *size, void **data);
	void socket_transfer_free(s_receive *receive);
	HRESULT socket_transfer_get_result(s_receive *receive, dword *size, dword *flags, s_buffer **buffers);
	HRESULT socket_connect_run(s_receive *receive);
	HRESULT socket_connect_start(const s_socket_address *address, s_receive *receive);
	void socket_connect_init(long socket, void *event, s_receive *receive);
	HRESULT socket_transfer_run(s_receive *receive);
	HRESULT socket_transfer_start(s_receive *receive, long send);
	void socket_transfer_init(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_receive *receive);

	void task_init(void *task);
	void web_request_forget_call(s_request *request);
	HRESULT hex_to_number(const char *text, dword length, qword *out);
	void function_3cf990(s_timer *timer, void *event, dword milliseconds);
};
#pragma pack(pop)

extern "C"
{
	int __stdcall FileTimeToSystemTime(const s_time *, s_date *);
	int __stdcall SystemTimeToFileTime(const s_date *, s_time *);
	int __stdcall ReadFile(void *, void *, dword, dword *, s_overlapped *);
	int __stdcall WriteFile(void *, const void *, dword, dword *, s_overlapped *);
	int __stdcall GetOverlappedResult(void *, s_overlapped *, dword *, int);
}

void *__stdcall function_012280(dword size, dword tag);
void __stdcall function_0122c0(void *memory, dword tag);
void __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();
long __cdecl function_32173b(const char *);
long __stdcall function_3cd188(long family, long type, long protocol);
long __stdcall function_3cd193(long socket);
long __stdcall function_3cd1a9(long socket, long command, dword *argument);
long __stdcall function_3cd1b4(long socket, long level, long option, const void *value, long size);
long __stdcall function_3cd1dd(long socket, const s_socket_address *address, long size);
long __stdcall function_3cd1e8(long, s_socket_set *read, s_socket_set *write, s_socket_set *failed, const s_wait *wait);
long __stdcall function_3cd1f7(long socket, s_overlapped *, dword *done, long wait, dword *flags);
long __stdcall function_3cd21c(long socket, s_buffer *, dword count, dword *done, dword *flags, s_overlapped *, void *);
long __stdcall function_3cd245(long socket, s_buffer *, dword count, dword *done, dword flags, s_overlapped *, void *);
dword __stdcall function_3cd718();

#define BUILD 5849                 // of the library
// Results; 0 = goes on
#define ONLINE_DONE 0x1500f0       // the task has ended well
#define ONLINE_TOO_OFTEN 0x80150011   // the time between two calls of the method is not over
#define ONLINE_REPLACED 0x80150012    // a later request has taken the place of this one
#define E_NOTIMPL 0x80004001
#define E_INVALID_DATA 0x8007000d
#define E_BAD_ADDRESS 0x80070035
#define E_BUFFER_TOO_SMALL 0x8007007a
#define E_SERVICE_ERROR 0x8007042a
#define E_TIMEOUT 0x800705b4
#define E_CONNECT_FAILED 0x80072741   // the socket error WSAEADDRNOTAVAIL
#define ERROR_IO_INCOMPLETE 996
#define ERROR_IO_PENDING 997
// Services by number
#define SERVICE_COUNT 21
#define NO_SERVICE 0xffffffff
#define PORT_ONLINE 3074
// Flags of a request
#define REQUEST_OWN_EVENT 1            // the event was made here
#define REQUEST_KEEPS_FILE 4           // the file is not closed at the end
#define REQUEST_COUNTED 0x10000        // stands in the list of calls of its method
#define REQUEST_REPLACED 0x20000       // a later call takes its place
#define REQUEST_FILLS_REPLY 0x80000    // the first bytes of the content go to a buffer of their own
#define REQUEST_SIZE_UNKNOWN 0x800000   // until the answer tells it
#define GET_WITHOUT_HOST 0x1000000
#define GET_WITHOUT_TYPE 0x2000000
#define GET_HTTP_1_0 0x4000000         // else 1.1
#define POST_HTTP_1_1 0x8000000        // else 1.0
#define POST_WITHOUT_TYPE 0x10000000
#define REQUEST_EVENT_COMES 0x20000000       // a transfer has just begun: do not call the task again at once
#define REQUEST_SOCKET_OPTION 0x40000000   // the socket gets option 0x4001
#define REQUEST_IS_DOWNLOAD 0x80000000         // the kind of request that 3b91a8 starts
// How far the answer is (head)
#define HEAD_READING 1                   // the lines of the head are being read
#define HEAD_REPLY 2                   // content goes to the reply
// Flags of a method: what happens to a call that comes too early
#define LIMIT_ADD 1                    // it waits, behind the wait of the last one
#define LIMIT_REFUSE 2
#define LIMIT_REPLACE 4                // it waits, and the last one is given up
#define LIMIT_FLAGS 0x1f
#define MAX_DELAY 3600000              // an hour
// Sockets
#define AF_INET 2
#define SOCK_STREAM 1
#define SOL_SOCKET 0xffff
#define SOCKET_OPTION_4001 0x4001      // the network takes it only from this library, which shows the client as the value
#define FIONBIO 0x8004667e
#define INVALID_SOCKET -1
#define SOCKET_ERROR -1
#define WSAEWOULDBLOCK 10035
#define NEVER 0xffffffff               // for a timer: stops it
// Tags of memory
#define TAG_ONLINE 0x21880000          // is added to each of the tags
#define TAG_TRANSFER 0x8002
#define TAG_SOCKET_TRANSFER 0x8003

extern const char g_online_month_names[13][4];      // months
extern const char g_online_day_names[7][4];       // days
extern const s_version g_online_service_versions[];      // of each service
extern s_service *const g_online_service_methods[SERVICE_COUNT];

__forceinline long set_blocking(long socket, long command, dword *argument)
{
	return function_3cd1a9(socket, command, argument);
}

__forceinline long connect_to(long socket, const s_socket_address *address, long size)
{
	return function_3cd1dd(socket, address, size);
}

__forceinline long get_result(long socket, s_overlapped *overlapped, dword *done, long wait, dword *flags)
{
	return function_3cd1f7(socket, overlapped, done, wait, flags);
}

__forceinline long send_buffers(long socket, s_buffer *buffers, dword count, dword *done, dword flags, s_overlapped *overlapped, void *routine)
{
	return function_3cd245(socket, buffers, count, done, flags, overlapped, routine);
}

__forceinline long receive_buffers(long socket, s_buffer *buffers, dword count, dword *done, dword *flags, s_overlapped *overlapped, void *routine)
{
	return function_3cd21c(socket, buffers, count, done, flags, overlapped, routine);
}

__forceinline void skip_blanks(char *&text)
{
	while (*text == ' ' || *text == '\t')
		text++;
}

// Writes text with a format; -1 if it does not fit.
// @retail 0x3c1133
int __cdecl online_print(char *out, dword size, const char *format, ...)
{
	if (size > 0)
	{
		int length = _vsnprintf(out, size, format, (char *)(&format + 1));
		if (length != size)
			return length;
	}
	return -1;
}

// A time as it stands in the head of a web request.
// @retail 0x3c115b
HRESULT c_client::web_request_print_date(char *out, dword *size, const s_time *time)
{
	s_date date;
	if (*size < 40)
	{
		*size = 40;
		return E_BUFFER_TOO_SMALL;
	}
	FileTimeToSystemTime(time, &date);
	int length = online_print(out, *size, "%s, %02d %s %4d %02d:%02d:%02d GMT", g_online_day_names[date.weekday], date.day, g_online_month_names[date.month], date.year, date.hour, date.minute, date.second);
	if (length < 0)
	{
		*size = 40;
		return E_BUFFER_TOO_SMALL;
	}
	*size = length;
	return 0;
}

// Reads such a time; true if it is right.
// @retail 0x3c11d3
int c_client::web_request_read_date(const char *text, s_time *out)
{
	char copy[32];
	s_date date;
	if (strlen(text) != 29)
		return 0;
	lstrcpynA(copy, text, 30);
	if (copy[3] != ',' || copy[4] != ' ' || copy[11] != ' ' || copy[16] != ' ' || copy[19] != ':' || copy[22] != ':' || copy[25] != ' ' || copy[26] != 'G' || copy[27] != 'M' || copy[28] != 'T')
		return 0;
	memset(&date, 0, sizeof(date));
	copy[7] = 0;
	copy[16] = 0;
	copy[19] = 0;
	copy[22] = 0;
	copy[25] = 0;
	word i;
	for (i = 0; i < 7; i++)
		if (memcmp(g_online_day_names[i], copy, 3) == 0)
			break;
	if (i == 7)
		return 0;
	date.weekday = i;
	date.day = (word)atol(copy + 5);
	if (date.day == 0)
		return 0;
	for (i = 1; i < 13; i++)
		if (memcmp(g_online_month_names[i], copy + 8, 3) == 0)
			break;
	if (i == 13)
		return 0;
	date.month = i;
	date.year = (word)atol(copy + 12);
	date.hour = (word)atol(copy + 17);
	date.minute = (word)atol(copy + 20);
	date.second = (word)atol(copy + 23);
	return SystemTimeToFileTime(&date, out) == 1;
}

// Writes the head of a GET. With a time it asks only for the bytes from an offset on, if the file has not changed since.
// @retail 0x3c133c
HRESULT c_client::web_request_print_get(dword service, const char *path, dword address, char *out, dword *size, const char *headers, dword headers_size, const s_time *time, qword offset, dword flags)
{
	char date[40];
	char range[12];
	dword date_size;
	int length = 0;
	HRESULT result;
	if (time != 0)
	{
		date_size = sizeof(date);
		web_request_print_date(date, &date_size, time);
	}
	dword needed = strlen(path) + 52;
	if (!(flags & GET_WITHOUT_TYPE))
		needed += 29;
	if (!(flags & GET_WITHOUT_HOST))
		needed += 23;
	if (headers != 0)
		needed += headers_size;
	if (time != 0)
		needed += online_print(range, sizeof(range), "%I64u", offset) + date_size + 32;
	needed += 3;
	dword left = *size;
	if (left < needed)
	{
		*size = needed;
		return E_BUFFER_TOO_SMALL;
	}
	const s_version *version = &g_online_service_versions[service];
	word high = version->high;
	word low = version->low;
	const char *format = flags & GET_HTTP_1_0 ? "GET %s HTTP/1.0\r\nUser-Agent: %x/%d.%02d.%04u\r\n" : "GET %s HTTP/1.1\r\nUser-Agent: %x/%d.%02d.%04u\r\n";
	char *text = *(char *volatile *)&out;   // volatile only for the compiler
	length = online_print(text, left, format, path, service, high, low, BUILD);
	if (length < 0)
	{
		*size = needed + 100;
		return E_BUFFER_TOO_SMALL;
	}
	left -= length;
	text += length;
	if (!(flags & GET_WITHOUT_TYPE))
	{
		length = online_print(text, left, "Content-type: xon/%x\r\n", service);
		if (length < 0)
		{
			*size = needed + 100;
			result = E_BUFFER_TOO_SMALL;
			goto done;
		}
		left -= length;
		text += length;
	}
	if (!(flags & GET_WITHOUT_HOST))
	{
		length = online_print(text, left, "Host: %d.%d.%d.%d\r\n", ((byte *)&address)[0], ((byte *)&address)[1], ((byte *)&address)[2], ((byte *)&address)[3]);
		if (length < 0)
		{
			*size = needed + 100;
			result = E_BUFFER_TOO_SMALL;
			goto done;
		}
		left -= length;
		text += length;
	}
	if (time != 0)
	{
		length = online_print(text, left, "If-Range: %s\r\n", date);
		if (length < 0)
		{
			*size = needed + 100;
			result = E_BUFFER_TOO_SMALL;
			goto done;
		}
		left -= length;
		text += length;
		length = online_print(text, left, "Range: bytes=%s-\r\n", range);
		if (length < 0)
		{
			*size = needed + 100;
			result = E_BUFFER_TOO_SMALL;
			goto done;
		}
		left -= length;
		text += length;
	}
	if (headers != 0)
	{
		memmove(text, headers, headers_size);
		text += headers_size;
	}
	length = online_print(text, left, "\r\n");
	if (length < 0)
	{
		*size = needed + 100;
		result = E_BUFFER_TOO_SMALL;
		goto done;
	}
	*size = text - out + length;
	return 0;
done:
	return result;
}

// Writes the head of a POST.
// @retail 0x3c1515
HRESULT c_client::web_request_print_post(dword service, const char *path, dword address, char *out, dword *size, const char *headers, dword headers_size, qword content_size, dword flags)
{
	char *text = out;
	int length;
	dword needed = strlen(path) + 53;
	if (!(flags & POST_WITHOUT_TYPE))
		needed += 29;
	if (headers != 0)
		needed += headers_size;
	needed += 39;
	dword left = *size;
	if (left < needed)
	{
		*size = needed;
		return E_BUFFER_TOO_SMALL;
	}
	const s_version *version = &g_online_service_versions[service];
	word high = version->high;
	word low = version->low;
	const char *format = flags & POST_HTTP_1_1 ? "POST %s HTTP/1.1\r\nUser-Agent: %x/%d.%02d.%04u\r\n" : "POST %s HTTP/1.0\r\nUser-Agent: %x/%d.%02d.%04u\r\n";
	length = online_print(out, left, format, path, service, high, low, BUILD);
	if (length < 0)
	{
		*size = needed + 100;
		return E_BUFFER_TOO_SMALL;
	}
	left -= length;
	text = out + length;
	if (!(flags & POST_WITHOUT_TYPE))
	{
		length = online_print(text, left, "Content-type: xon/%x\r\n", service);
		if (length < 0)
		{
			*size = needed + 100;
			return E_BUFFER_TOO_SMALL;
		}
		left -= length;
		text += length;
	}
	length = online_print(text, left, "Content-Length: %I64u\r\n", content_size);
	if (length < 0)
	{
		*size = needed + 100;
		return E_BUFFER_TOO_SMALL;
	}
	left -= length;
	text += length;
	if (headers != 0)
	{
		memmove(text, headers, headers_size);
		text += headers_size;
	}
	length = online_print(text, left, "\r\n");
	if (length < 0)
	{
		*size = needed + 100;
		return E_BUFFER_TOO_SMALL;
	}
	*size = length - (dword)out + (dword)text;
	return 0;
}

// Notes a call of a method and says how long it has to wait. If the last call was too short a time ago, this one waits, is
// refused, or takes the place of the last one, as the flags of the method say.
// @retail 0x3c164b
HRESULT c_client::web_request_begin_call(dword service, dword method, s_request *request, qword size, dword *delay, dword *number)
{
	HRESULT result = 0;
	dword wait = 0;
	dword count = 0;
	if (service != 0 && service != NO_SERVICE && method < g_online_service_methods[service]->count)
	{
		s_method *m = &g_online_service_methods[service]->methods[method];
		dword slot = m->count & 7;
		dword now = function_3314b0();
		if (m->count > 0)
		{
			if (m->delay > 0)
			{
				s_call *call = &m->calls[(slot - 1) & 7];
				long left = call->time + m->delay;
				if (m->flags & LIMIT_ADD)
					left += call->delay;
				left -= now;
				if (left <= 0)
					goto store;
				if (m->flags & LIMIT_REFUSE)
				{
					result = ONLINE_TOO_OFTEN;
					if (!(m->flags & LIMIT_ADD))
						goto done;
					wait = left;
				}
				else if (m->flags & LIMIT_REPLACE)
				{
					wait = left;
					s_request *other = call->request;
					if (other != 0 && !(other->flags & REQUEST_REPLACED))
					{
						other->flags |= REQUEST_REPLACED;
						function_2d61cb(other->event);
					}
				}
				else if (m->flags & LIMIT_ADD)
					wait = left;
			}
		}
		else
			request = 0;
store:
		count = m->count++;
		s_call *call = &m->calls[slot];
		call->time = now;
		call->delay = wait;
		call->request = request;
	}
done:
	*delay = wait;
	*number = count;
	return result;
}

// A call is over: a later one need not stop it any more. Only for the last 8 calls, and never for the first one, which has the
// number 0.
// @retail 0x3c1756
void c_client::web_request_end_call(dword service, dword method, dword number, s_request *request, long started)
{
	if (service == 0 || service == NO_SERVICE)
		return;
	if (method >= g_online_service_methods[service]->count)
		return;
	s_method *m = &g_online_service_methods[service]->methods[method];
	if (number != 0 && (m->count <= 8 || m->count - number <= 8))
	{
		function_3314b0();
		m->calls[number & 7].request = 0;
	}
}

// The part of a link from the first slash on.
// @retail 0x3c17a8
HRESULT c_client::web_url_find_path(const char *url, dword length, const char **path, dword *path_length)
{
	*path = 0;
	*path_length = 0;
	while (length != 0)
	{
		length--;
		if (*url == '/')
		{
			*path = url;
			*path_length = length + 1;
			return 0;
		}
		url++;
	}
	return E_INVALID_DATA;
}

// Reads an address of four numbers with or without a port; without one it is 3074.
// @retail 0x3c17e0
HRESULT c_client::web_url_read_address(const char *url, dword length, dword *address, word *port)
{
	dword dots = 0;
	dword number = 0;
	dword value = 0;
	dword port_value = 0;
	long no_digit = 1;
	long has_port = 0;
	*address = 0;
	*port = PORT_ONLINE;
	while (length-- != 0)
	{
		if (dots > 3)
			goto bad;
		if ((byte)*url >= '0' && (byte)*url <= '9')
		{
			number = number * 10 + (byte)*url - '0';
			if (number > 255)
				goto bad;
			no_digit = 0;
		}
		else if ((byte)*url == '.')
		{
			value |= number;
			number = 0;
			value = _rotr(value, 8);
			dots++;
			no_digit = 1;
		}
		else if ((byte)*url == ':')
		{
			has_port = 1;
			break;
		}
		else
			goto bad;
		url++;
	}
	if (dots == 3 && no_digit == 0)
	{
		value |= number;
		value = _rotr(value, 8);
		*address = value;
		if (has_port != 0 && length != 0 && *url == ':')
		{
			url++;
			do
			{
				length--;
				if ((byte)*url < '0' || (byte)*url > '9')
					goto bad;
				port_value = port_value * 10 + (byte)*url - '0';
				if (port_value > 0xffff)
					goto bad;
				url++;
			}
			while (length != 0);
			*port = (word)port_value;
		}
		return 0;
	}
bad:
	return E_BAD_ADDRESS;
}

// Takes over what a line of the answer's head says: length, dates, an error, the status, the time between two calls. True for
// the empty line at the end.
// @retail 0x3c18d4
long c_client::web_request_read_line(char *line, s_request *request)
{
	skip_blanks(line);
	if (*line == 0 || (*line == '\r' && line[1] == '\n'))
		return 1;
	if (_strnicmp(line, "Content-Length:", 15) == 0)
	{
		line += 15;
		skip_blanks(line);
		int64 total = _atoi64(line);
		request->flags &= ~REQUEST_SIZE_UNKNOWN;
		request->total = total;
	}
	else if (_strnicmp(line, "Last-Modified:", 14) == 0)
	{
		line += 14;
		skip_blanks(line);
		web_request_read_date(line, &request->modified);
	}
	else if (_strnicmp(line, "Date:", 5) == 0)
	{
		line += 5;
		skip_blanks(line);
		web_request_read_date(line, &request->date);
	}
	else if (_strnicmp(line, "X-Err:", 6) == 0)
	{
		while (*line != ' ' && *line != 0)
			line++;
		skip_blanks(line);
		qword value;
		hex_to_number(line, strlen(line), &value);
		request->final = (HRESULT)value;
	}
	else if (_strnicmp(line, "X-Delay:", 8) == 0)
	{
		line += 8;
		skip_blanks(line);
		long delay = function_32173b(line);
		if (delay >= 0 && delay <= MAX_DELAY && request->address.service < SERVICE_COUNT && request->address.service != 0)
		{
			s_service *service = g_online_service_methods[request->address.service];
			if (request->method < service->count)
				service->methods[request->method].delay = delay;
		}
	}
	else if (_strnicmp(line, "X-DelayFlags:", 13) == 0)
	{
		line += 13;
		skip_blanks(line);
		qword value;
		hex_to_number(line, strlen(line), &value);
		dword flags = (dword)value;
		if ((flags & ~LIMIT_FLAGS) != 0 && request->address.service < SERVICE_COUNT && request->address.service != 0)
		{
			s_service *service = g_online_service_methods[request->address.service];
			if (request->method < service->count)
				service->methods[request->method].flags = flags;
		}
	}
	else if (_strnicmp(line, "HTTP", 4) == 0)
	{
		while (*line != ' ' && *line != 0)
			line++;
		skip_blanks(line);
		dword i = 0;
		while (line[i] != ' ' && line[i] != 0)
			i++;
		line[i] = 0;
		request->status = function_32173b(line);
		if (request->status >= 400)
			request->final = E_SERVICE_ERROR;
	}
	return 0;
}

// Takes the lines of the head out of the buffer and moves the content to its front. Says when content is there to be handed on.
// @retail 0x3c1b68
HRESULT c_client::web_request_read_head(s_request *request, dword size, long *body)
{
	HRESULT result = 0;
	*body = 0;
	if (request->head & (HEAD_READING | HEAD_REPLY))
	{
		byte *text = request->buffer;
		byte *line = text;
		dword left = request->used + size;
		if (request->head & HEAD_REPLY)
		{
			size = left;
			if (size > request->reply_size - request->reply_used)
				size = request->reply_size - request->reply_used;
			memcpy(request->reply + request->reply_used, text, size);
			request->reply_used += size;
			request->total -= size;
			left -= size;
			memcpy(request->buffer, text + size, left);
			request->used = left;
			if (request->reply_size == request->reply_used)
			{
				request->head &= ~HEAD_REPLY;
				*body = 1;
			}
			goto done;
		}
		while (left > 1 && (request->head & (HEAD_READING | HEAD_REPLY)))
		{
			if (*text == '\r' && text[1] == '\n')
			{
				*text++ = 0;
				*text++ = 0;
				left -= 2;
				if (web_request_read_line((char *)line, request) != 0)
				{
					request->head &= ~HEAD_READING;
					if (request->flags & REQUEST_FILLS_REPLY)
					{
						size = left;
						if (size < request->reply_size)
						{
							if (request->total >= request->reply_size)
								request->head |= HEAD_REPLY;
							else
							{
								if (request->final >= 0)
									request->final = E_INVALID_DATA;
								result = request->final;
								goto done;
							}
						}
						else
						{
							size = request->reply_size;
							*body = 1;
						}
						memcpy(request->reply, text, size);
						request->total -= size;
						request->reply_used = size;
						left -= size;
						text += size;
					}
					else
						*body = 1;
					memmove(request->buffer, text, left);
					request->used = left;
					break;
				}
				line = text;
			}
			else
			{
				text++;
				left--;
			}
		}
		if (request->head & (HEAD_READING | HEAD_REPLY))
		{
			byte *rest_end = text + left;
			size = rest_end - line;
			request->used = size;
			memmove(request->buffer, line, size);
		}
	}
done:
	return result;
}

// Makes an event for the request if it has none.
// @retail 0x3c1d7f
HRESULT c_client::web_request_make_event(s_request *request, void **event)
{
	if (request->event == 0)
	{
		request->event = CreateEventA(0, 0, 0, 0);
		if (request->event == 0)
			return HRESULT_FROM_WIN32(GetLastError());
		request->flags |= REQUEST_OWN_EVENT;
	}
	if (event != 0)
		*event = request->event;
	return 0;
}

// Does the step for the state of a request, looks at the time-out, and at the end sets the result. Unless a transfer has just
// begun it sets the event, so that the next step follows at once.
// @retail 0x3c1dd5
HRESULT c_client::web_request_run_steps(s_request *request, const request_step *steps, dword count)
{
	HRESULT result = 0;
	dword state = request->state;
	if (request->state < count)
	{
		if (request->flags & REQUEST_REPLACED)
		{
			result = ONLINE_REPLACED;
			goto done;
		}
		result = (this->*steps[request->state])(request);
	}
	else if (request->state != count)
	{
		request->state = count;
		request->result = E_NOTIMPL;
	}
	if (request->state == count)
	{
		function_3cf990(&request->timer, 0, NEVER);
		if (SUCCEEDED(request->result))
		{
			if (request->final != 0)
				request->result = request->final;
			else
				request->result = ONLINE_DONE;
		}
		result = request->result;
	}
	else
	{
		if (request->state != state)
		{
			request->started = function_3314b0();
			if (request->event != 0 && request->timeout != 0)
				function_3cf990(&request->timer, request->event, request->timeout);
		}
		if (request->timeout != 0 && function_3314b0() - request->started >= request->timeout)
		{
			request->state = count;
			request->result = E_TIMEOUT;
			result = request->result;
		}
	}
done:
	if (request->event != 0 && !(request->flags & REQUEST_EVENT_COMES))
		function_2d61cb(request->event);
	else
		request->flags &= ~REQUEST_EVENT_COMES;
	return result;
}

// The address in the form of the socket functions.
// @retail 0x3c1ec3
HRESULT c_client::web_request_get_address(const s_address *address, s_socket_address *out)
{
	memset(out, 0, sizeof(*out));
	out->family = AF_INET;
	out->port = _byteswap_ushort(address->port);
	out->address = address->address;
	return 0;
}

// Makes a socket and starts to connect to the server.
// @retail 0x3c1ef3
HRESULT c_client::web_request_connect(s_request *request)
{
	s_socket_address address;
	s_receive *receive = &request->receive;
	HRESULT result = web_request_get_address(&request->address, &address);
	if (FAILED(result))
		return result;
	long socket = function_3cd188(AF_INET, SOCK_STREAM, 0);
	if (socket == INVALID_SOCKET)
		return HRESULT_FROM_WIN32(GetLastError());
	if (request->flags & REQUEST_SOCKET_OPTION)
		function_3cd1b4(socket, SOL_SOCKET, SOCKET_OPTION_4001, this, 4);
	socket_connect_init(socket, request->event, receive);
	return socket_connect_start(&address, receive);
}

// Closes socket, file and event of a request and tells its user.
// @retail 0x3c1f83
void c_client::web_request_shut_down(s_request *request)
{
	function_3cf990(&request->timer, 0, NEVER);
	long *socket = &request->receive.socket;
	if (*socket != INVALID_SOCKET && *socket != 0)
	{
		function_3cd193(*socket);
		*socket = INVALID_SOCKET;
	}
	if (request->transfer.file != (void *)-1 && request->transfer.file != 0 && !(request->flags & REQUEST_KEEPS_FILE))
	{
		CloseHandle(request->transfer.file);
		request->transfer.file = (void *)-1;
	}
	if (request->flags & REQUEST_IS_DOWNLOAD)
	{
		if (request->flags & REQUEST_COUNTED)
		{
			web_request_forget_call(request);
			request->flags &= ~REQUEST_COUNTED;
		}
		if (request->download_close != 0)
			(this->*request->download_close)(request);
	}
	else
	{
		if (request->flags & REQUEST_COUNTED)
		{
			web_request_forget_call(request);
			request->flags &= ~REQUEST_COUNTED;
		}
		if (request->close != 0)
			(this->*request->close)(request);
	}
	if (request->flags & REQUEST_OWN_EVENT)
	{
		CloseHandle(request->event);
		request->event = 0;
		request->flags &= ~REQUEST_OWN_EVENT;
	}
}

// Clean-up of a request: closes and frees it.
// @retail 0x3c2032
void c_client::web_request_free(s_request *request)
{
	web_request_shut_down(request);
	if (request->pooled != 0)
		heap_free(request);
	else
		memory_free_untagged(request);
}

// Memory from the title, with a tag that shows it belongs to this library.
// @retail 0x3c205d
void *__stdcall online_allocate(dword size, dword tag)
{
	return function_012280(size, tag | TAG_ONLINE);
}

// Gives such memory back.
// @retail 0x3c2073
void __stdcall online_free(void *memory, dword tag)
{
	if (memory != 0)
		function_0122c0(memory, tag != 0 ? tag | TAG_ONLINE : 0x21882000);
}

// Looks whether the transfer is done.
// @retail 0x3c2128
HRESULT c_client::file_transfer_run(s_transfer *transfer)
{
	if (GetOverlappedResult(transfer->file, &transfer->overlapped, &transfer->done, 0) == 0)
	{
		dword error = GetLastError();
		if (error == ERROR_IO_PENDING || error == ERROR_IO_INCOMPLETE)
			transfer->result = 0;
		else
			transfer->result = HRESULT_FROM_WIN32(error);
	}
	else
		transfer->result = ONLINE_DONE;
	return transfer->result;
}

// @retail 0x3c2184
void c_client::file_transfer_free(s_transfer *transfer)
{
	memory_free(transfer, TAG_TRANSFER);
}

// Starts to read or write.
// @retail 0x3c2195
HRESULT c_client::file_transfer_start(s_transfer *transfer, long read)
{
	HRESULT result = 0;
	int done;
	if (read != 0)
		done = ReadFile(transfer->file, transfer->data, transfer->size, 0, &transfer->overlapped);
	else
		done = WriteFile(transfer->file, transfer->data, transfer->size, 0, &transfer->overlapped);
	if (transfer->event != 0)
		function_2d61cb(transfer->event);
	if (done == 0)
	{
		dword error = GetLastError();
		if (error != ERROR_IO_PENDING)
			result = HRESULT_FROM_WIN32(error);
	}
	return result;
}

// Fills in a transfer.
// @retail 0x3c21f5
void c_client::file_transfer_init(void *file, void *data, dword size, qword position, void *event, s_transfer *transfer)
{
	memset(transfer, 0, sizeof(*transfer));
	transfer->result = 0;
	transfer->file = file;
	transfer->data = data;
	transfer->size = size;
	transfer->overlapped.offset = (dword)position;
	transfer->overlapped.offset_high = (dword)(position >> 32);
	transfer->overlapped.event = event;
	task_init(transfer);
	transfer->event = event;
	transfer->run = &c_client::file_transfer_run;
	transfer->cleanup = &c_client::file_transfer_free;
}

// Size, memory and result of a transfer.
// @retail 0x3c224d
HRESULT c_client::file_transfer_get_result(s_transfer *transfer, dword *size, void **data)
{
	if (size != 0)
		*size = transfer->done;
	if (data != 0)
		*data = transfer->data;
	return transfer->result;
}

// @retail 0x3c2271
void c_client::socket_transfer_free(s_receive *receive)
{
	memory_free(receive, TAG_SOCKET_TRANSFER);
}

// Size, flags, memory and result of a transfer.
// @retail 0x3c2282
HRESULT c_client::socket_transfer_get_result(s_receive *receive, dword *size, dword *flags, s_buffer **buffers)
{
	if (size != 0)
		*size = receive->done;
	if (flags != 0)
		*flags = receive->flags;
	if (buffers != 0)
		*buffers = receive->buffers;
	return receive->result;
}

// Looks whether the socket is connected.
// @retail 0x3c22b3
HRESULT c_client::socket_connect_run(s_receive *receive)
{
	s_socket_set write, failed;
	s_wait wait = { 0, 0 };
	if (receive->event != 0)
		function_2d61cb(receive->event);
	write.count = 1;
	write.sockets[0] = receive->socket;
	failed.count = 1;
	failed.sockets[0] = receive->socket;
	receive->result = 0;
	long count = function_3cd1e8(1, 0, &write, &failed, &wait);
	if (count == SOCKET_ERROR)
		receive->result = HRESULT_FROM_WIN32(function_3cd718());
	else if (count != 0)
	{
		receive->result = ONLINE_DONE;
		if (failed.count != 0)
			receive->result = E_CONNECT_FAILED;
	}
	return receive->result;
}

// Starts to connect, without waiting.
// @retail 0x3c235c
HRESULT c_client::socket_connect_start(const s_socket_address *address, s_receive *receive)
{
	HRESULT result = 0;
	dword on = 1;
	if (set_blocking(receive->socket, FIONBIO, &on) == SOCKET_ERROR)
		return HRESULT_FROM_WIN32(function_3cd718());
	if (connect_to(receive->socket, address, sizeof(*address)) == SOCKET_ERROR)
	{
		dword error = function_3cd718();
		if (error != WSAEWOULDBLOCK)
			result = HRESULT_FROM_WIN32(error);
	}
	if (receive->event != 0)
		function_2d61cb(receive->event);
	return result;
}

// Fills in the task that connects.
// @retail 0x3c23ea
void c_client::socket_connect_init(long socket, void *event, s_receive *receive)
{
	memset(receive, 0, sizeof(*receive));
	receive->result = 0;
	receive->socket = socket;
	receive->overlapped.event = event;
	task_init(receive);
	receive->event = event;
	receive->run = &c_client::socket_connect_run;
	receive->cleanup = &c_client::socket_transfer_free;
}

// Looks whether the transfer is done.
// @retail 0x3c2429
HRESULT c_client::socket_transfer_run(s_receive *receive)
{
	if (get_result(receive->socket, &receive->overlapped, &receive->done, 0, &receive->flags) == 0)
	{
		dword error = function_3cd718();
		if (error == ERROR_IO_PENDING || error == ERROR_IO_INCOMPLETE)
			receive->result = 0;
		else
			receive->result = HRESULT_FROM_WIN32(error);
	}
	else
		receive->result = ONLINE_DONE;
	return receive->result;
}

// Starts to send or receive.
// @retail 0x3c248a
HRESULT c_client::socket_transfer_start(s_receive *receive, long send)
{
	HRESULT result = 0;
	long status;
	if (send != 0)
		status = send_buffers(receive->socket, receive->buffers, receive->count, &receive->done, receive->flags, &receive->overlapped, 0);
	else
		status = receive_buffers(receive->socket, receive->buffers, receive->count, &receive->done, &receive->flags, &receive->overlapped, 0);
	if (status == SOCKET_ERROR)
	{
		dword error = function_3cd718();
		if (error != ERROR_IO_PENDING)
			result = HRESULT_FROM_WIN32(error);
	}
	return result;
}

// Fills in a transfer.
// @retail 0x3c2507
void c_client::socket_transfer_init(long socket, s_buffer *buffers, dword count, dword flags, void *event, s_receive *receive)
{
	memset(receive, 0, sizeof(*receive));
	receive->result = 0;
	receive->socket = socket;
	receive->buffers = buffers;
	receive->count = count;
	receive->flags = flags;
	receive->overlapped.event = event;
	task_init(receive);
	receive->event = event;
	receive->run = &c_client::socket_transfer_run;
	receive->cleanup = &c_client::socket_transfer_free;
}
