// The part of the title that starts the network. It calls the network library src/xnet, whose page is docs/NATIVE_NETWORK.md.
#include "xnet.h"
#include "network_functions.h"
#include "start_parameters.h"
#include "title.h"

bool network_begin()
{
	static s_version version;                          // WSAStartup says there which sockets it has

	// The parameters say how much memory the library takes, and how patient it is. From here on it looks for an address by itself, with DHCP
	return XNetStartup(&k_start_parameters) == 0 && WSAStartup(0x202, &version) == 0;
}

bool network_has_address()
{
	s_console_address own;

	if (XNetGetTitleXnAddr(&own) == 0)                 // the search goes on
		return false;
	note("the address of this console: %a", own.address);
	return true;
}

void network_end()
{
	long sockets = WSACleanup(), network = XNetCleanup();
	note("the network ends: %d, %d", sockets, network);
}
