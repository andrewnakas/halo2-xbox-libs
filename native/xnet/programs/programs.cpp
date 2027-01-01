// What all programs of the runs share: they start and stop the network, make sockets, and note what they see. Begin with run_program at the
// end, which finds the program named in the setup. programs.h says what such a program is, and which file has which.
#include "console.h"
#include "win32_values.h"
#include "programs.h"
#include "start_parameters.h"

extern "C" int __cdecl _strnicmp(const char *, const char *, size_t);

bool first() { return g_setup.role == 0; }
dword own_place() { return first() ? k_first_console : k_second_console; }
dword other_place() { return first() ? k_second_console : k_first_console; }

s_socket_address place(dword address, word port)
{
	s_socket_address result;
	memset(&result, 0, sizeof(result));
	result.family = AF_INET;
	result.port = htons(port);
	result.address = address;
	return result;
}

// Notes the result of a call, and the error if it has failed: `failure` is the result that says so. Returns the result.
long result_of(const char *call, long result, long failure)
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

// The online library leaves the tables behind that signature_file.cpp makes, with room for 32 addresses each time they grow, and the lists of a player whose
// logon has failed. Their size in bytes hangs on how long an address is, so the addresses in them are counted for themselves.
static dword g_addresses_left, g_bytes_left;
static void note_block(const char *name, dword size)
{
	const dword k_message_list_tag = 0x8092, k_message_list_addresses = 2;           // s_message_list begins with two
	dword addresses = 0, tag = *(const dword *)name;
	if (tag > 0xffff)                        // four letters; the tags of the online library are numbers
	{
		note("still in use: %s", name);
		if (size % (32 * sizeof(void *)) == 0)
			addresses = size / sizeof(void *);
	}
	else
	{
		note("still in use: %x", tag);
		if (tag == k_message_list_tag)
			addresses = k_message_list_addresses;
	}
	g_addresses_left += addresses;
	g_bytes_left += size - addresses * sizeof(void *);
}

// Ends the network, and notes if it has left any memory behind.
void stop_network()
{
	dword blocks, bytes;
	if (WSACleanup() != 0 || XNetCleanup() != 0)
		note("the network does not stop");
	kernel_count_memory(&blocks, &bytes);
	note("stopped; blocks of memory still in use: %u", blocks);
	g_addresses_left = g_bytes_left = 0;
	kernel_name_blocks(note_block);
	if (blocks != 0 && g_setup.memory_refused == 0 && g_setup.disk_refused == 0)          // what is lost then are records, which are longer with 64 bits
		note("in these blocks: %u addresses, and %u bytes", g_addresses_left, g_bytes_left);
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
void start_with(const s_settings *settings, dword flags)
{
	start_network(k_parameters_no_settings);
	network_configure(settings, flags);
	wait_for_address();
}

// Makes the settings of a console whose address is fixed. The second name server may be 0.
s_settings fixed_address(dword address, dword router, dword name_server, dword second_name_server)
{
	s_settings settings;
	memset(&settings, 0, sizeof(settings));
	settings.ways = k_ways_fixed_address | k_ways_fixed_name_servers;
	settings.address = address;
	settings.mask = ADDRESS(255, 255, 255, 0);
	settings.router = router;
	settings.name_servers[0] = name_server;
	settings.name_servers[1] = second_name_server;
	return settings;
}

// Starts the network with a fixed address. `flags`: with 0 nothing is searched for.
void start_at(dword address, dword router, dword name_server, dword second_name_server, dword flags)
{
	s_settings settings = fixed_address(address, router, name_server, second_name_server);
	start_with(&settings, flags);
}

// Starts the network with an address that a DHCP server lends.
void start_with_a_lease()
{
	start_network(0);
	wait_for_address();
}

// Starts the network with the usual address of this console.
void start_here()
{
	start_at(own_place(), k_router, k_name_server, 0);
}

// ---- sockets

// Makes a socket and tries to bind it. Port 0 asks for a free port. Returns the socket even if binding fails, or INVALID_SOCKET if creation fails.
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

// calculations: calls what only computes, see calculations.cpp.
static void calculations_with_network()
{
	start_here();
	calculations();
	stop_network();
}

static const s_program g_programs[] = {
	{ "address", address },
	{ "lease", lease },
	{ "lease_ends", lease_ends },
	{ "datagrams", datagrams },
	{ "router", router },
	{ "stream", stream },
	{ "stream_ended_by_first", stream_ended_by_first },
	{ "long_stream", long_stream },
	{ "one_way_stream", one_way_stream },
	{ "connects_in_vain", connects_in_vain },
	{ "broadcast", broadcast },
	{ "secure", secure },
	{ "voices", voices },
	{ "secure_stream", secure_stream },
	{ "split", split },
	{ "many_packets", many_packets },
	{ "shut_down", shut_down },
	{ "match", match },
	{ "back_again", back_again },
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
	{ "search", search },
	{ "calculations", calculations_with_network },
	{ "kernel_ciphers", cipher_examples },
	{ "leftovers", leftovers },
	{ "rare_moments", rare_moments },
	{ "lost_piece", lost_piece },
	{ "address_from_a_server", address_from_a_server },
	{ "lease_with_a_name", lease_with_a_name },
	{ "impossible_settings", impossible_settings },
	{ "impossible_leases", impossible_leases },
	{ "ppp_chosen", ppp_chosen },
	{ "calls_too_early", calls_too_early },
	{ "network_without_memory", network_without_memory },
	{ "full_tables", full_tables },
	{ "probes_in_vain", probes_in_vain },
	{ "online", online },
	{ "router_tests", router_tests },
	{ "online_probes", online_probes },
	{ "direct_server", direct_server },
	{ 0, 0 },
};

// Runs the program named in the setup. This is the thread of the game; it ends with the program.
void run_program(void *)
{
	const s_program *const lists[] = { g_programs, g_more_programs };
	for (long i = 0; i < 2; i++)
		for (const s_program *program = lists[i]; program->name != 0; program++)
			if (_strnicmp(program->name, g_setup.run, sizeof(g_setup.run)) == 0)
			{
				program->function();
				note("the program has ended");
				return;
			}
	stop_with("there is no such program", 0);
}
