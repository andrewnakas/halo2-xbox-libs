// The programs of the runs. Each uses the network as a game does, by the public functions (network_functions.h), and notes what it sees; the test
// looks at these notes. native/xnet/tests/test_xnet.py has a function of the same name for each, which says what is on the cable around it. Begin with
// run_program at the end, which finds the program by the name of the run. In a run with two consoles both have the same program, and g_setup.role tells
// them apart: 0 is the first one.
#include "console.h"
#include "win32_values.h"
#include "programs.h"
#include "start_parameters.h"

extern "C" int __cdecl _strnicmp(const char *, const char *, unsigned int);

// ---- addresses, all from the three networks that are set apart for examples (RFC 5737). The consoles have 192.0.2.1 and 192.0.2.2, the name server
// 192.0.2.53; with a router the second console is 198.51.100.2

static const dword k_first_console = ADDRESS(192, 0, 2, 1);
static const dword k_second_console = ADDRESS(192, 0, 2, 2);
static const dword k_name_server = ADDRESS(192, 0, 2, 53);
static const dword k_name_server_silent = ADDRESS(192, 0, 2, 54);    // no machine has this one
static const dword k_far_console = ADDRESS(198, 51, 100, 2);
static const dword k_router = ADDRESS(192, 0, 2, 254), k_far_router = ADDRESS(198, 51, 100, 254);

bool first() { return g_setup.role == 0; }
static dword own_place() { return first() ? k_first_console : k_second_console; }
static dword other_place() { return first() ? k_second_console : k_first_console; }

static s_socket_address place(dword address, word port)
{
	s_socket_address result;
	memset(&result, 0, sizeof(result));
	result.family = AF_INET;
	result.port = htons(port);
	result.address = address;
	return result;
}

// Notes the result of a call, and the error if it has failed: `failure` is the result that says so. Returns the result.
static long result_of(const char *call, long result, long failure = SOCKET_ERROR)
{
	if (result == failure)
		note("%s: %d, error %u", call, result, WSAGetLastError());
	else
		note("%s: %d", call, result);
	return result;
}

// ---- starting and stopping

// Starts the network and the sockets. `flags`: k_parameters_...
void start_network(byte flags)
{
	const word k_version = 0x202;      // 2.2 of Windows Sockets
	s_parameters parameters = k_start_parameters;
	s_version version;
	parameters.flags = flags;
	long result = XNetStartup(&parameters);
	if (result == 0)
		result = WSAStartup(k_version, &version);
	if (result != 0)
		note("the network does not start: %d", result);
	g_client.network_set_client(&g_client);
}

static void note_block(const char *name, dword size) { note("still in use: %u bytes, %s", size, name); }

// Ends the network, and notes if it has left any memory behind.
void stop_network()
{
	dword blocks, bytes;
	if (WSACleanup() != 0 || XNetCleanup() != 0)
		note("the network does not stop");
	kernel_count_memory(&blocks, &bytes);
	note("stopped; blocks of memory still in use: %u", blocks);
	kernel_name_blocks(note_block);
}

// Waits until the search for an address has ended, and notes what it has found.
void wait_for_address()
{
	s_console_address own;
	s_network_state state;
	dword result;
	while ((result = XNetGetTitleXnAddr(&own)) == 0)
		Sleep(100);
	network_get_state(&state);
	note("address %a, mask %a, router %a, name server %a, kind %x, state %x", own.address, state.mask, state.routers[0], state.name_servers[0], result,
		state.link_state);
}

// Starts the network with settings of its own, not with those on the disk. `flags`: k_configure_...
static void start_with(const s_settings *settings, dword flags)
{
	start_network(k_parameters_no_settings);
	network_configure(settings, flags);
	wait_for_address();
}

// Starts the network with a fixed address. `flags`: with 0 nothing is searched for.
void start_at(dword address, dword router, dword name_server, dword second_name_server, dword flags)
{
	s_settings settings;
	memset(&settings, 0, sizeof(settings));
	settings.ways = k_ways_fixed_address | k_ways_fixed_name_servers;
	settings.address = address;
	settings.mask = ADDRESS(255, 255, 255, 0);
	settings.router = router;
	settings.name_servers[0] = name_server;
	settings.name_servers[1] = second_name_server;
	start_with(&settings, flags);
}

// Starts the network with an address that a DHCP server lends.
void start_with_a_lease()
{
	start_network(0);
	wait_for_address();
}

// Starts the network with the usual address of this console.
static void start_here()
{
	start_at(own_place(), k_router, k_name_server, 0);
}

// ---- sockets

// Makes a socket for datagrams or for a stream, and gives it a port, 0 = any that is free. Returns its handle.
dword open_socket(long type, word port, e_protection protection)
{
	dword handle = socket(AF_INET, type, 0);
	if (protection == _plain)     // the address of the client itself is the proof that we may ask for this
		setsockopt(handle, SOL_SOCKET, k_option_plain, &g_client, k_option_plain_size);
	s_socket_address own = place(0, port);
	if (handle == INVALID_SOCKET || bind(handle, &own, sizeof(own)) != 0)
		note("no socket at port %u: %u", port, WSAGetLastError());
	return handle;
}

// Sets an option of a socket, and notes if that fails.
void set_option(dword handle, long option, long value)
{
	if (setsockopt(handle, SOL_SOCKET, option, &value, sizeof(value)) != 0)
		note("option %x: %u", option, WSAGetLastError());
}

// Sends a text as a datagram.
void send_text(dword handle, const char *text, dword address, word port)
{
	s_socket_address to = place(address, port);
	long sent = sendto(handle, (char *)text, strlen(text), 0, &to, sizeof(to));
	if (sent != (long)strlen(text))
		note("sendto gives %d, error %u", sent, WSAGetLastError());
}

// Waits for a datagram and notes it as text. Returns its size, or SOCKET_ERROR; `from` gets the sender.
long receive_text(dword handle, s_socket_address *from)
{
	char text[256];
	long size = sizeof(*from);
	long received = recvfrom(handle, text, sizeof(text) - 1, 0, from, &size);
	if (received == SOCKET_ERROR)
	{
		note("nothing received, error %u", WSAGetLastError());
		return received;
	}
	text[received] = 0;
	note("'%s' from port %u", text, htons(from->port));
	return received;
}

// ---- the runs

// address: a console gets an address, keeps it for a while, and gives everything back.
static void address()
{
	start_network(k_parameters_choose_without_dhcp);
	wait_for_address();
	Sleep(3000);
	stop_network();
}

// lease: as `address`, then the console starts once more and may use the lease of the first time.
static void lease()
{
	address();
	Sleep(1000);
	start_network(k_parameters_choose_without_dhcp);
	wait_for_address();
	Sleep(700000);                // the half of the lease: it has to be renewed
	wait_for_address();
	stop_network();
}

// lease_ends: goes on for longer than the address was lent.
static void lease_ends()
{
	start_network(k_parameters_choose_without_dhcp);
	wait_for_address();
	Sleep(1300000);               // the lease is for 20 minutes, 1,200,000
	wait_for_address();
	stop_network();
}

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
static void datagrams()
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
static void router()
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

enum { k_short_stream = 10000, k_long_stream = 150000 };    // bytes each way. The short one fits into the window at once, the long one does not
static byte stream_byte(dword role, dword i) { return (byte)(i * 7 + (i >> 8) + role * 100); }

// Sends `bytes` bytes and receives as many, both at the same time, with a socket whose calls do not wait. Returns true if the stream did not end
// before that.
static bool exchange(dword handle, dword bytes)
{
	dword on = 1, sent = 0, received = 0, wrong = 0;
	ioctlsocket(handle, FIONBIO, &on);
	while (sent < bytes || received < bytes)
	{
		s_fd_set read = { 1, { handle } }, write = { sent < bytes, { handle } };
		s_wait limit = { 60, 0 };
		if (select(0, &read, &write, 0, &limit) <= 0)
		{
			note("nothing goes on: %u sent, %u received", sent, received);
			return false;
		}
		if (read.count)
		{
			byte data[700];
			long count = recv(handle, (char *)data, sizeof(data), 0);
			if (count <= 0)
			{
				note("the stream ends after %u bytes, with %d, error %u", received, count, count < 0 ? WSAGetLastError() : 0);
				return false;
			}
			for (long i = 0; i < count; i++, received++)
				wrong += data[i] != stream_byte(1 - g_setup.role, received);
		}
		if (write.count)
		{
			byte data[1100];
			dword count = MIN(sizeof(data), bytes - sent);
			for (dword i = 0; i < count; i++)
				data[i] = stream_byte(g_setup.role, sent + i);
			long taken = send(handle, (const char *)data, count, 0);
			if (taken > 0)
				sent += taken;
			else
				note("send: %d, error %u", taken, WSAGetLastError());
		}
	}
	on = 0;
	ioctlsocket(handle, FIONBIO, &on);
	note("%u bytes sent and %u received, %u of them wrong", sent, received, wrong);
	return true;
}

// Notes how a stream ends that the other side closes, or closes it first.
static void end_stream(dword handle, bool close_first)
{
	char data[16];
	if (close_first)
	{
		result_of("closes", shutdown(handle, SD_SEND));
		result_of("the other side has closed, too", recv(handle, data, sizeof(data), 0));
	}
	else
	{
		result_of("the other side has closed", recv(handle, data, sizeof(data), 0));
		result_of("closes, too", shutdown(handle, SD_SEND));
	}
	closesocket(handle);
}

// Makes a stream: the first console waits for the other one, which connects. Returns the socket, 0 after an error. `address`: of the first one.
static dword make_stream(e_protection protection, dword address)
{
	dword handle = open_socket(SOCK_STREAM, first() ? 6000 : 0, protection);
	s_socket_address other;
	if (!first())
	{
		other = place(address, 6000);
		if (connect(handle, &other, sizeof(other)) == 0)
		{
			note("connected");
			return handle;
		}
		note("connect: error %u", WSAGetLastError());
		closesocket(handle);
		return 0;
	}
	stream_listen(handle, 4);
	set_option(handle, SO_RCVTIMEO, 60000);
	dword child = stream_accept(handle, &other);
	if (child == INVALID_SOCKET)
	{
		note("nobody connects: error %u", WSAGetLastError());
		closesocket(handle);
		return 0;
	}
	note("a connection from %a", other.address);
	closesocket(handle);
	return child;
}

static void stream_between(dword bytes, bool first_closes)
{
	start_here();
	Sleep(first() ? 0 : 500);
	dword handle = make_stream(_plain, k_first_console);
	if (handle != 0 && exchange(handle, bytes))
		end_stream(handle, first() == first_closes);
	Sleep(90000);                 // the side that has closed first waits a minute for late packets
	stop_network();
}

// stream: ten thousand bytes each way at the same time; the console that has connected closes first.
static void stream() { stream_between(k_short_stream, false); }

// stream_ended_by_first: the same, but the console that has taken the connection closes first.
static void stream_ended_by_first() { stream_between(k_short_stream, true); }

// long_stream: so many bytes that both sides have to wait for each other.
static void long_stream() { stream_between(k_long_stream, false); }

// one_way_stream: the second console only sends, in large pieces, and closes. The first one only receives, and begins with that late.
static void one_way_stream()
{
	static char data[4000];
	start_here();
	Sleep(first() ? 0 : 500);
	dword handle = make_stream(_plain, k_first_console), bytes = 0;
	if (handle != 0 && !first())
	{
		for (long taken = 1; bytes < 40000 && taken > 0; bytes += MAX(taken, 0))
			taken = send(handle, data, MIN(sizeof(data), 40000 - bytes), 0);
		note("%u bytes sent", bytes);
		result_of("closes", shutdown(handle, SD_SEND));
		Sleep(5000);              // most of it still has to go out
	}
	else if (handle != 0)
	{
		Sleep(3000);
		for (;;)
		{
			s_fd_set read = { 1, { handle } };
			s_wait limit = { 20, 0 };
			if (result_of("select", select(0, &read, 0, 0, &limit)) != 1)
				break;
			long count = recv(handle, data, sizeof(data), 0);
			if (count <= 0)
				break;
			bytes += count;
		}
		note("%u bytes received", bytes);
	}
	if (handle != 0)
		closesocket(handle);
	Sleep(1000);
	stop_network();
}

// refused: nobody listens at the port. The first console answers with a reset only through a socket that may talk without protection.
static void refused()
{
	start_here();
	dword handle = open_socket(SOCK_STREAM, first() ? 6000 : 0, _plain);
	if (!first())
	{
		s_socket_address other = place(k_first_console, 6000);
		result_of("connect", connect(handle, &other, sizeof(other)));
	}
	Sleep(30000);
	closesocket(handle);
	stop_network();
}

// broadcast: a datagram to everybody, protected with the key that all consoles with this program have, and one without protection.
static void broadcast()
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

// What the first console tells everybody, so that others can connect: its address, and a key with its id.
struct s_announcement
{
	s_console_address console;
	s_block8 key_id;
	byte key[k_key_size];
};

// Makes a key and announces it, or waits for the announcement and takes the key. Returns, on the second console, the made-up address of the first.
static dword agree_on_key(s_block8 *key_id)
{
	s_announcement announcement;
	dword handle = open_socket(SOCK_DGRAM, 1001, _protected), address = 0;
	set_option(handle, SO_BROADCAST, 1);
	if (first())
	{
		XNetCreateKey(&announcement.key_id, announcement.key);
		note("XNetRegisterKey: %d", XNetRegisterKey(&announcement.key_id, announcement.key));
		XNetGetTitleXnAddr(&announcement.console);
		Sleep(500);
		s_socket_address to = place(k_address_everybody, 1001);
		sendto(handle, (char *)&announcement, sizeof(announcement), 0, &to, sizeof(to));
	}
	else
	{
		s_socket_address from;
		long size = sizeof(from);
		result_of("an announcement", recvfrom(handle, (char *)&announcement, sizeof(announcement), 0, &from, &size));
		note("XNetRegisterKey: %d", XNetRegisterKey(&announcement.key_id, announcement.key));
		note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&announcement.console, &announcement.key_id, &address));
	}
	closesocket(handle);
	*key_id = announcement.key_id;
	return address;
}

// secure: two consoles agree on a key and open a channel with the first datagram. Then datagrams go both ways through it.
static void secure()
{
	s_block8 key_id;
	s_socket_address from;
	start_here();
	dword address = agree_on_key(&key_id);
	dword handle = open_socket(SOCK_DGRAM, 1000, _protected);
	set_option(handle, SO_RCVTIMEO, 15000);
	if (first())
	{
		if (receive_text(handle, &from) != SOCKET_ERROR)
		{
			s_console_address console;
			s_block8 id;
			note("XNetInAddrToXnAddr: %d", XNetInAddrToXnAddr(from.address, &console, &id));
			note("it is %a, the same key: %d, state %d", console.address, memcmp(&id, &key_id, sizeof(id)) == 0, XNetGetConnectStatus(from.address));
			send_text(handle, "welcome", from.address, 1000);
			receive_text(handle, &from);
			send_text(handle, "a longer text, of which each block looks different after encryption", from.address, 1000);
		}
	}
	else
	{
		note("state before: %d", XNetGetConnectStatus(address));
		send_text(handle, "hello", address, 1000);
		note("state now: %d", XNetGetConnectStatus(address));
		receive_text(handle, &from);
		note("from the same: %d, state %d", from.address == address, XNetGetConnectStatus(address));
		send_text(handle, "here I am", address, 1000);
		receive_text(handle, &from);
	}
	Sleep(50000);                 // long enough for messages that only say that the console is still there
	if (!first())
	{
		note("XNetUnregisterInAddr: %d", XNetUnregisterInAddr(address));
		note("state: %d", XNetGetConnectStatus(address));
		Sleep(1000);
	}
	else
	{
		Sleep(500);
		note("state at the end: %d", XNetGetConnectStatus(from.address));
	}
	closesocket(handle);
	note("XNetUnregisterKey: %d", XNetUnregisterKey(&key_id));
	stop_network();
}

// A key that both consoles know from the start, and its id, whose first byte says that it is for a local network (KEY_KIND in xnet.h).
static const s_block8 k_known_key_id = { 0x04030201, 0x08070605 };
static const byte k_known_key[k_key_size] = { 'm', 'a', 'd', 'e', ' ', 'u', 'p' };

// Registers that key. Returns the other console as that one would tell it: all but the addresses is the same here.
static s_console_address know_each_other()
{
	s_console_address other;
	XNetGetTitleXnAddr(&other);
	other.address = other_place();
	other.mac.bytes[5] = first() ? 2 : 1;
	XNetRegisterKey(&k_known_key_id, k_known_key);
	return other;
}

// secure_at_once: both consoles know the key and each other already, and ask for the channel at the same moment.
static void secure_at_once()
{
	s_socket_address from;
	dword address;
	start_here();
	s_console_address other = know_each_other();
	note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&other, &k_known_key_id, &address));
	dword handle = open_socket(SOCK_DGRAM, 1000, _protected);
	set_option(handle, SO_RCVTIMEO, 5000);
	send_text(handle, first() ? "from the first" : "from the second", address, 1000);
	receive_text(handle, &from);
	note("from the same: %d, state %d", from.address == address, XNetGetConnectStatus(address));
	send_text(handle, "once more", address, 1000);
	receive_text(handle, &from);
	Sleep(1000);
	closesocket(handle);
	stop_network();
}

// voices: two consoles open a channel, and then each sends what the test gives it, a datagram for each piece, and notes what comes. An empty piece ends it.
static void voices()
{
	s_block8 key_id;
	s_socket_address from;
	char data[k_most_from_test];
	start_here();
	dword address = agree_on_key(&key_id);
	dword handle = open_socket(SOCK_DGRAM, 1000, _protected);
	set_option(handle, SO_RCVTIMEO, 15000);
	if (first())
	{
		receive_text(handle, &from);
		address = from.address;
	}
	else
		send_text(handle, "hello", address, 1000);
	dword on = 1;
	ioctlsocket(handle, FIONBIO, &on);
	for (;; Sleep(5))
	{
		s_socket_address to = place(address, 1000);
		long size, from_size = sizeof(from);
		while ((size = take_from_test(data)) > 0)
			if (sendto(handle, data, size, 0, &to, sizeof(to)) != size)
				note("sendto fails, error %u", WSAGetLastError());
		if (size == 0)
			break;
		while ((size = recvfrom(handle, data, sizeof(data), 0, &from, &from_size)) > 0)
			note_bytes("a voice", data, size);
	}
	closesocket(handle);
	note("XNetUnregisterKey: %d", XNetUnregisterKey(&key_id));
	stop_network();
}

// secure_stream: a stream through a channel, ten thousand bytes each way.
static void secure_stream()
{
	s_block8 key_id;
	start_here();
	dword address = agree_on_key(&key_id);
	dword handle = make_stream(_protected, address);
	if (handle != 0 && exchange(handle, k_short_stream))
		end_stream(handle, !first());
	Sleep(90000);
	stop_network();
}

// split: datagrams of which the program wants a part to be readable: the first two bytes say how many are encrypted.
static void split()
{
	s_block8 key_id;
	s_socket_address from;
	start_here();
	dword address = agree_on_key(&key_id);
	dword handle = socket(AF_INET, SOCK_DGRAM, k_protocol_split);
	s_socket_address own = place(0, 1200);
	bind(handle, &own, sizeof(own));
	set_option(handle, SO_RCVTIMEO, 5000);
	static const word k_secret_sizes[] = { 11, 0, 30, 8 };    // of 30 bytes after the size: a part, nothing, all, one block
	for (dword i = 0; i < sizeof(k_secret_sizes) / sizeof(k_secret_sizes[0]); i++)
	{
		struct { word secret; char text[30]; } data;
		if (!first())
		{
			data.secret = k_secret_sizes[i];
			memcpy(data.text, "secret and clear, side by side", sizeof(data.text));
			s_socket_address to = place(address, 1200);
			result_of("sendto", sendto(handle, (char *)&data, sizeof(data), 0, &to, sizeof(to)));
			continue;
		}
		long size = sizeof(from);
		long received = recvfrom(handle, (char *)&data, sizeof(data), 0, &from, &size);
		note("%d bytes, %u of them secret, equal: %d", received, data.secret, received > 2 && memcmp(data.text, "secret and clear, side by side", received - 2) == 0);
	}
	Sleep(1000);
	closesocket(handle);
	stop_network();
}

// Asks for the address of a name, waits for the answer and notes it.
static void look_up(const char *name)
{
	s_lookup_result *result;
	HANDLE event = kernel_make_event(SynchronizationEvent);
	long error = network_start_lookup(name, event, &result);
	if (error != 0)
		note("%s: %d", name, error);
	else
	{
		WaitForSingleObject(event, 0xffffffff);
		note("%s: status %u, %u addresses, %a", name, result->status, result->count, result->addresses[0]);
		network_free_lookup(result);
	}
	NtClose(event);
}

// names: asks a name server for names of which it knows some (NAMES in test_xnet.py).
static void names()
{
	static const char *const k_names[] = { "console.example", "Alias.Example", "nobody.example", "silence.example", "no..name" };
	start_at(own_place(), k_router, k_name_server, k_name_server_silent);
	for (dword i = 0; i < sizeof(k_names) / sizeof(k_names[0]); i++)
		look_up(k_names[i]);
	stop_network();
}

// ppp: connects by PPP over Ethernet with name and password, looks up a name, and keeps the connection for five minutes.
static void ppp()
{
	s_settings settings;
	memset(&settings, 0, sizeof(settings));
	settings.ways = k_ways_ppp;
	memcpy(settings.ppp_user, "player", 6);
	memcpy(settings.ppp_password, "made up", 7);
	start_with(&settings, 0);
	look_up("console.example");
	for (long i = 0; i < 5; i++)
	{
		s_console_address own;
		Sleep(60000);
		dword kind = XNetGetTitleXnAddr(&own);
		note("after %u minutes: %a, kind %x", i + 1, own.address, kind);
	}
	stop_network();
}

// ppp_offers: only makes a list of the PPP servers, as the settings of the console do.
static void ppp_offers()
{
	s_settings settings;
	s_network_state state;
	memset(&settings, 0, sizeof(settings));
	settings.ways = k_ways_ppp;
	start_with(&settings, k_configure_test | k_configure_collect_servers);
	network_get_state(&state);
	note("%u offers", state.offer_count);
	for (dword i = 0; i < state.offer_count; i++)
	{
		const s_ppp_offer *offer = &state.offers[i];
		const char *service = offer->services[0];
		note("%s: %u services, '%s'", offer->name, offer->service_count, service);
	}
	stop_network();
}

// tested_address: tests a fixed address as the settings of the console do: is it free, is the router there. Meanwhile it answers echo requests.
static void tested_address()
{
	start_at(k_first_console, k_router, k_name_server, 0, k_configure_test | k_configure_answer_echo);
	Sleep(20000);
	stop_network();
}

// informed: has a fixed address, and asks a DHCP server only for the name servers. The settings also give it another hardware address.
static void informed()
{
	s_settings settings;
	memset(&settings, 0, sizeof(settings));
	static const s_mac k_other_mac = { { 2, 0x50, 0xf2, 7, 7, 7 } };
	settings.ways = k_ways_fixed_address | k_ways_own_mac;
	settings.mac = k_other_mac;
	settings.address = k_first_console;
	settings.mask = ADDRESS(255, 255, 255, 0);
	settings.router = k_router;
	start_with(&settings, 0);
	stop_network();
}

// redirect: sends to a machine in another network, again and again. The router names a better one.
static void redirect()
{
	start_here();
	dword handle = open_socket(SOCK_DGRAM, 5000, _plain);
	for (long i = 0; i < 3; i++)
	{
		send_text(handle, "far away", ADDRESS(203, 0, 113, 1), 5000);
		Sleep(1000);
	}
	closesocket(handle);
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

// Sends by two requests that have to wait, because only one byte may be under way.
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
	result_of("type and protocol do not fit", socket(AF_INET, SOCK_STREAM, k_protocol_udp));
}

// options: what can be set for a socket and asked of it, and the calls that no other run uses. The console talks to itself.
static void options()
{
	start_here();
	dword datagram = open_socket(SOCK_DGRAM, 5000, _protected), stream = open_socket(SOCK_STREAM, 0, _protected);
	try_options(datagram, stream);
	send_to_a_fixed_address(datagram);
	send_by_requests(datagram);
	make_mistakes(datagram, stream);
	closesocket(datagram);
	closesocket(stream);
	stop_network();
}

// cable: a stream while the test pulls the cable out and puts it in again.
static void cable()
{
	start_here();
	Sleep(first() ? 0 : 500);
	dword handle = make_stream(_plain, k_first_console);
	for (long i = 0; handle != 0 && i < 40 + first(); i++)    // the first one also sees the end
	{
		char text[32];
		if (first())
		{
			long count = recv(handle, text, sizeof(text), 0);
			if (count <= 0)
			{
				note("recv: %d, error %u", count, count < 0 ? WSAGetLastError() : 0);
				break;
			}
			note("%d bytes, the first is %u", count, text[0]);
		}
		else
		{
			memset(text, i, sizeof(text));
			long count = send(handle, text, sizeof(text), 0);
			if (count <= 0)
			{
				note("send: %d, error %u", count, WSAGetLastError());
				break;
			}
			Sleep(1000);
		}
	}
	if (handle != 0)
		closesocket(handle);
	stop_network();
}

// waits: the ways in which a call can wait, or not. The second console sends at given moments.
static void waits()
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

// probes: the second console measures the way to the first one, which also tells something about itself; then once more, with fewer bits a second.
static void probes()
{
	start_here();
	s_console_address other = know_each_other();
	if (first())
	{
		note("XNetQosListen: %d", XNetQosListen(&k_known_key_id, "a game for four", 15, 0, k_listen_enable | k_listen_set_data));
		Sleep(20000);
		note("XNetQosListen: %d", XNetQosListen(&k_known_key_id, 0, 0, 0, k_listen_stop));
	}
	else
	{
		static const struct { dword answers, bits_per_second; } k_measurements[] = { { 8, 0 /* the usual rate */ }, { 3, 2000 } };
		const s_console_address *consoles[1] = { &other };
		const s_block8 *ids[1] = { &k_known_key_id };
		const void *keys[1] = { k_known_key };
		s_probe_results *results;
		HANDLE event = kernel_make_event(SynchronizationEvent);
		Sleep(500);
		for (long i = 0; i < 2; i++)
		{
			note("XNetQosLookup: %d", XNetQosLookup(1, consoles, ids, keys, 0, 0, 0, k_measurements[i].answers, k_measurements[i].bits_per_second, 0, event,
				&results));
			while (results->pending != 0)
				WaitForSingleObject(event, 0xffffffff);
			const s_quality *quality = &results->targets[0];
			note("flags %x, %u sent, %u received, %u bytes of data, %u and %u ms", quality->flags, quality->sent, quality->received, quality->data_size,
				quality->best_time, quality->middle_time);
			note("bits per second: %u there, %u back", quality->up_rate, quality->down_rate);
			XNetQosRelease(results);
		}
		NtClose(event);
	}
	stop_network();
}

// calculations: calls what only computes, see calculations.cpp.
static void calculations_with_network()
{
	start_here();
	calculations();
	stop_network();
}

static const struct s_program { const char *name; void (*function)(); } g_programs[] = {      // the name is that of the run
	{ "address", address },
	{ "lease", lease },
	{ "lease_ends", lease_ends },
	{ "datagrams", datagrams },
	{ "router", router },
	{ "stream", stream },
	{ "stream_ended_by_first", stream_ended_by_first },
	{ "long_stream", long_stream },
	{ "one_way_stream", one_way_stream },
	{ "refused", refused },
	{ "broadcast", broadcast },
	{ "secure", secure },
	{ "secure_at_once", secure_at_once },
	{ "voices", voices },
	{ "secure_stream", secure_stream },
	{ "split", split },
	{ "names", names },
	{ "ppp", ppp },
	{ "ppp_offers", ppp_offers },
	{ "tested_address", tested_address },
	{ "informed", informed },
	{ "redirect", redirect },
	{ "options", options },
	{ "cable", cable },
	{ "waits", waits },
	{ "probes", probes },
	{ "calculations", calculations_with_network },
	{ "kernel_ciphers", cipher_examples },
	{ "leftovers", leftovers },
	{ "online", online },
	{ "online_probes", online_probes },
	{ "direct_server", direct_server },
	{ 0, 0 },
};

// Runs the program that has the name of the run. This is the thread of the game; it ends with the program.
void run_program(void *)
{
	for (const s_program *program = g_programs; program->name != 0; program++)
		if (_strnicmp(program->name, g_setup.run, sizeof(g_setup.run)) == 0)
		{
			program->function();
			note("the program has ended");
			return;
		}
	stop_with("there is no such program", 0);
}
