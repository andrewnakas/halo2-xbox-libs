// Three programs for calls that no other run makes. Begin with leftovers: the port that a router passes on, two sockets with one port, requests to send that have
// to wait, and the ring that keeps the last packets. rare_moments has more packets at once than the driver takes, a network that ends in the middle of
// something, and a console that shuts down; lost_piece has a datagram of which a part never comes.
#include "programs.h"
#include "win32_values.h"

extern "C" long __stdcall __WSAFDIsSet(dword handle, s_fd_set *set);

// The port that a home router passes on to this console: it is kept with the lease, and good again after a new start behind the same router.
static void forwarded_port()
{
	s_network_state state;
	network_get_state(&state);
	note("should the router pass on a port? %d, port %u", state.port_is_wanted, state.port);
	network_set_forwarded_port(3080);
	network_get_state(&state);
	note("after network_set_forwarded_port: %d", state.port_is_wanted);
	stop_network();
	start_network(k_parameters_no_settings);
	g_client.network_configure_if_idle();    // begins the search with the settings on the disk
	wait_for_address();
	network_get_state(&state);
	note("after a new start: %d, port %u", state.port_is_wanted, state.port);
	network_set_forwarded_port(0);
}

// Three datagrams with a one-byte send buffer. The first goes out whole, the second one has to wait, and the third one has no place.
static void waiting_sends(dword handle, dword address)
{
	s_socket_address to = { AF_INET, htons(5000), address };
	s_overlapped overlapped[3];
	static char data[1000];
	s_buffer buffer = { sizeof(data), (byte *)data };
	dword bytes = 0, flags;
	set_option(handle, SO_SNDBUF, 1);
	memset(overlapped, 0, sizeof(overlapped));
	for (long i = 0; i < 3; i++)
	{
		overlapped[i].event = kernel_make_event(NotificationEvent);
		long result = WSASendTo(handle, &buffer, 1, &bytes, 0, &to, sizeof(to), &overlapped[i], 0);
		note("WSASendTo: %d, error %u", result, result != 0 ? WSAGetLastError() : 0);
	}
	for (long i = 0; i < 2; i++)
	{
		long result = WSAGetOverlappedResult(handle, &overlapped[i], &bytes, 1, &flags);
		note("sent: %d, %u bytes", result, bytes);
	}
	for (long i = 0; i < 3; i++)
		NtClose(overlapped[i].event);
	set_option(handle, SO_SNDBUF, 16384);
}

// The first console waits in select on three sockets. The second makes one ready, then tries three sends on another.
static void both()
{
	dword handle = open_socket(SOCK_DGRAM, 5000, _plain), other = open_socket(SOCK_DGRAM, 5001, _plain), third = open_socket(SOCK_DGRAM, 5002, _plain);
	if (!first())
	{
		Sleep(1000);
		send_text(other, "so that the hardware address is known", ADDRESS(192, 0, 2, 1), 5001);
		Sleep(1000);
		waiting_sends(handle, ADDRESS(192, 0, 2, 1));
	}
	else
	{
		s_socket_address from;
		s_wait limit = { 20, 0 };
		s_fd_set read = { 3, { third, handle, other } }, failed = { 1, { handle } };
		long ready = select(0, &read, 0, &failed, &limit);
		note("select: %d, %u in the first set, %u in the last", ready, read.count, failed.count);
		note("which one: %d %d %d", __WSAFDIsSet(handle, &read), __WSAFDIsSet(other, &read), __WSAFDIsSet(third, &read));
		receive_text(other, &from);
		for (long i = 0; i < 2; i++)
		{
			char data[1000];
			long size = sizeof(from);
			note("%d bytes", recvfrom(handle, data, sizeof(data), 0, &from, &size));
		}
	}
	closesocket(handle);
	closesocket(other);
	closesocket(third);
}

// Two sockets with one port: a datagram goes to the first one, or to the one that is connected to its sender.
static void shared_port()
{
	s_socket_address sender = { AF_INET, htons(5010), k_address_loopback }, from;
	dword from_handle = open_socket(SOCK_DGRAM, 5010, _plain), handles[2];
	for (long i = 0; i < 2; i++)
	{
		s_socket_address own = { AF_INET, htons(5011), 0 };
		handles[i] = socket(AF_INET, SOCK_DGRAM, 0);
		set_option(handles[i], SO_REUSEADDR, 1);
		set_option(handles[i], SO_RCVTIMEO, 1000);
		note("bind: %d", bind(handles[i], &own, sizeof(own)));
	}
	for (long turn = 0; turn < 3; turn++)
	{
		if (turn > 0)
			note("connect: %d", connect(handles[2 - turn], &sender, sizeof(sender)));      // the second one, and then the first one, too
		send_text(from_handle, "for one of two", k_address_loopback, 5011);
		for (long i = 0; i < 2; i++)
			receive_text(handles[i], &from);
	}
	closesocket(from_handle);
	closesocket(handles[0]);
	closesocket(handles[1]);
}

// The ring that keeps the last packets for somebody who looks at the memory. Nothing in the library makes one, so this does it.
static s_capture *begin_capture(void *memory, dword size)
{
	s_capture *ring = (s_capture *)memory;
	ring->size = size;
	ring->first = ring->end = (byte *)(ring + 1);
	ring->free = size - sizeof(*ring);
	return ring;
}

// Calls before the network is started. The library asks `if (this == 0)` in methods, which a compiler may leave out (build.py, OPTIONS).
static void too_early()
{
	s_console_address own;
	s_socket_address to = { AF_INET, htons(5000), ADDRESS(192, 0, 2, 1) };
	byte data[4];
	note("XNetGetTitleXnAddr: %x", XNetGetTitleXnAddr(&own));
	note("XNetRandom: %d, XNetConnect: %d, XNetGetConnectStatus: %d", XNetRandom(data, 4), XNetConnect(1 << 24), XNetGetConnectStatus(1 << 24));
	note("socket: %d", socket(AF_INET, SOCK_DGRAM, 0));
	note("its error: %u", WSAGetLastError());
	note("sendto: %d", sendto(0, (char *)data, 4, 0, &to, sizeof(to)));
	note("WSACleanup: %d", WSACleanup());
	note("its error: %u", WSAGetLastError());
}

void leftovers()
{
	static struct { s_capture ring; dword data[496]; } memory;
	too_early();
	if (first())
	{
		start_network(0);
		wait_for_address();
		forwarded_port();
		shared_port();
		Sleep(1000);
	}
	else
		start_at(ADDRESS(192, 0, 2, 2), ADDRESS(192, 0, 2, 254), ADDRESS(192, 0, 2, 53), 0);
	s_capture *ring = begin_capture(&memory, sizeof(memory));
	g_network_stack->capture = ring;
	note("network_most_channel_data: %u", g_client.network_most_channel_data());
	if (!first())
		Sleep(8000);
	both();
	Sleep(1000);
	g_network_stack->capture = 0;
	dword sum = 0;
	for (dword part : memory.data)
		sum = sum * 31 + part;
	note("the ring: from %u to %u, %u free, sum %x", (dword)(ring->first - (byte *)memory.data), (dword)(ring->end - (byte *)memory.data), ring->free, sum);
	stop_network();
}

// The first console counts what comes. The second one sends so many datagrams at once that the driver has no room for the last ones. The first time its network
// ends before they have left. The second time they leave, and one more, for a neighbor who does not exist, still waits for his hardware address when the console
// shuts down.
void rare_moments()
{
	for (long i = 0; i < (first() ? 1 : 2); i++)
	{
		start_here();
		dword state, address;
		s_mac mac;
		if (cable_driver_asks_address(&state, &address, &mac))
			note("the driver is told: %x, address %x, hardware address ending with %x", state, htonl(address), mac.bytes[5]);
		dword handle = open_socket(SOCK_DGRAM, 5000, _plain);
		if (first())
		{
			s_socket_address from;
			long count = 0;
			set_option(handle, SO_RCVBUF, 60000);
			set_option(handle, SO_RCVTIMEO, 3000);
			while (receive_text(handle, &from) != SOCKET_ERROR)
				count++;
			note("%d have come", count);
		}
		else
		{
			Sleep(1000);
			for (long count = 0; count < 60; count++)
				send_text(handle, "one of many", ADDRESS(192, 0, 2, 1), 5000);
			if (i == 1)
			{
				Sleep(1000);
				send_text(handle, "nobody", ADDRESS(192, 0, 2, 77), 5000);
				kernel_shut_down();
			}
		}
		closesocket(handle);
		stop_network();
	}
}

// The first console waits for a datagram so large that a router cuts it into pieces. One of them is lost, so the others are given up after a minute.
void lost_piece()
{
	if (first())
	{
		s_socket_address from;
		start_at(ADDRESS(192, 0, 2, 1), ADDRESS(192, 0, 2, 254), ADDRESS(192, 0, 2, 53), 0);
		dword handle = open_socket(SOCK_DGRAM, 5000, _plain);
		set_option(handle, SO_RCVTIMEO, 30000);
		for (long i = 0; i < 3; i++)
		{
			receive_text(handle, &from);
			note("datagrams of which a piece is missing: %d", g_network_stack->reassembly_count);
		}
		closesocket(handle);
	}
	else
	{
		static char data[1300];
		s_socket_address to = { AF_INET, htons(5000), ADDRESS(192, 0, 2, 1) };
		start_at(ADDRESS(198, 51, 100, 2), ADDRESS(198, 51, 100, 254), ADDRESS(192, 0, 2, 53), 0);
		dword handle = open_socket(SOCK_DGRAM, 5000, _plain);
		note("sendto: %d", sendto(handle, data, sizeof(data), 0, &to, sizeof(to)));
		Sleep(1000);
		closesocket(handle);
	}
	stop_network();
}
