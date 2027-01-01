// The two calls of Windows Sockets with which a program takes connections of others. The library can do that, but the game never does, so the
// calls themselves are not in the executable, and not in src/xnet. A port that wants them can take these.
#include "console.h"

// Lets a stream wait for connections: up to `most` of them stay until the program accepts them. The socket must have a port. Returns 0.
long stream_listen(dword handle, byte most)
{
	s_socket *socket = FROM_SHORT_ADDRESS(s_socket, handle);
	s_irql irql;
	irql.raise();
	socket->child_limit = most;
	socket->state = k_state_listen;
	irql.lower();
	return 0;
}

// Takes the oldest connection that others have made to a listening stream, and waits for one if there is none, as long as SO_RCVTIMEO says.
// `address` gets the other side. Returns the socket of the connection, or INVALID_SOCKET after an error, which WSAGetLastError tells.
dword stream_accept(dword handle, s_socket_address *address)
{
	s_socket *socket = FROM_SHORT_ADDRESS(s_socket, handle);
	long status = g_network_stack->socket_wait(socket, k_event_child, socket->receive_timeout);
	if (FAILED(status))
	{
		SetLastError(RtlNtStatusToDosError(status));
		return INVALID_SOCKET;
	}
	s_irql irql;
	irql.raise();
	s_socket *child = socket->first_connected_child();
	socket->remove_child(child);
	child->change_flags(0xffffffff, k_socket_held);    // the program has its handle from now on
	address->family = AF_INET;
	address->port = child->remote_port;
	address->address = child->remote_address.value;
	irql.lower();
	return SHORT_ADDRESS(child);
}
