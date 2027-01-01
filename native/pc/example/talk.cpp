// The part of the example that calls the network library: two copies of the program find each other on their cable. Begin with talk.
//
// Each console calls to all that are on the cable until it has heard the other one, and until that one has said that it was heard, too. The library encrypts
// such packets with a key that all copies of one program have.
#include "example.h"
#include "xnet.h"
#include "network_functions.h"
#include "start_parameters.h"

const word k_port = 1001;         // of the consoles, not of the PC
const dword k_tries = 100;        // each lasts 100 ms at most

struct s_call { dword from; bool has_heard; char text[32]; };

// Starts the network with a fixed address, 192.0.2.1 or 192.0.2.2, which are for examples (RFC 5737). There is no server on this cable that could lend one.
static bool start_network()
{
	s_version version;                                  // WSAStartup says there which sockets it has
	s_parameters parameters = k_start_parameters;
	s_settings settings;
	s_console_address own;

	parameters.flags = k_parameters_no_settings;
	if (XNetStartup(&parameters) != 0 || WSAStartup(0x202, &version) != 0)
		return false;
	memset(&settings, 0, sizeof(settings));
	settings.ways = k_ways_fixed_address | k_ways_fixed_name_servers;
	settings.address = inet_addr(g_console_number == 1 ? "192.0.2.1" : "192.0.2.2");
	settings.mask = inet_addr("255.255.255.0");
	network_configure(&settings, 0);
	while (XNetGetTitleXnAddr(&own) == 0)
		Sleep(10);
	return true;
}

// Calls and listens. Returns whether both have heard each other.
static bool call_the_other(dword handle)
{
	s_socket_address everybody = { AF_INET, htons(k_port), k_address_everybody };
	s_call mine = { g_console_number, false }, other;

	snprintf(mine.text, sizeof(mine.text), "hello from console %u", (unsigned int)g_console_number);
	for (dword i = 0; i < k_tries; i++)
	{
		sendto(handle, (char *)&mine, sizeof(mine), 0, &everybody, sizeof(everybody));
		if (recvfrom(handle, (char *)&other, sizeof(other), 0, 0, 0) != sizeof(other) || other.from == g_console_number)
			continue;
		if (!mine.has_heard)
			printf("heard: %.*s\n", (int)sizeof(other.text), other.text);
		mine.has_heard = true;
		if (other.has_heard)
		{
			sendto(handle, (char *)&mine, sizeof(mine), 0, &everybody, sizeof(everybody));      // so that the other one can end, too
			return true;
		}
	}
	return false;
}

bool talk()
{
	const long k_on = 1, k_longest_wait = 100;          // milliseconds
	bool good = start_network();

	if (good)
	{
		dword handle = socket(AF_INET, SOCK_DGRAM, 0);
		s_socket_address own = { AF_INET, htons(k_port), 0 };
		setsockopt(handle, SOL_SOCKET, SO_BROADCAST, &k_on, sizeof(k_on));
		setsockopt(handle, SOL_SOCKET, SO_RCVTIMEO, &k_longest_wait, sizeof(k_longest_wait));
		good = bind(handle, &own, sizeof(own)) == 0 && call_the_other(handle);
		Sleep(50);                                      // the last packet goes out
		closesocket(handle);
	}
	WSACleanup();
	XNetCleanup();
	return good;
}
