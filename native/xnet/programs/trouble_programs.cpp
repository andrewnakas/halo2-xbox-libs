// The programs for servers that refuse or say nothing, and for calls that have to fail. programs.h says what such a program is.
#include "programs.h"
#include "win32_values.h"
#include "start_parameters.h"

// address_from_a_server: asks for an address, and without a server that lends one it ends without any: it does not choose one itself.
void address_from_a_server()
{
	start_network(0);
	wait_for_address();
	s_network_state state;
	network_get_state(&state);
	note("routers %a %a %a %a", state.routers[0], state.routers[1], state.routers[2], state.routers[3]);
	note("servers %a %a %a %a", state.name_servers[0], state.name_servers[1], state.name_servers[2], state.name_servers[3]);
	Sleep(3000);
	stop_network();
}

// lease_with_a_name: the settings have a name for this console, which it tells the DHCP server. Goes on for longer than half of the lease, when it asks for
// more time.
void lease_with_a_name()
{
	s_settings settings;
	memset(&settings, 0, sizeof(settings));
	memcpy(settings.host_name, "living-room", 11);
	start_with(&settings, 0);
	Sleep(1000000);
	wait_for_address();
	stop_network();
}

// impossible_settings: the settings have something that cannot be, each time in another place. A console with a fixed address goes on as well as it can.
void impossible_settings()
{
	const dword k_group = ADDRESS(224, 0, 0, 1);       // stands for many machines, so none can have it
	const s_settings good = fixed_address(k_first_console, k_router, k_name_server, 0);
	static const char *const k_what[] = { "the name server", "the address", "the mask", "the router", "the hardware address" };
	start_network(k_parameters_no_settings);
	for (dword i = 0; i < sizeof(k_what) / sizeof(k_what[0]); i++)
	{
		s_settings settings = good;
		switch (i)
		{
		case 0: settings.name_servers[0] = k_group; break;
		case 1: settings.address = k_group; break;
		case 2: settings.mask = ADDRESS(255, 0, 255, 0); break;
		case 3: settings.router = k_far_router; break;
		case 4: settings.ways |= k_ways_own_mac; settings.mac.bytes[0] = 1; break;             // this bit stands for a group, too
		}
		note("%s cannot be", k_what[i]);
		network_configure(&settings, 0);
		wait_for_address();
	}
	stop_network();
}

// impossible_leases: the disk has a lease of the last time that is good, then one in which something cannot be, each time in another place.
void impossible_leases()
{
	const dword k_group = ADDRESS(224, 0, 0, 1);
	static const char *const k_what[] = { "nothing", "the date", "too short a time", "too long a time", "the address", "the mask", "the server", "a router",
		"a name server", "its end is over", "it starts tomorrow" };
	for (dword i = 0; i < sizeof(k_what) / sizeof(k_what[0]); i++)
	{
		s_settings settings;
		LARGE_INTEGER now;
		memset(&settings, 0, sizeof(settings));
		KeQuerySystemTime(&now);
		settings.lease_date = now.QuadPart;
		settings.lease_time = 20000;                   // seconds
		settings.lease_address = k_first_console;
		settings.lease_mask = ADDRESS(255, 255, 255, 0);
		settings.lease_server = ADDRESS(192, 0, 2, 67);
		settings.lease_routers[0] = k_router;
		settings.lease_name_servers[0] = k_name_server;
		switch (i)
		{
		case 1: settings.lease_date = 1; break;                                // in the year 1601
		case 2: settings.lease_time = 60; break;
		case 3: settings.lease_time = 100 * 24 * 3600; break;
		case 4: settings.lease_address = 0; break;
		case 5: settings.lease_mask = ADDRESS(255, 0, 255, 0); break;
		case 6: settings.lease_server = k_group; break;
		case 7: settings.lease_routers[1] = k_group; break;
		case 8: settings.lease_name_servers[1] = k_group; break;
		case 9: settings.lease_date -= (int64)settings.lease_time * k_system_time_second; break;
		case 10: settings.lease_date += (int64)86400 * k_system_time_second; break;
		}
		save_settings(&settings);
		note("a lease in which this cannot be: %s", k_what[i]);
		start_network(0);
		wait_for_address();
		stop_network();
	}
}

// ppp_chosen: connects by PPP over Ethernet to one of several servers: the settings name a service and a server. They also have the number of a session that
// this server may still have with the console from the last time.
void ppp_chosen()
{
	static const s_mac k_server = { { 0, 0x50, 0xf2, 0, 0, 82 } };       // mac(82) in the tests
	s_settings settings;
	memset(&settings, 0, sizeof(settings));
	settings.ways = k_ways_ppp;
	memcpy(settings.ppp_user, "player", 6);
	memcpy(settings.ppp_password, "made up", 7);
	memcpy(settings.ppp_service, "games", 5);
	memcpy(settings.ppp_server_name, "the right one", 13);
	settings.ppp_mac = k_server;
	settings.ppp_session = 0x7777;
	start_with(&settings, 0);
	Sleep(60000);
	stop_network();
}

// ---- calls that have to fail

// Makes each call once with a socket's handle that will not do, and notes which error comes: as a program that has forgotten to start the network, or that goes
// on with a socket that it has closed.
static void try_all_calls(const char *when, dword handle)
{
	static const s_console_address k_somebody = { ADDRESS(192, 0, 2, 9), ADDRESS(203, 0, 113, 9), 5000, { { 0, 0x50, 0xf2, 0, 0, 9 } } };
	static const s_block8 k_no_key = { 0x11111101, 0x22222222 };
	s_socket_address to = place(k_first_console, 5000);
	s_console_address console = k_somebody;
	const s_console_address *consoles[1] = { &console };
	const s_block8 *ids[1] = { &k_no_key };
	byte data[16] = { 1, 2, 3 };
	const void *keys[1] = { data };
	s_buffer buffer = { sizeof(data), data };
	s_overlapped overlapped;
	s_fd_set set = { 1, { handle } };
	s_wait at_once = { 0, 0 };
	s_lookup_result *lookup = 0;
	s_probe_results *probes = 0;
	s_block8 id;
	dword number = 0, flags = 0;
	long size = sizeof(to);
	note("---- %s", when);
	// the network itself
	note("XNetCreateKey: %d", XNetCreateKey(&id, data));
	note("XNetRegisterKey: %d", XNetRegisterKey(&k_no_key, data));
	note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&console, &k_no_key, &number));
	note("XNetTsAddrToInAddr: %d", XNetTsAddrToInAddr(&console, 1, &k_no_key, &number));
	note("network_get_machine_id: %d", network_get_machine_id(&console, &id));
	note("network_address_for_server: %d", network_address_for_server(ADDRESS(203, 0, 113, 77), 77, &number));
	note("XNetInAddrToXnAddr: %d, of this console: %d", XNetInAddrToXnAddr(1, &console, &id), XNetInAddrToXnAddr(k_address_loopback, &console, &id));
	note("XNetUnregisterInAddr: %d, XNetConnect: %d", XNetUnregisterInAddr(1), XNetConnect(1));
	console = k_somebody;
	note("network_start_lookup: %d", network_start_lookup("", 0, &lookup));
	if (lookup == 0)
		note("network_free_lookup: %d", network_free_lookup((const s_lookup_result *)data));
	else
		network_free_lookup(lookup);
	note("XNetQosListen: %d", XNetQosListen(&id, data, sizeof(data), 0, 5));
	note("XNetQosLookup: %d", XNetQosLookup(1, consoles, ids, keys, 0, 0, 0, 2, 0, 0, 0, &probes));
	if (probes == 0)
		note("XNetQosRelease: %d", XNetQosRelease((const s_probe_results *)data));
	else
		XNetQosRelease(probes);
	probes = 0;
	note("XNetQosServiceLookup: %d", XNetQosServiceLookup(0, 0, &probes));
	if (probes != 0)
		XNetQosRelease(probes);
	note("XNetUnregisterKey: %d", XNetUnregisterKey(&k_no_key));
	note("and once more: %d", XNetUnregisterKey(&k_no_key));
	// the sockets
	memset(&overlapped, 0, sizeof(overlapped));
	result_of("bind", bind(handle, &to, sizeof(to)));
	result_of("connect", connect(handle, &to, sizeof(to)));
	result_of("select", select(0, &set, 0, 0, &at_once));
	result_of("setsockopt", setsockopt(handle, SOL_SOCKET, SO_REUSEADDR, &number, sizeof(number)));
	size = sizeof(number);
	result_of("getsockopt", getsockopt(handle, SOL_SOCKET, SO_REUSEADDR, (char *)&number, &size));
	result_of("ioctlsocket", ioctlsocket(handle, FIONREAD, &number));
	result_of("send", send(handle, (char *)data, 1, 0));
	size = sizeof(to);
	result_of("sendto", sendto(handle, (char *)data, 1, 0, &to, sizeof(to)));
	result_of("WSASend", WSASend(handle, &buffer, 1, &number, 0, 0, 0));
	result_of("WSASendTo", WSASendTo(handle, &buffer, 1, &number, 0, &to, sizeof(to), 0, 0));
	result_of("recv", recv(handle, (char *)data, 1, 0));
	result_of("recvfrom", recvfrom(handle, (char *)data, 1, 0, &to, &size));
	result_of("WSARecv", WSARecv(handle, &buffer, 1, &number, &flags, 0, 0));
	result_of("WSAGetOverlappedResult", WSAGetOverlappedResult(handle, &overlapped, &number, 0, &flags), 0);
	result_of("cancel_socket_requests", cancel_socket_requests(handle));
	result_of("shutdown", shutdown(handle, 1));
	result_of("closesocket", closesocket(handle));
}

// calls_too_early: all calls without a network, then with a network but without sockets, and then with both, but with a socket that is not there any more.
void calls_too_early()
{
	s_version version;
	try_all_calls("without a network", 1);
	start_network(k_parameters_choose_address);
	wait_for_address();
	WSACleanup();
	try_all_calls("without sockets", 1);
	WSAStartup(0x202, &version);
	dword handle = open_socket(SOCK_DGRAM, 5000, _plain);
	closesocket(handle);
	try_all_calls("with a socket that is closed", handle);
	stop_network();
}

// Results of use_everything_once. A zero can also mean the send was skipped.
struct s_first_calls
{
	long datagram_socket, stream_socket, send, name, key, listen, measure;
	dword sent;                              // bytes
};

// Does a little of everything: makes two sockets, sends through the first one, asks for a name, and measures the way to a console that is not there. Returns
// whether the allocation limit still allowed another request before cleanup.
static bool use_everything_once(s_first_calls *calls)
{
	static const s_block8 k_key_id = { 0x04030201, 0x08070605 };
	static const byte k_key[k_key_size] = { 1, 2, 3 };
	static byte data[1200];
	s_console_address console;
	const s_console_address *consoles[1] = { &console };
	const s_block8 *ids[1] = { &k_key_id };
	const void *keys[1] = { k_key };
	s_buffer pieces[2] = { { 600, data }, { 600, data + 600 } };
	s_socket_address to = place(ADDRESS(192, 0, 2, 9), 5000);
	s_lookup_result *lookup = 0;
	s_probe_results *probes = 0;
	memset(&console, 0, sizeof(console));
	console.address = ADDRESS(192, 0, 2, 9);
	console.mac.bytes[5] = 9;
	dword datagrams = socket(AF_INET, SOCK_DGRAM, 0);
	calls->datagram_socket = datagrams == INVALID_SOCKET ? WSAGetLastError() : 0;
	dword stream = socket(AF_INET, SOCK_STREAM, 0);
	calls->stream_socket = stream == INVALID_SOCKET ? WSAGetLastError() : 0;
	if (datagrams != INVALID_SOCKET)
	{
		setsockopt(datagrams, SOL_SOCKET, k_option_plain, &g_client, k_option_plain_size);
		calls->send = WSASendTo(datagrams, pieces, 2, &calls->sent, 0, &to, sizeof(to), 0, 0) != 0 ? WSAGetLastError() : 0;
	}
	calls->name = network_start_lookup("console.example", 0, &lookup);
	calls->key = XNetRegisterKey(&k_key_id, k_key);
	calls->listen = XNetQosListen(&k_key_id, data, 16, 0, k_listen_enable | k_listen_set_data | k_listen_set_rate);
	calls->measure = XNetQosLookup(1, consoles, ids, keys, 0, 0, 0, 2, 100, 0, 0, &probes);
	Sleep(3000);
	bool is_enough = g_allocations_left > 0;
	g_allocations_left = k_no_limit;
	if (lookup != 0)
		network_free_lookup(lookup);
	if (probes != 0)
		XNetQosRelease(probes);
	if (datagrams != INVALID_SOCKET)
		closesocket(datagrams);
	if (stream != INVALID_SOCKET)
		closesocket(stream);
	return is_enough;
}

// network_without_memory: starts the network and does a little of everything, again and again: first without any memory, then with as much as the start itself
// needs, then with one piece more each time, until there is enough. With 1 to 4 pieces the original does not come to an end.
void network_without_memory()
{
	const dword k_for_the_start = 5;         // pieces
	const s_settings settings = fixed_address(k_first_console, k_router, k_name_server, 0);
	bool is_enough = false;
	for (dword count = 0; !is_enough; count = MAX(count + 1, k_for_the_start))
	{
		s_parameters parameters = k_start_parameters;
		s_version version;
		s_first_calls calls = { 0 };
		parameters.flags = k_parameters_no_settings;
		g_allocations_left = count;
		long start = XNetStartup(&parameters);
		if (start == 0)
		{
			WSAStartup(0x202, &version);
			g_client.network_set_client(&g_client);
			network_configure(&settings, 0);
			Sleep(1000);
			is_enough = use_everything_once(&calls);
			WSACleanup();
			XNetCleanup();
		}
		g_allocations_left = k_no_limit;
		note("%u pieces: start %d", count, start);
		if (start == 0)
		{
			note("sockets %d %d, sent %d (%u)", calls.datagram_socket, calls.stream_socket, calls.send, calls.sent);
			note("a name %d, a key %d, listening %d, measuring %d", calls.name, calls.key, calls.listen, calls.measure);
		}
	}
	start_here();
	stop_network();
}

// full_tables: keys, channels and sockets until there is no place for one more, then one goes and the next one gets its place. The first console also asks for
// itself and for an address that has changed.
void full_tables()
{
	s_console_address somebody, own;
	s_block8 id, key_ids[k_start_parameters.max_security_keys + 1];
	byte key[k_key_size] = { 1 };
	dword address, first_address = 0, handles[70], count = 0;
	start_here();
	for (dword i = 0; i <= k_start_parameters.max_security_keys; i++)
	{
		XNetCreateKey(&key_ids[i], key);
		note("key %u: %d", i, XNetRegisterKey(&key_ids[i], key));
	}
	note("the same once more: %d", XNetRegisterKey(&key_ids[0], key));
	XNetGetTitleXnAddr(&own);
	note("the console itself: %d", XNetXnAddrToInAddr(&own, &key_ids[0], &address));
	note("its address: %a", address);
	somebody = own;
	for (long error = 0; error == 0; count++)
	{
		somebody.address = ADDRESS(192, 0, 2, 100 + count);
		somebody.mac.bytes[5] = (byte)(100 + count);
		error = XNetXnAddrToInAddr(&somebody, &key_ids[count % 4], &address);
		if (error != 0)
			note("channel %u: %d", count, error);
		else if (count == 0)
			first_address = address;
	}
	note("a channel is closed: %d", XNetUnregisterInAddr(first_address));
	note("now there is a place: %d, a new address: %d", XNetXnAddrToInAddr(&somebody, &key_ids[1], &address), address != first_address);
	note("the closed one: %d", XNetInAddrToXnAddr(first_address, &somebody, &id));
	note("a key goes with its channels: %d", XNetUnregisterKey(&key_ids[1]));
	note("its last channel: %d", XNetInAddrToXnAddr(address, &somebody, &id));
	for (count = 0; count < 70 && (handles[count] = socket(AF_INET, count % 2 ? SOCK_STREAM : SOCK_DGRAM, 0)) != INVALID_SOCKET; count++) {}
	note("%u sockets, then error %u", count, WSAGetLastError());
	while (count > 0)
		closesocket(handles[--count]);
	stop_network();
}

// probes_in_vain: the second console measures the way to several at once: to itself, to the first console, which gives its data but does not want to be
// measured, to one that is not there, and to one with a key for servers. Then it asks for the data only, and frees one measurement in the middle of it.
void probes_in_vain()
{
	static const s_block8 k_ids[2] = { { 0x04030201, 0x08070605 }, { 0x04030240, 0x08070605 } };     // the second one is a key for servers, see KEY_KIND
	static const byte k_key[k_key_size] = { 'm', 'a', 'd', 'e', ' ', 'u', 'p' };
	static const dword k_answers[] = { 3, 0 };         // how many are wanted from each console: with 0 only its data
	s_console_address own, other;
	start_here();
	XNetGetTitleXnAddr(&own);
	note("XNetRegisterKey: %d", XNetRegisterKey(&k_ids[0], k_key));
	other = own;
	other.address = other_place();
	other.mac.bytes[5] = first() ? 2 : 1;
	note("XNetQosListen: %d", XNetQosListen(&k_ids[0], "nobody is measured here", 23, 1,
		(first() ? k_listen_disable : k_listen_enable) | k_listen_set_data | k_listen_set_rate));
	if (!first())
	{
		s_console_address missing = other;
		s_probe_results *results, *unfinished;
		const s_console_address *consoles[4] = { &own, &other, &missing, &other };
		const s_block8 *ids[4] = { &k_ids[0], &k_ids[0], &k_ids[0], &k_ids[1] };
		const void *keys[4] = { k_key, k_key, k_key, k_key };
		HANDLE event = kernel_make_event(SynchronizationEvent);
		missing.address = ADDRESS(192, 0, 2, 9);
		missing.mac.bytes[5] = 9;
		Sleep(500);
		for (dword answers : k_answers)
		{
			note("XNetQosLookup: %d", XNetQosLookup(4, consoles, ids, keys, 0, 0, 0, answers, 0, answers != 0 ? k_probe_large_packets : 0, event, &results));
			if (answers != 0)
			{
				note("another one: %d", XNetQosLookup(2, consoles + 1, ids + 1, keys + 1, 0, 0, 0, 100, 1, 0, 0, &unfinished));
				note("it is given up: %d", XNetQosRelease(unfinished));
			}
			while (results->pending != 0)
				WaitForSingleObject(event, 0xffffffff);
			for (long i = 0; i < 4; i++)
			{
				const s_quality *quality = &results->targets[i];
				note("%d: flags %x, %u sent, %u received, %u bytes of data", i, quality->flags, quality->sent, quality->received, quality->data_size);
			}
			note("XNetQosRelease: %d", XNetQosRelease(results));
		}
		NtClose(event);
	}
	else
		Sleep(60000);
	stop_network();
}
