// The programs that send datagrams: to one console, to everybody, through a router, and with all ways to wait and all options of a socket. programs.h says what such
// a program is.
#include "console.h"
#include "win32_values.h"
#include "programs.h"

// Sends to this console itself one datagram of each length from 1 to 32 bytes, and reads them only when all have come: so the library keeps them side by side.
static void send_all_small_lengths(dword handle, dword port)
{
	char sent[] = "a datagram of up to 32 characters";
	enum { k_longest = 32 };
	s_socket_address to = place(k_address_loopback, port), from;
	char read[k_longest];
	dword equal = 0;

	for (long length = 1; length <= k_longest; length++)
		sendto(handle, sent, length, 0, &to, sizeof(to));
	for (long length = 1; length <= k_longest; length++)
	{
		long size = sizeof(from);
		equal += recvfrom(handle, read, sizeof(read), 0, &from, &size) == length && memcmp(read, sent, length) == 0;
	}
	note("of %u datagrams with 1 to %u bytes so many come as they were sent: %u", k_longest, k_longest, equal);
}

// datagrams: the first console sends back what it gets. The second one first sends to itself, then to the first one, then to a machine that
// is not there.
void datagrams()
{
	s_socket_address from;
	start_here();
	dword handle = open_socket(SOCK_DGRAM, 5000, _plain);
	set_option(handle, SO_RCVTIMEO, 3000);
	if (first())
	{
		char data[2000];
		long size = sizeof(from), received;
		while ((received = recvfrom(handle, data, sizeof(data), 0, &from, &size)) >= 0)
		{
			note("%d bytes from %a", received, from.address);
			sendto(handle, data, received, 0, &from, sizeof(from));
		}
		note("nothing more, error %u", WSAGetLastError());
	}
	else
	{
		send_text(handle, "to myself", k_address_loopback, 5000);
		receive_text(handle, &from);
		send_all_small_lengths(handle, 5000);
		send_text(handle, "one", other_place(), 5000);
		send_text(handle, "two", other_place(), 5000);
		receive_text(handle, &from);
		receive_text(handle, &from);
		// the largest datagram, one that is larger, and an empty one
		static char large[k_datagram_data_limit + 1];
		for (dword i = 0; i < sizeof(large); i++)
			large[i] = (char)(i * 7);
		s_socket_address to = place(other_place(), 5000);
		result_of("the largest one", sendto(handle, large, k_datagram_data_limit, 0, &to, sizeof(to)));
		char back[k_datagram_data_limit];
		long size = sizeof(from);
		long received = recvfrom(handle, back, sizeof(back), 0, &from, &size);
		note("%d bytes come back, equal: %d", received, memcmp(back, large, sizeof(back)) == 0);
		result_of("one byte more", sendto(handle, large, sizeof(large), 0, &to, sizeof(to)));
		result_of("an empty one", sendto(handle, large, 0, 0, &to, sizeof(to)));
		result_of("it comes back", recvfrom(handle, back, sizeof(back), 0, &from, &size));
		send_text(handle, "nobody", ADDRESS(192, 0, 2, 77), 5000);
		receive_text(handle, &from);
	}
	closesocket(handle);
	stop_network();
}

// router: the second console is in another network, behind a router. Large datagrams come in pieces from there.
void router()
{
	s_socket_address from;
	if (first())
		start_at(k_first_console, k_router, k_name_server, 0);
	else
		start_at(k_far_console, k_far_router, k_name_server, 0);
	dword handle = open_socket(SOCK_DGRAM, 5000, _plain);
	set_option(handle, SO_RCVTIMEO, 5000);
	static char data[1300], back[1300];
	for (dword i = 0; i < sizeof(data); i++)
		data[i] = (char)(i * 13 + g_setup.role);
	long size = sizeof(from);
	if (first())
	{
		long received = recvfrom(handle, back, sizeof(back), 0, &from, &size);
		note("%d bytes from %a", received, from.address);
		sendto(handle, back, received, 0, &from, sizeof(from));
	}
	else
	{
		s_socket_address to = place(k_first_console, 5000);
		sendto(handle, data, sizeof(data), 0, &to, sizeof(to));
		long received = recvfrom(handle, back, sizeof(back), 0, &from, &size);
		note("%d bytes come back from %a, equal: %d", received, from.address, memcmp(back, data, sizeof(back)) == 0);
	}
	receive_text(handle, &from);
	closesocket(handle);
	stop_network();
}

// broadcast: a datagram to everybody, protected with the key that all consoles with this program have, and one without protection.
void broadcast()
{
	s_socket_address from;
	start_here();
	dword handle = open_socket(SOCK_DGRAM, 1001, _protected), plain = open_socket(SOCK_DGRAM, 5001, _plain);
	set_option(handle, SO_RCVTIMEO, 2000);
	set_option(plain, SO_RCVTIMEO, 2000);
	if (first())
		send_text(handle, "without the option", k_address_everybody, 1001);
	set_option(handle, SO_BROADCAST, 1);    // the receiver needs it, too
	set_option(plain, SO_BROADCAST, 1);
	if (first())
	{
		Sleep(500);
		send_text(handle, "to everybody", k_address_everybody, 1001);
		send_text(plain, "to everybody, plain", k_address_everybody, 5001);
	}
	else
	{
		receive_text(handle, &from);
		note("from %a", from.address);
		receive_text(plain, &from);
		note("from %a", from.address);
	}
	Sleep(1000);
	closesocket(handle);
	closesocket(plain);
	stop_network();
}

// Asks both sockets for each option, sets each, and asks again.
static void try_options(dword datagram, dword stream)
{
	static const struct { long option; dword value; } k_options[] = {
		{ SO_ACCEPTCONN, 1 }, { SO_REUSEADDR, 1 }, { SO_EXCLUSIVEADDRUSE, 0 }, { SO_BROADCAST, 1 }, { SO_LINGER, 5 << 16 | 1 /* on, for 5 seconds */ },
		{ SO_DONTLINGER, 1 }, { SO_SNDBUF, 3000 }, { SO_RCVBUF, 70000 }, { SO_SNDTIMEO, 700 }, { SO_RCVTIMEO, 800 }, { SO_TYPE, 1 },
		{ 0x1007, 1 }, { 0x9999, 1 } };          // the last two are options that the library does not have
	const dword handles[] = { datagram, stream };
	static const char *const k_kinds[] = { "datagrams", "stream" };
	for (long turn = 0; turn < 2; turn++)
	{
		for (dword i = 0; i < sizeof(k_options) / sizeof(k_options[0]); i++)
			for (long j = 0; j < 2; j++)
			{
				char value[4] = { 0x55, 0x55, 0x55, 0x55 };      // shows how many bytes are written
				long size = i % 3 == 0 && turn && k_options[i].option != SO_LINGER ? 1 : 4;       // some options have room in one byte, too
				long result = getsockopt(handles[j], SOL_SOCKET, k_options[i].option, value, &size);
				note("getsockopt %x of the %s: %d, size %d, %x", k_options[i].option, k_kinds[j], result, size, *(dword *)value);
			}
		for (dword i = 0; turn == 0 && i < sizeof(k_options) / sizeof(k_options[0]); i++)
			for (long j = 0; j < 2; j++)
			{
				note("option %x of the %s", k_options[i].option, k_kinds[j]);
				result_of("setsockopt", setsockopt(handles[j], SOL_SOCKET, k_options[i].option, &k_options[i].value, 4));
			}
	}
	// Turning reuse off clears the flag. A send buffer always holds at least one byte.
	for (long j = 0; j < 2; j++)
	{
		set_option(handles[j], SO_REUSEADDR, 0);
		set_option(handles[j], SO_SNDBUF, 0);
		dword reuse = 9, bytes = 9;
		long size = 4;
		getsockopt(handles[j], SOL_SOCKET, SO_REUSEADDR, (char *)&reuse, &size);
		size = 4;
		getsockopt(handles[j], SOL_SOCKET, SO_SNDBUF, (char *)&bytes, &size);
		note("reset %s: reuse %u, send %u", k_kinds[j], reuse, bytes);
		set_option(handles[j], SO_SNDBUF, 3000);
	}
	dword one = 1;
	result_of("TCP_NODELAY", setsockopt(stream, k_protocol_tcp, TCP_NODELAY, &one, 4));
	result_of("TCP_NODELAY for datagrams", setsockopt(datagram, k_protocol_tcp, TCP_NODELAY, &one, 4));
}

static s_buffer g_two_pieces[2] = { { 6, (byte *)"in two" }, { 7, (byte *)" pieces" } };        // of one datagram

// Gives a socket for datagrams an address of its own for the other side, sends without naming one, and takes the address away again.
static void send_to_a_fixed_address(dword datagram)
{
	s_socket_address to = place(k_address_loopback, 5000), nobody = place(0, 0);
	char text[64];
	dword bytes = 0;
	result_of("send without an address", send(datagram, "x", 1, 0));
	result_of("connect", connect(datagram, &to, sizeof(to)));
	result_of("WSASend", WSASend(datagram, g_two_pieces, 2, &bytes, 0, 0, 0));
	long received = recv(datagram, text, sizeof(text) - 1, 0);
	text[MAX(received, 0)] = 0;
	note("%u bytes sent, received '%s'", bytes, text);
	send(datagram, "longer than the room", 20, 0);
	result_of("a part of a datagram", recv(datagram, text, 6, 0));
	result_of("disconnect", connect(datagram, &nobody, sizeof(nobody)));
}

// Sets a one-byte send buffer and waits for each of two requests in turn.
static void send_by_requests(dword datagram)
{
	s_socket_address to = place(k_address_loopback, 5000);
	s_overlapped overlapped[2];
	dword one = 1, bytes = 0, flags;
	setsockopt(datagram, SOL_SOCKET, SO_SNDBUF, &one, 4);
	memset(overlapped, 0, sizeof(overlapped));
	for (long i = 0; i < 2; i++)
	{
		overlapped[i].event = kernel_make_event(NotificationEvent);
		result_of("WSASendTo", WSASendTo(datagram, g_two_pieces, 2, &bytes, 0, &to, sizeof(to), &overlapped[i], 0));
		result_of("its result", WSAGetOverlappedResult(datagram, &overlapped[i], &bytes, 1, &flags), 0);
		NtClose(overlapped[i].event);
	}
}

// Makes calls that fail: after the directions of a socket were closed, with a stream that is not connected, and for sockets that do not exist.
static void make_mistakes(dword datagram, dword stream)
{
	s_socket_address to = place(k_address_loopback, 5000);
	char text[64];
	result_of("closes one direction", shutdown(datagram, SD_SEND));
	result_of("sendto after that", sendto(datagram, (char *)"x", 1, 0, &to, sizeof(to)));
	result_of("closes the other one", shutdown(datagram, SD_RECEIVE));
	result_of("recv after that", recv(datagram, text, sizeof(text), 0));
	result_of("shutdown of a stream that is not connected", shutdown(stream, SD_BOTH));
	result_of("bind once more", bind(stream, &to, sizeof(to)));
	result_of("no such family", socket(5, SOCK_STREAM, 0));
	result_of("no such type", socket(AF_INET, 3, 0));
	// every type with every protocol: 0 leaves it open, and the last one of each does not exist
	static const long k_types[] = { 0, SOCK_STREAM, SOCK_DGRAM, 5 }, k_protocols[] = { 0, k_protocol_tcp, k_protocol_udp, k_protocol_split, 99 };
	for (dword i = 0; i < sizeof(k_types) / sizeof(k_types[0]); i++)
		for (dword j = 0; j < sizeof(k_protocols) / sizeof(k_protocols[0]); j++)
		{
			dword handle = socket(AF_INET, k_types[i], k_protocols[j]), one = 1, size = sizeof(one);
			note("type %u with protocol %u: %u", k_types[i], k_protocols[j], handle != INVALID_SOCKET);
			if (handle == INVALID_SOCKET)
				continue;
			// only a stream has to be connected before
			result_of("closes one direction", shutdown(handle, SD_SEND));
			closesocket(handle);
		}
}

// options: what can be set for a socket and asked of it, and the calls that no other run uses. The console talks to itself.
void options()
{
	start_here();
	dword datagram = open_socket(SOCK_DGRAM, 5000, _protected), stream = open_socket(SOCK_STREAM, 0, _protected);
	// The last part of an Internet address fills the remaining bytes.
	static const char *const names[] = { "192.0.2.1", " 0300.0.0x201 ", "192.513", "0xC0000201", "0", "1..2", "0x", "1.2.3.4.5" };
	for (dword i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		note("address of '%s': %a", names[i], inet_addr(names[i]));
	try_options(datagram, stream);
	send_to_a_fixed_address(datagram);
	send_by_requests(datagram);
	make_mistakes(datagram, stream);
	closesocket(datagram);
	closesocket(stream);
	stop_network();
}

// waits: the ways in which a call can wait, or not. The second console sends at given moments.
void waits()
{
	start_here();
	dword handle = open_socket(SOCK_DGRAM, 5000, _plain);
	s_socket_address from = place(k_first_console, 5000);
	if (!first())
	{
		Sleep(2000);
		send_text(handle, "for the request", k_first_console, 5000);
		Sleep(2000);
		send_text(handle, "for select", k_first_console, 5000);
		Sleep(3000);
	}
	else
	{
		char text[64];
		long size = sizeof(from);
		dword on = 1, bytes = 0, flags = 0;
		// a call that does not wait
		ioctlsocket(handle, FIONBIO, &on);
		result_of("without waiting", recvfrom(handle, text, sizeof(text), 0, &from, &size));
		// a request that goes on by itself
		s_overlapped overlapped;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.event = kernel_make_event(NotificationEvent);
		s_buffer buffer = { sizeof(text), (byte *)text };
		result_of("a request", WSARecv(handle, &buffer, 1, &bytes, &flags, &overlapped, 0));
		result_of("is it done?", WSAGetOverlappedResult(handle, &overlapped, &bytes, 0, &flags), 0);
		result_of("a second one", recvfrom(handle, text, sizeof(text), 0, &from, &size));
		result_of("waits for it", WSAGetOverlappedResult(handle, &overlapped, &bytes, 1, &flags), 0);
		text[bytes] = 0;
		note("'%s'", text);
		// select, and how much can be read
		s_fd_set read = { 1, { handle } };
		s_wait limit = { 0, 500000 };
		result_of("select, half a second", select(0, &read, 0, 0, &limit));
		read.count = 1;
		limit.seconds = 5;
		result_of("select, five seconds", select(0, &read, 0, 0, &limit));
		ioctlsocket(handle, FIONREAD, &bytes);
		note("%u bytes can be read", bytes);
		receive_text(handle, &from);
		// a request that is canceled
		memset(&overlapped, 0, sizeof(dword) * 4);
		result_of("a request", WSARecv(handle, &buffer, 1, &bytes, &flags, &overlapped, 0));
		result_of("canceled", cancel_socket_requests(handle));
		result_of("its result", WSAGetOverlappedResult(handle, &overlapped, &bytes, 1, &flags), 0);
		NtClose(overlapped.event);
	}
	closesocket(handle);
	stop_network();
}
