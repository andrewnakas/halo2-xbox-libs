// Online library: the text of web requests: web_request_print_get and web_request_print_post write the head of a request,
// web_request_read_head takes the head of the answer out of the buffer, line by line with web_request_read_line. Between them dates, links
// and hexadecimal numbers. The requests themselves are in web_request.cpp and web_download.cpp.
// @flags /O1 /Oi
#include <stdarg.h>
#include "xonline_lib.h"
#include "layout_checks.h"
#pragma intrinsic(_rotr)

struct s_system_time;
extern "C"
{
	long __cdecl atol(const char *);
	int64 __cdecl _atoi64(const char *);
	int __cdecl _vsnprintf(char *, size_t, const char *, va_list);
	unsigned int __cdecl _rotr(unsigned int, int);
	int __stdcall FileTimeToSystemTime(const s_time *, s_system_time *);
	int __stdcall SystemTimeToFileTime(const s_system_time *, s_time *);
}

#define k_build 5849                 // of the library; the servers get it as the last part of the version
#define k_get_http_1_0 0x4000000     // s_request.flags: HTTP 1.0, else 1.1
#define k_limit_flags 0x1f           // the low bits of s_method.flags; three of them are k_limit_.. in web_request_frame.cpp
#define k_max_delay 3600000          // ms: an hour
#define k_date_length 29             // of a text like "Sun, 06 Nov 1994 08:49:37 GMT"
#define k_date_room 40
#define k_head_reserve 100           // when a head did not fit although its length was calculated, this much more is asked for

#pragma pack(push, 4)
struct s_system_time              // the parts of a time, as the system calls give them (SYSTEMTIME)
{
	word year;
	word month;                   // 0x2
	word day_of_week;             // 0x4
	word day;                     // 0x6
	word hour;                    // 0x8
	word minute;                  // 0xa
	word second;                  // 0xc
	word milliseconds;            // 0xe
};
CHECK_SIZE(s_system_time, 0x10);

struct s_library_version { word low; word high; };   // the two numbers in front of BUILD, the high one first
CHECK_SIZE(s_library_version, 0x4);
#pragma pack(pop)

extern const char g_online_month_names[13][4];         // from 1 on, as in s_system_time
extern const char g_online_day_names[7][4];            // Sunday is 0
// Which version of a service this library speaks with, by the number of the service and one more. [0] is for a home router, which is no
// service (k_no_service). It has no version: as in the original the router is told the end of the text that lies in front of the versions.
extern const s_library_version g_online_versions_from_one_before[1 + k_service_count];

// Moves `text` past spaces and tabs.
__forceinline void skip_blanks(char *&text)
{
	while (*text == ' ' || *text == '\t')
		text++;
}

// Writes text with a format. Returns its length, or -1 if text and zero do not fit into `size` bytes.
// @retail 0x3c1133
int __cdecl online_print(char *out, dword size, const char *format, ...)
{
	if (size > 0)
	{
		va_list values;
		va_start(values, format);
		int length = _vsnprintf(out, size, format, values);
		if (length != size)
			return length;
	}
	return -1;
}

// Writes a time as it is in the head of a web request. *size is the room, at least 40 bytes, and then the length of the text; with less
// room the result is k_e_insufficient_buffer.
// @retail 0x3c115b
HRESULT c_client::web_request_print_date(char *out, dword *size, const s_time *time)
{
	s_system_time date;
	if (*size < k_date_room)
	{
		*size = k_date_room;
		return k_e_insufficient_buffer;
	}
	FileTimeToSystemTime(time, &date);
	int length = online_print(out, *size, "%s, %02d %s %4d %02d:%02d:%02d GMT", g_online_day_names[date.day_of_week], date.day,
		g_online_month_names[date.month], date.year, date.hour, date.minute, date.second);
	if (length < 0)
	{
		*size = k_date_room;
		return k_e_insufficient_buffer;
	}
	*size = length;
	return 0;
}

// Reads an HTTP date such as "Sun, 06 Nov 1994 08:49:37 GMT". Returns 1 for a date the system accepts, or 0 on failure and leaves *out unset. The
// day of the week must be a known name but need not match the date. The separator after the day of the month is unchecked. The numeric fields
// need not contain only digits.
// @retail 0x3c11d3
int c_client::web_request_read_date(const char *text, s_time *out)
{
	char copy[32];
	s_system_time date;
	if (strlen(text) != k_date_length)
		return 0;
	lstrcpynA(copy, text, k_date_length + 1);
	if (copy[3] != ',' || copy[4] != ' ' || copy[11] != ' ' || copy[16] != ' ' || copy[19] != ':' || copy[22] != ':' || copy[25] != ' '
		|| copy[26] != 'G' || copy[27] != 'M' || copy[28] != 'T')
		return 0;
	memset(&date, 0, sizeof(date));
	// a zero after each part, so that each can be read by itself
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
	date.day_of_week = i;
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

// Goes behind the line that was just written. Leaves the function if the line did not fit: with a number below 0 as its length.
#define NEXT_LINE(length, needed) \
	if (length < 0) \
	{ \
		*size = needed + k_head_reserve; \
		return k_e_insufficient_buffer; \
	} \
	left -= length; \
	text += length

// Writes the end of a head: the lines of the caller, if there are any, and the empty one. Leaves the function if the empty one does not fit, as
// above; the length of the caller's lines is not tested here.
#define END_HEAD(headers, headers_size, length, needed) \
	if (headers != 0) \
	{ \
		memmove(text, headers, headers_size); \
		text += headers_size; \
	} \
	length = online_print(text, left, "\r\n"); \
	if (length < 0) \
	{ \
		*size = needed + k_head_reserve; \
		return k_e_insufficient_buffer; \
	}

// Writes the head of a GET. With a time it asks only for the bytes from an offset on, if the file has not changed since then; else the
// server sends all of it. *size is the room, then the length of the head. If there is too little, the result is k_e_insufficient_buffer and
// *size what is needed. That is calculated before anything is written, with a fixed number for each line; if a line does not fit after all,
// *size is k_head_reserve bytes more.
// @retail 0x3c133c
HRESULT c_client::web_request_print_get(dword service, const char *path, dword address, char *out, dword *size, const char *headers,
	dword headers_size, const s_time *time, qword offset, dword flags)
{
	char date[k_date_room];
	char range[12];               // the offset as a number, up to 11 digits
	dword date_size;
	int length = 0;
	if (time != 0)
	{
		date_size = sizeof(date);
		web_request_print_date(date, &date_size, time);
	}
	// how much room is needed
	dword needed = strlen(path) + 52;      // the first line and User-Agent
	if (!(flags & k_get_without_type))
		needed += 29;                      // Content-type
	if (!(flags & k_get_without_host))
		needed += 23;                      // Host
	if (headers != 0)
		needed += headers_size;
	if (time != 0)
		needed += online_print(range, sizeof(range), "%I64u", offset) + date_size + 32;     // If-Range and Range
	needed += 3;                           // the empty line and the zero
	if (*size < needed)
	{
		*size = needed;
		return k_e_insufficient_buffer;
	}
	// writes the lines: the first one with User-Agent, Content-type, Host, If-Range and Range, those of the caller, the empty one
	const s_library_version *version = &g_online_versions_from_one_before[service + 1];     // k_no_service + 1 is 0
	word high = version->high;
	word low = version->low;
	const char *format = flags & k_get_http_1_0 ? "GET %s HTTP/1.0\r\nUser-Agent: %x/%d.%02d.%04u\r\n" : "GET %s HTTP/1.1\r\nUser-Agent: %x/%d.%02d.%04u\r\n";
	dword left = *size;
	char *text = out;
	length = online_print(text, left, format, path, service, high, low, k_build);
	NEXT_LINE(length, needed);
	if (!(flags & k_get_without_type))
	{
		length = online_print(text, left, "Content-type: xon/%x\r\n", service);
		NEXT_LINE(length, needed);
	}
	if (!(flags & k_get_without_host))
	{
		length = online_print(text, left, "Host: %d.%d.%d.%d\r\n", ((byte *)&address)[0], ((byte *)&address)[1], ((byte *)&address)[2], ((byte *)&address)[3]);
		NEXT_LINE(length, needed);
	}
	if (time != 0)
	{
		length = online_print(text, left, "If-Range: %s\r\n", date);
		NEXT_LINE(length, needed);
		length = online_print(text, left, "Range: bytes=%s-\r\n", range);
		NEXT_LINE(length, needed);
	}
	END_HEAD(headers, headers_size, length, needed);
	*size = text - out + length;
	return 0;
}

// Writes the head of a POST with a body of `content_size` bytes; *size and the result as in web_request_print_get. `address` is not used:
// no line Host is written, unless the caller's lines have one.
// @retail 0x3c1515
HRESULT c_client::web_request_print_post(dword service, const char *path, dword address, char *out, dword *size, const char *headers,
	dword headers_size, qword content_size, dword flags)
{
	char *text = out;
	int length;
	dword needed = strlen(path) + 53;      // the first line and User-Agent
	if (!(flags & k_post_without_type))
		needed += 29;                      // Content-type
	if (headers != 0)
		needed += headers_size;
	needed += 39;                          // Content-Length, the empty line and the zero
	dword left = *size;
	if (left < needed)
	{
		*size = needed;
		return k_e_insufficient_buffer;
	}
	// writes the lines: the first one with User-Agent, Content-type, Content-Length, those of the caller, the empty one
	const s_library_version *version = &g_online_versions_from_one_before[service + 1];     // k_no_service + 1 is 0
	word high = version->high;
	word low = version->low;
	const char *format = flags & k_post_http_1_1 ? "POST %s HTTP/1.1\r\nUser-Agent: %x/%d.%02d.%04u\r\n"
		: "POST %s HTTP/1.0\r\nUser-Agent: %x/%d.%02d.%04u\r\n";
	length = online_print(out, left, format, path, service, high, low, k_build);
	NEXT_LINE(length, needed);
	if (!(flags & k_post_without_type))
	{
		length = online_print(text, left, "Content-type: xon/%x\r\n", service);
		NEXT_LINE(length, needed);
	}
	length = online_print(text, left, "Content-Length: %I64u\r\n", content_size);
	NEXT_LINE(length, needed);
	END_HEAD(headers, headers_size, length, needed);
	*size = text - out + length;
	return 0;
}

// Finds the part of a link from the first slash on. Returns k_e_invalid_data if there is none, and the path is 0 then.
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
	return k_e_invalid_data;
}

// Reads an address of four numbers with or without a port; without one it is 3074. The address is in network order, the port is not. The
// text has no zero at its end. Returns k_e_bad_netpath if anything else is in it. As in the original two texts that are not complete
// pass, too: a number that is missing in front of a point counts as 0 (1..2.3 is 1.0.2.3), and a colon without a port gives 3074.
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
	*port = k_port_online;
	// the numbers: each comes in at the bottom of `value` and is turned to its top, so that the first one ends at the bottom (network order)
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
	// the last number, then the port after a colon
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
	return k_e_bad_netpath;
}

// Reads a number in hexadecimal digits, at most 16. `length` 0 = up to the zero of the text. Returns k_e_invalid_data if there is anything
// else in it; *out is then not set.
// @retail 0x3c81d1
HRESULT c_client::hex_to_number(const char *text, dword length, qword *out)
{
	HRESULT result;
	dword count = length;
	qword value = 0;
	if (count == 0)
		count = strlen(text);
	if (count <= 16)
	{
		for (dword i = 0; i < count; i++)
		{
			qword digit = text[count - i - 1];
			if (digit >= '0' && digit <= '9')
				digit -= '0';
			else if (digit >= 'a' && digit <= 'f')
				digit -= 'a' - 10;
			else if (digit >= 'A' && digit <= 'F')
				digit -= 'A' - 10;
			else
				return k_e_invalid_data;
			value |= digit << (i * 4);
		}
		*out = value;
		result = 0;
	}
	else
		result = k_e_invalid_data;
	return result;
}

// Whether the server of a request is one of the services with limits, and the change of one limit of the method that was called. The server
// tells new limits in the head of its answer.
#define HAS_SERVICE(request) ((request)->address.service < k_service_count && (request)->address.service != 0)
#define SET_LIMIT(request, limit, value) \
{ \
	s_method_table *service = g_online_service_methods[(request)->address.service - 1]; \
	if ((request)->method < service->count) \
		service->methods[(request)->method].limit = value; \
}

// Takes over what a line of the answer's head says: length, dates, an error of the server, the status, and how often the method may be
// called from now on. Returns 1 for the empty line at the end, else 0; an unknown line is passed over. As in the original it is not tested
// whether the number in X-Err or X-DelayFlags could be read.
// @retail 0x3c18d4
long c_client::web_request_read_line(char *line, s_web_request *request)
{
	skip_blanks(line);
	if (*line == 0 || (*line == '\r' && line[1] == '\n'))
		return 1;
	if (_strnicmp(line, "Content-Length:", 15) == 0)
	{
		line += 15;
		skip_blanks(line);
		int64 total = _atoi64(line);
		request->flags &= ~k_request_size_unknown;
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
		request->server_result = (HRESULT)value;
	}
	else if (_strnicmp(line, "X-Delay:", 8) == 0)
	{
		line += 8;
		skip_blanks(line);
		long delay = atoi(line);
		if (delay >= 0 && delay <= k_max_delay && HAS_SERVICE(request))
			SET_LIMIT(request, delay, delay)
	}
	else if (_strnicmp(line, "X-DelayFlags:", 13) == 0)
	{
		line += 13;
		skip_blanks(line);
		qword value;
		hex_to_number(line, strlen(line), &value);
		dword flags = (dword)value;
		// as in the original the flags of a line X-DelayFlags are taken only if there is a bit above the low five, which means
		// nothing here: a line with only the three flags that are known (k_limit_..) has no effect
		if ((flags & ~k_limit_flags) != 0 && HAS_SERVICE(request))
			SET_LIMIT(request, flags, flags)
	}
	else if (_strnicmp(line, "HTTP", 4) == 0)      // the first line: the status is after the version
	{
		while (*line != ' ' && *line != 0)
			line++;
		skip_blanks(line);
		dword i = 0;
		while (line[i] != ' ' && line[i] != 0)
			i++;
		line[i] = 0;
		request->status = atoi(line);
		if (request->status >= k_http_bad_request)
			request->server_result = k_e_service_specific_error;      // unless a line X-Err after it says more
	}
	return 0;
}

// Goes on with a reply whose beginning came with an earlier part of the answer: takes what is still missing of it, or all that is there, out of
// the `left` bytes at `text`. The rest is content and moves to the front of the buffer. *head_ended becomes 1 when the reply is whole.
static __forceinline void go_on_with_reply(s_web_request *request, const byte *text, dword left, long *head_ended)
{
	dword part = left;
	if (part > request->reply_size - request->reply_used)
		part = request->reply_size - request->reply_used;
	memcpy(request->reply + request->reply_used, text, part);
	request->reply_used += part;
	request->total -= part;
	left -= part;
	memcpy(request->buffer, text + part, left);
	request->used = left;
	if (request->reply_size == request->reply_used)
	{
		request->head &= ~k_head_reply;
		*head_ended = 1;
	}
}

// Begins the reply with the first bytes behind the head, of which `left` are there: moves `text` and `left` past them. If it is whole at once,
// *head_ended becomes 1, else k_head_reply is set. Returns false if the whole content is smaller than the reply; then server_result has the error.
static __forceinline bool begin_reply(s_web_request *request, byte *&text, dword &left, long *head_ended)
{
	dword part = left;
	if (part < request->reply_size)
	{
		if (request->total >= request->reply_size)
			request->head |= k_head_reply;
		else
		{
			if (request->server_result >= 0)
				request->server_result = k_e_invalid_data;
			return false;
		}
	}
	else
	{
		part = request->reply_size;
		*head_ended = 1;
	}
	memcpy(request->reply, text, part);
	request->total -= part;
	request->reply_used = part;
	left -= part;
	text += part;
	return true;
}

// Takes the lines of the head out of the buffer and moves the content to its front. Has to be called for each part of an answer that comes in;
// `size` is how many bytes have come. An unfinished line at the end stays for the next call. With k_request_fills_reply the first reply_size
// bytes of the content go to request->reply, and request->total does not count them. *head_ended is 1 only once, in the call that finishes the
// head and the reply: then request->used is what the buffer has of the content, perhaps nothing yet. Returns 0, or an error if the whole content
// is smaller than the reply: that of the server, or k_e_invalid_data. As in the original the whole reply has to be in the piece in which the
// head ends: otherwise the empty line and the bytes of the reply that are there stay in the buffer, the next call takes them for the rest of the
// reply, and so both the reply and the front of the content are wrong.
// @retail 0x3c1b68
HRESULT c_client::web_request_read_head(s_web_request *request, dword size, long *head_ended)
{
	HRESULT result = 0;
	*head_ended = 0;
	if (request->head & k_head_open)
	{
		byte *text = request->buffer;
		byte *line = text;
		dword left = request->used + size;

		// the head was read before, but a part of the reply is still missing
		if (request->head & k_head_reply)
		{
			go_on_with_reply(request, text, left, head_ended);
			goto done;
		}

		// line by line; after the empty one the reply and the content begin
		while (left > 1 && (request->head & k_head_open))
		{
			if (*text == '\r' && text[1] == '\n')
			{
				*text++ = 0;
				*text++ = 0;
				left -= 2;
				if (web_request_read_line((char *)line, request) != 0)
				{
					// the end of the head. With k_request_fills_reply the reply comes first; what is left is content
					request->head &= ~k_head_reading;
					if (request->flags & k_request_fills_reply)
					{
						if (!begin_reply(request, text, left, head_ended))
						{
							result = request->server_result;
							goto done;
						}
					}
					else
						*head_ended = 1;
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

		// the unfinished line goes to the front; if only the rest of the reply is missing, that is the empty line with all that came after it
		if (request->head & k_head_open)
		{
			dword rest = text + left - line;
			request->used = rest;
			memmove(request->buffer, line, rest);
		}
	}
done:
	return result;
}
