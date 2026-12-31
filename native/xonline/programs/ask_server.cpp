// The way to the made-up servers: a plain socket of the network library. This file reads the headers of that library, the others of this folder those of
// the online library.
#include "console.h"
#include "programs.h"

dword ask_server(word port, const void *question, dword size, void *answer, dword room)
{
	s_socket_address server;
	memset(&server, 0, sizeof(server));
	server.family = AF_INET;
	server.port = htons(port);
	server.address = ADDRESS(192, 0, 2, 88);
	dword handle = open_socket(SOCK_DGRAM, 0, _plain);
	set_option(handle, SO_RCVTIMEO, 5000);
	long sent = sendto(handle, (char *)question, size, 0, &server, sizeof(server));
	if (sent != (long)size)
		note("the question does not go out: error %u", WSAGetLastError());
	long received = recvfrom(handle, (char *)answer, room, 0, 0, 0);
	closesocket(handle);
	return received < 0 ? 0 : received;
}
