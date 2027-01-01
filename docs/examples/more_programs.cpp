#include "programs.h"

static void hello()
{
	start_here();
	dword socket = open_socket(SOCK_DGRAM, 5000, _plain);
	if (first())
	{
		send_text(socket, "hello", other_place(), 5000);
		Sleep(100);  // Give the sender time to resolve the address and transmit.
	}
	else
	{
		s_socket_address from;
		set_option(socket, SO_RCVTIMEO, 1000);
		receive_text(socket, &from);
	}
	closesocket(socket);
	stop_network();
}

const s_program g_more_programs[] = { { "hello", hello }, {} };

// Keep the two file stubs that the simulated console expects from this file.
bool close_file(void *) { return false; }
bool transfer_file(void *, void *, dword, const int64 *, bool, dword *) { return false; }
