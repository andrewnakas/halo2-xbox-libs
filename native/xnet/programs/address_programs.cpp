// The programs in which a console looks for its address: from a server on the local network, by itself, by PPP over Ethernet or from the settings; and what goes with
// that, name servers and routers. programs.h says what such a program is.
#include "console.h"
#include "win32_values.h"
#include "programs.h"

// address: a console gets an address, keeps it for a while, and gives everything back.
void address()
{
	start_network(k_parameters_choose_without_dhcp);
	wait_for_address();
	Sleep(3000);
	stop_network();
}

// lease: as `address`, then the console starts once more and may use the lease of the first time.
void lease()
{
	address();
	Sleep(1000);
	start_network(k_parameters_choose_without_dhcp);
	wait_for_address();
	Sleep(700000);                // past the renewal time for the 20-minute lease in the lease test
	wait_for_address();
	stop_network();
}

// lease_ends: goes on for longer than the address was lent.
void lease_ends()
{
	start_network(k_parameters_choose_without_dhcp);
	wait_for_address();
	Sleep(1300000);               // the lease is for 20 minutes, 1,200,000
	wait_for_address();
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
void names()
{
	const dword k_silent_server = ADDRESS(192, 0, 2, 54);                 // no machine has this one
	static const char *const k_names[] = { "console.example", "Alias.Example", "nobody.example", "silence.example", "mistake.example", "no..name" };
	start_at(own_place(), k_router, k_name_server, k_silent_server);
	for (dword i = 0; i < sizeof(k_names) / sizeof(k_names[0]); i++)
		look_up(k_names[i]);
	stop_network();
}

// ppp: connects by PPP over Ethernet with name and password, looks up a name, and keeps the connection for five minutes.
void ppp()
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
void ppp_offers()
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
		for (dword j = 1; j < offer->service_count; j++)
			note("and '%s'", offer->services[j]);
	}
	stop_network();
}

// tested_address: tests a fixed address as the settings of the console do: is it free, is the router there. Meanwhile it answers echo requests.
void tested_address()
{
	start_at(k_first_console, k_router, k_name_server, 0, k_configure_test | k_configure_answer_echo);
	Sleep(20000);
	stop_network();
}

// informed: has a fixed address, and asks a DHCP server only for the name servers. The settings also give it another hardware address.
void informed()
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
void redirect()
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
