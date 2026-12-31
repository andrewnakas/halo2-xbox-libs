// The program of the run `web_heads`: writes the heads of web requests and reads those of answers, with the functions of web_request_head.cpp. The
// made-up server of native/xonline/tests/texts.py reads the heads and gives the answers.
#include "made_up_service.h"

const dword k_get_http_1_0 = 0x4000000;                // a flag of s_request that only src/xonline/web_request_head.cpp has

// Lets the server read a head, and notes what it has understood.
static void show(const char *what, long result, const char *head, dword size)
{
	char read[300];
	dword answer = ask_server(k_text_port, head, size, read, sizeof(read) - 1);
	read[answer] = 0;
	note("%s: %x, %u bytes: %s", what, result, size, read);
}

// Reads an answer that comes in pieces of `piece` bytes. `reply_size`: how many bytes of the content go to a buffer of their own.
static void read_answer(const char *name, dword piece, dword reply_size)
{
	static byte text[0x400], buffer[0x400];
	static byte room[sizeof(s_web_request)];
	s_web_request *request = (s_web_request *)room;
	byte reply[16];
	dword size = ask_server(k_text_port, name, strlen(name), text, sizeof(text));
	long ended = 0, result = 0;
	memset(room, 0, sizeof(room));
	request->address.service = k_service_matches;
	request->method = 1;
	request->buffer = buffer;
	request->buffer_size = sizeof(buffer);
	request->head = k_head_reading;
	request->flags = k_request_size_unknown;
	if (reply_size != 0)
	{
		request->flags |= k_request_fills_reply;
		request->reply = reply;
		request->reply_size = reply_size;
	}
	dword at = 0;
	while (at < size && !ended && result == 0)
	{
		dword part = size - at < piece ? size - at : piece;
		memcpy(buffer + request->used, text + at, part);
		at += part;
		result = g_online.web_request_read_head(request, part, &ended);
	}
	note("%s: %x, ended %u after %u bytes, status %u, error %x", name, result, ended, at, request->status, request->server_result);
	note("size %u, is it known: %u, from %x %x, now %x %x", (dword)request->total, (request->flags & k_request_size_unknown) == 0, request->modified.high,
		request->modified.low, request->date.high, request->date.low);
	note_bytes("the reply", reply, request->reply_used);
	note_bytes("the content so far", buffer, request->used);
}

void web_heads()
{
	static const char k_more[] = "X-More: something\r\n";
	char head[400];
	int64 now;
	start_at(ADDRESS(192, 0, 2, 1), 0, 0, 0);
	start_client();
	GetSystemTimeAsFileTime(&now);

	dword size = sizeof(head);
	long result = g_online.web_request_print_get(k_service_matches, "/a/file", ADDRESS(192, 0, 2, 9), head, &size, 0, 0, 0, 0, 0);
	show("asks for a file", result, head, size);
	size = sizeof(head);
	result = g_online.web_request_print_get(k_service_matches, "/a/file", ADDRESS(192, 0, 2, 9), head, &size, k_more, sizeof(k_more) - 1, (s_time *)&now,
		1234567890, k_get_without_host);
	show("asks for the rest of it", result, head, size);
	size = sizeof(head);
	result = g_online.web_request_print_get(k_service_matches, "/a/file", ADDRESS(192, 0, 2, 9), head, &size, 0, 0, 0, 0, k_get_http_1_0);
	show("asks a server for the older protocol", result, head, size);
	size = sizeof(head);
	result = g_online.web_request_print_post(k_service_matches, "/a/page", 0, head, &size, k_more, sizeof(k_more) - 1, 0x300000000LL, k_post_http_1_1);
	show("sends something", result, head, size);
	size = 100;
	result = g_online.web_request_print_post(k_service_matches, "/a/page", 0, head, &size, 0, 0, 5, 0);
	note("too little room: %x, %u bytes are needed", result, size);

	read_answer("good answer", 1000, 0);
	read_answer("good answer", 7, 0);
	read_answer("good answer", 1000, 8);
	read_answer("bad answer", 50, 0);
	// what the answers say about the next calls of this method
	s_method *method = &g_online_service_methods[k_service_matches - 1]->methods[1];
	note("the next call after %u milliseconds, flags %x", method->delay, method->flags);

	static const char *const k_links[] = { "192.0.2.5:99", "192.0.2.5", "192.0.2.300", "a.name" };
	for (dword i = 0; i < 4; i++)
	{
		dword address;
		word port;
		result = g_online.web_url_read_address(k_links[i], strlen(k_links[i]), &address, &port);
		note("%s: %x, %a port %u", k_links[i], result, address, port);
	}
	stop_client();
	stop_network();
}
