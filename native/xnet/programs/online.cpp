// The programs that need the made-up online service (native/xnet/tests/online_service.py): two consoles, each behind a home router, log on, find out
// what their routers do, and meet. They call the network library as the online library does. Begin with online.
#include "programs.h"
#include "win32_values.h"

static void start_behind_router()
{
	if (first())
		start_at(ADDRESS(192, 0, 2, 1), ADDRESS(192, 0, 2, 254), ADDRESS(192, 0, 2, 53), 0);
	else
		start_at(ADDRESS(198, 51, 100, 2), ADDRESS(198, 51, 100, 254), ADDRESS(198, 51, 100, 53), 0);
}

// Logs on with one user and notes each state that the logon goes through. Returns the event of the logon.
static HANDLE log_on()
{
	qword users[4] = { 100 + g_setup.role, 0, 0, 0 };
	HANDLE event = kernel_make_event(SynchronizationEvent);
	dword address, state, last = 0, reason = 0;
	note("network_address_for_server: %d", network_address_for_server(k_first_server, k_service_presence, &address));
	g_client.network_log_on(address, users, event);
	for (;;)
	{
		byte id[k_online_id_size];
		s_console_address own;
		state = g_client.network_poll_logon(id, &reason);
		if (state != last)
			note("logon: state %u, id begins with %u, kind of the address %x", state, id[0], XNetGetTitleXnAddr(&own));
		last = state;
		if (state == k_logon_done || state == k_logon_failed)
			break;
		WaitForSingleObject(event, 1000);
	}
	return event;
}

// The other console as the first one would tell it: its address at home, that of its router, and its number at the service. In the game these come
// with an invitation or from the search for a match.
static s_console_address other_console()
{
	s_console_address other;
	memset(&other, 0, sizeof(other));
	other.address = first() ? ADDRESS(198, 51, 100, 2) : ADDRESS(192, 0, 2, 1);
	other.online_address = ADDRESS(203, 0, 113, first() ? 2 : 1);
	other.online_port = htons(40001);    // the first port that a home router gives (HomeRouter in online_service.py)
	memcpy(&other.mac, g_setup.mac, sizeof(other.mac));
	other.mac.bytes[5] = first() ? 2 : 1;
	memset(other.online_id, first() ? 2 : 1, sizeof(other.online_id));
	return other;
}

// Tests the router until the result is there, and notes it with how often it had to ask.
static void test_router(const char *when, dword second)
{
	dword result, asked = 1;
	for (; (result = g_client.network_test_router(second, 1)) == k_router_unknown && asked < 200; asked++)
		Sleep(200);
	note("%s: router %u, asked %u times", when, result, asked);
}

// router_tests: tests the router without a logon, as nothing in the game does: when it knows no server, only the first one, and both. Then once more, when the
// result is there already, and with a port that the player has set in the router.
void router_tests()
{
	for (long i = 0; i < 2; i++)
	{
		dword first_server, second_server;
		start_behind_router();
		if (i != 0)
			network_set_forwarded_port(3080);
		test_router("no server", 0);
		note("network_address_for_server: %d", network_address_for_server(k_first_server, k_service_presence, &first_server));
		test_router("one server", first_server);
		note("network_address_for_server: %d", network_address_for_server(k_second_server, k_service_probe, &second_server));
		test_router("two servers", second_server);
		test_router("again", second_server);
		stop_network();
	}
}

static const s_block8 k_key_id = { 0x04030280, 0x08070605 };    // the kind of the key is in the first byte: for consoles that know the service
static const byte k_key[k_key_size] = { 'm', 'a', 'd', 'e', ' ', 'u', 'p' };

// online: logs on, tests the router, tells the service what the user does and hears from it, and opens a channel to the other console, which needs
// the help of the service. Then other users sign in, and the console logs off.
void online()
{
	start_behind_router();
	g_client.network_read_system_time();
	HANDLE event = log_on();

	s_console_address own;
	dword kind = XNetGetTitleXnAddr(&own);
	note("the service sees %a, port %u, kind %x", own.online_address, htons(own.online_port), kind);

	// what the router does
	dword second = 0, result;
	note("network_address_for_server: %d", network_address_for_server(k_second_server, k_service_probe, &second));
	while ((result = g_client.network_test_router(second, 1)) == k_router_unknown)
		Sleep(200);
	note("network_test_router: %u", result);

	// the news about the user, and a notice that comes back
	HANDLE notice_event = kernel_make_event(SynchronizationEvent);
	qword session = 0x1122334455667788LL;
	note("network_add_notice_event: %d", g_client.network_add_notice_event(0, notice_event));
	note("network_set_presence: %d", g_client.network_set_presence(0, 3, &session, 5, "ready", 1));
	note("a notice comes: %x", WaitForSingleObject(notice_event, 60000));
	dword notices[2] = { 1, 0 };
	g_client.network_read_notices(0, notices, 2);
	note("the notice: %x %x, first %x", notices[0], notices[1], g_client.network_get_first_notice(0));
	note("network_remove_notice_event: %d", g_client.network_remove_notice_event(0, 1));

	// the other console
	s_console_address other = other_console();
	s_socket_address from;
	dword address = 0;
	dword handle = open_socket(SOCK_DGRAM, 1000, _protected);
	set_option(handle, SO_RCVTIMEO, 20000);
	XNetRegisterKey(&k_key_id, k_key);
	note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&other, &k_key_id, &address));
	if (first())
	{
		if (receive_text(handle, &from) != SOCKET_ERROR)
		{
			s_block8 machine, id;
			s_console_address found;
			note("from the same: %d", from.address == address);
			XNetInAddrToXnAddr(from.address, &found, &id);
			note("network_get_machine_id: %d", network_get_machine_id(&found, &machine));
			note("its machine has the id %x", machine.low);
			send_text(handle, "welcome", from.address, 1000);
		}
	}
	else
	{
		Sleep(2000);
		note("XNetConnect: %d", XNetConnect(address));
		send_text(handle, "hello", address, 1000);
		receive_text(handle, &from);
		// a limit for what goes out: of ten datagrams only the first ones pass
		g_client.network_set_send_rate(8000, 1);
		for (long i = 0; i < 10; i++)
			send_text(handle, "a datagram of about one hundred bytes, so that the limit is reached soon", address, 1000);
		g_client.network_set_send_rate(0, 1);
	}
	set_option(handle, SO_RCVTIMEO, 3000);
	while (first() && receive_text(handle, &from) != SOCKET_ERROR)
		;

	// a second user signs in: the ticket is renewed
	qword users[4] = { 100 + g_setup.role, 200, 0, 0 };
	note("network_change_users: %d", g_client.network_change_users(users));
	dword state;
	while ((state = g_client.network_poll_logon(0, 0)) == k_logon_changing)
		WaitForSingleObject(event, 1000);
	note("after that: %u", state);

	// a timer of the online library
	static s_event_timer timer;
	dword before = KeTickCount;
	g_client.network_set_timer(&timer, event, 1500);
	WaitForSingleObject(event, 0xffffffff);
	note("the timer took %u ms", KeTickCount - before);

	Sleep(30000);
	note("XNetGetConnectStatus: %d", XNetGetConnectStatus(address));
	g_client.network_log_off();
	note("after network_log_off: %u, %d", g_client.network_poll_logon(0, 0), XNetGetConnectStatus(address));
	closesocket(handle);
	NtClose(notice_event);
	NtClose(event);
	stop_network();
}

// Waits for the results of probes and notes them, also those of the first half, which come when the last one still takes a while.
static void note_quality(s_probe_results *results, HANDLE event)
{
	while (results->pending != 0)
	{
		WaitForSingleObject(event, 0xffffffff);
		note("so far: flags %x, %u received", results->targets[0].flags, results->targets[0].received);
	}
	for (dword i = 0; i < results->count; i++)
	{
		const s_quality *quality = &results->targets[i];
		note("target %u: flags %x, %u sent, %u received, %u bytes of data, %u ms, %u bits there, %u back", i, quality->flags, quality->sent, quality->received,
			quality->data_size, quality->middle_time, quality->up_rate, quality->down_rate);
	}
	XNetQosRelease(results);
}

// online_probes: measures the way to the other console through both routers, which again needs an invitation, and the way to the service.
void online_probes()
{
	start_behind_router();
	HANDLE event = log_on(), probe_event = kernel_make_event(SynchronizationEvent);
	XNetRegisterKey(&k_key_id, k_key);
	if (first())
	{
		note("XNetQosListen: %d", XNetQosListen(&k_key_id, "a game for four", 15, 0, k_listen_enable | k_listen_set_data));
		Sleep(60000);
	}
	else
	{
		s_console_address other = other_console();
		const s_console_address *consoles[1] = { &other };
		const s_block8 *ids[1] = { &k_key_id };
		const void *keys[1] = { k_key };
		s_probe_results *results;
		Sleep(2000);
		note("XNetQosLookup: %d", XNetQosLookup(1, consoles, ids, keys, 0, 0, 0, 4, 0, 0, probe_event, &results));
		note_quality(results, probe_event);
		note("XNetQosServiceLookup: %d", XNetQosServiceLookup(0, probe_event, &results));
		note_quality(results, probe_event);
		// once more, and the player signs out before the first answer: the channel to the server closes, and that ends the measurement
		note("XNetQosServiceLookup: %d", XNetQosServiceLookup(0, probe_event, &results));
		g_client.network_log_off();
		note_quality(results, probe_event);
	}
	g_client.network_log_off();
	NtClose(event);
	NtClose(probe_event);
	stop_network();
}

// direct_server: a channel to a server whose key the program knows.
void direct_server()
{
	static const s_block8 k_id = { 0x040302e0, 0x08070605 };    // the kind of such a key
	s_console_address server;
	dword address = 0;
	start_behind_router();
	note("XNetRegisterKey: %d", XNetRegisterKey(&k_id, k_key));
	memset(&server, 0, sizeof(server));
	server.online_address = k_second_server;
	server.online_port = htons(3074);
	note("XNetTsAddrToInAddr: %d", XNetTsAddrToInAddr(&server, k_service_probe, &k_id, &address));
	note("XNetConnect: %d", XNetConnect(address));
	Sleep(2000);
	note("XNetGetConnectStatus: %d", XNetGetConnectStatus(address));
	Sleep(60000);
	note("XNetGetConnectStatus: %d", XNetGetConnectStatus(address));
	note("XNetUnregisterInAddr: %d", XNetUnregisterInAddr(address));
	Sleep(500);
	stop_network();
}
