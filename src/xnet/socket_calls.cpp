// The calls of Windows Sockets: the public entries, and `call_...`, the methods that do the work or hand it on to sockets.cpp.
// Begin with acquire_socket and call_socket; most other methods acquire the socket. Options and `select` have files of their own,
// socket_options.cpp and socket_select.cpp.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// A call returns 0 or a number of bytes, or SOCKET_ERROR after an error, which WSAGetLastError tells. The exceptions: `socket`
// returns a handle or INVALID_SOCKET. `select` counts each entry that tests ready, even within one set, or returns SOCKET_ERROR.
// WSAGetOverlappedResult returns true or false and inet_addr an address or INADDR_NONE. The comments below say only what is
// not as everywhere.
// To send or receive with an s_overlapped may give SOCKET_ERROR and WSA_IO_PENDING: the request goes on by itself. Until it is
// done, which WSAGetOverlappedResult tells or waits for, the buffers, the s_overlapped and, when receiving, the room for the
// address of the sender have to stay.

// ---- the public entries. Their methods are further down, or in socket_options.cpp and socket_select.cpp

// Makes a socket for a stream or for datagrams.
// @retail 0x3cd188
dword __stdcall socket(long family, long type, long protocol)
{
	return g_network_stack->call_socket(family, type, protocol);
}

// Closes a socket. A connected stream may still send what waits, see SO_LINGER.
// @retail 0x3cd193
long __stdcall closesocket(dword handle)
{
	return g_network_stack->call_closesocket(handle);
}

// Closes one or both directions of a socket: SD_RECEIVE, SD_SEND, anything else for both.
// @retail 0x3cd19e
long __stdcall shutdown(dword handle, long how)
{
	return g_network_stack->call_shutdown(handle, how);
}

// Gets how much can be read (FIONREAD), or sets whether calls wait (FIONBIO).
// @retail 0x3cd1a9
long __stdcall ioctlsocket(dword handle, long command, dword *argument)
{
	return g_network_stack->call_ioctlsocket(handle, command, argument);
}

// Sets a socket option from `value`. Numeric options use one byte if `size` is under four. Returns 0 or SOCKET_ERROR.
// @retail 0x3cd1b4
long __stdcall setsockopt(dword handle, long level, long option, const void *value, long size)
{
	return g_network_stack->call_setsockopt(handle, level, option, (const char *)value, size);
}

// Gives an option of a socket; `size` is the room for it and becomes its size.
// @retail 0x3cd1c3
long __stdcall getsockopt(dword handle, long level, long option, char *value, long *size)
{
	return g_network_stack->call_getsockopt(handle, level, option, value, size);
}

// Gives a socket the port in `address`. Port 0 lets the stack choose under the usual sharing rules. The IP address must be 0.
// @retail 0x3cd1d2
long __stdcall bind(dword handle, const s_socket_address *address, long size)
{
	return g_network_stack->call_bind(handle, address, size);
}

// Connects a stream, or sets the address of the other side for datagrams.
// @retail 0x3cd1dd
long __stdcall connect(dword handle, const s_socket_address *address, long size)
{
	return g_network_stack->call_connect(handle, address, size);
}

// Keeps each ready socket once per set but counts ready entries. A zero timeout polls and a null timeout waits indefinitely.
// @retail 0x3cd1e8
long __stdcall select(long count, s_fd_set *read, s_fd_set *write, s_fd_set *except, const s_wait *timeout)
{
	return g_network_stack->call_select(count, read, write, except, &timeout->seconds);
}

// Gives the result of an overlapped request, and waits for it if `wait` is set. True if the request was good, false if it has failed
// or is not done yet (WSA_IO_INCOMPLETE).
// @retail 0x3cd1f7
long __stdcall WSAGetOverlappedResult(dword handle, s_overlapped *overlapped, dword *bytes, long wait, dword *flags)
{
	return g_network_stack->call_get_overlapped_result(handle, overlapped, bytes, wait, flags);
}

// Cancels the overlapped requests of a socket. Not a call of Windows Sockets.
// @retail 0x3cd206
long __stdcall cancel_socket_requests(dword handle)
{
	return g_network_stack->call_cancel_requests(handle);
}

// Receives up to `size` bytes. Returns the byte count, 0 at the end of a stream or SOCKET_ERROR on failure.
// @retail 0x3cd211
long __stdcall recv(dword handle, char *data, dword size, dword flags)
{
	return g_network_stack->call_recv(handle, data, size, flags);
}

// Receives into the first of `buffers`, if wanted as an overlapped request.
// @retail 0x3cd21c
long __stdcall WSARecv(dword handle, s_buffer *buffers, dword count, dword *bytes, dword *flags, s_overlapped *overlapped, void *completion)
{
	return g_network_stack->call_wsa_recv(handle, buffers, count, bytes, flags, overlapped, completion);
}

// Receives up to `size` bytes and reports the sender's address if asked. Returns the byte count or SOCKET_ERROR.
// @retail 0x3cd22b
long __stdcall recvfrom(dword handle, char *data, dword size, dword flags, s_socket_address *address, long *address_size)
{
	return g_network_stack->call_recvfrom(handle, data, size, flags, address, address_size);
}

// Sends up to `size` bytes to the connected peer. Ignores `flags`. Returns the byte count or SOCKET_ERROR.
// @retail 0x3cd23a
long __stdcall send(dword handle, const char *data, dword size, dword flags)
{
	return g_network_stack->call_send(handle, data, size, flags);
}

// Sends several buffers, if wanted as an overlapped request.
// @retail 0x3cd245
long __stdcall WSASend(dword handle, s_buffer *buffers, dword count, dword *bytes, dword flags, s_overlapped *overlapped, void *completion)
{
	return g_network_stack->call_wsa_send(handle, buffers, count, bytes, flags, overlapped, completion);
}

// Sends up to `size` bytes to `address`. A stream ignores the address. Returns the byte count or SOCKET_ERROR.
// @retail 0x3cd254
long __stdcall sendto(dword handle, char *data, dword size, dword flags, const s_socket_address *address, long address_size)
{
	return g_network_stack->call_sendto(handle, data, size, flags, address, address_size);
}

// Sends several buffers to an address, if wanted as an overlapped request. A stream ignores the address.
// @retail 0x3cd263
long __stdcall WSASendTo(dword handle, s_buffer *buffers, dword count, dword *bytes, dword flags, const s_socket_address *address, long size,
	s_overlapped *overlapped, void *completion)
{
	return g_network_stack->call_wsa_send_to(handle, buffers, count, bytes, flags, address, size, overlapped, completion);
}

// Returns the thread's current last-error value, which socket calls share with other calls to SetLastError.
// @retail 0x3cd718
dword __stdcall WSAGetLastError()
{
	return GetLastError();
}

// Reads an address in text form and gives it in network order. It has one to four numbers, decimal, octal (0..) or hexadecimal
// (0x..); the last number fills all bytes that are left, and each other one is a byte. Bits that have no room are lost. Between two numbers
// can be a dot, spaces or nothing: "08" is a 0 and an 8. An empty text gives 0. Returns INADDR_NONE if it is no address.
// @retail 0x3ce01e
dword __stdcall inet_addr(const char *name)
{
	const byte *text = (const byte *)name;
	dword parts[4];
	dword count = 0;
	// Read up to four numbers. Spaces can surround a number and the separating dot is optional.
	for (;;)
	{
		while (*text == ' ')
			text++;
		if (count >= 4)
			break;
		byte c = *text;
		if (c == 0)
			goto done;
		dword value = 0;
		// one number: hexadecimal, octal or decimal
		if (c == '0' && (text[1] == 'x' || text[1] == 'X'))
		{
			text += 2;
			const byte *start = text;
			for (;; text++)
			{
				c = *text;
				if (c >= '0' && c <= '9')
					value = (value << 4) + c - '0';
				else if (c >= 'a' && c <= 'f')
					value = (value << 4) + c - 'a' + 10;
				else if (c >= 'A' && c <= 'F')
					value = (value << 4) + c - 'A' + 10;
				else
					break;
			}
			if (start == text)
				return INADDR_NONE;
		}
		else if (c == '0')
		{
			do
			{
				value = value * 8 + c - '0';
				c = *++text;
			}
			while (c >= '0' && c <= '7');
		}
		else if (c >= '1' && c <= '9')
		{
			do
			{
				value = value * 10 + c - '0';
				c = *++text;
			}
			while (c >= '0' && c <= '9');
		}
		else
			break;
		while (*text == ' ')
			text++;
		if (*text == '.')
			text++;
		parts[count++] = value;
	}
	if (*text != 0)
		return INADDR_NONE;
done:               // The end of the text can finish an address with fewer than four parts.
	// puts the numbers together; the last one fills all bytes that are left
	dword address;
	switch (count)
	{
	case 1:
		address = parts[0];
		break;
	case 2:
		address = (parts[0] << 24) | (parts[1] & 0xffffff);
		break;
	case 3:
		address = (parts[0] << 8 | (parts[1] & 0xff)) << 16 | (parts[2] & 0xffff);
		break;
	case 4:
		address = ((parts[0] << 8 | (parts[1] & 0xff)) << 8 | (parts[2] & 0xff)) << 8 | (parts[3] & 0xff);
		break;
	default:
		address = 0;
		break;
	}
	return _byteswap_ulong(address);
}

// Turns a number of four bytes from the console's order into that of the network, or back.
// @retail 0x3ce17b
dword __stdcall htonl(dword number)
{
	return _byteswap_ulong(number);
}

// Turns a number of two bytes from the console's order into that of the network, or back.
// @retail 0x3ce184
word __stdcall htons(word number)
{
	return _byteswap_ushort(number);
}

// Marks a socket as used by a call and returns it. At the end the caller has to let it go with let_go, unless it has closed the socket, whose memory
// may be gone then. Returns 0 if the handle is no socket or another call uses it; the thread gets the error.
// @retail 0x3cd748
s_socket *__stdcall acquire_socket(dword handle)
{
	s_socket *socket = FROM_SHORT_ADDRESS(s_socket, handle);
	dword error;
	if (socket != 0 && handle != INVALID_SOCKET)
	{
		dword was = acquire_signature(&socket->signature);
		if (was == k_signature_free)
			return socket;
		error = was == k_signature_in_use ? WSAEINPROGRESS : WSAENOTSOCK;
	}
	else
		error = WSAENOTSOCK;
	SetLastError(error);
	return 0;
}

// Fills in a request that receives into `buffer`. `address`: where the address of the sender goes, or 0.
__forceinline void set_receive_request(s_receive_request *request, const s_buffer *buffer, dword *bytes, dword flags, s_overlapped *overlapped,
	s_socket_address *address)
{
	request->data = buffer->data;
	request->size = buffer->size;
	request->flags = flags;
	request->bytes = bytes;
	request->overlapped = overlapped;
	request->address = address;
}

// Receives with a request; `flags` gets its flags at the end. Returns the error for the thread, 0 if there was none.
__forceinline long receive_with(c_stack *stack, s_socket *socket, s_receive_request *request, dword *flags)
{
	long status = stack->socket_receive(socket, request);
	*flags = request->flags;
	return error_of(status);
}

// Fills in a request that sends the content of several buffers. The address is left to the caller.
__forceinline void set_send_request(s_send_request *request, s_buffer *buffers, dword count, s_overlapped *overlapped)
{
	request->overlapped = overlapped;
	request->buffers = buffers;
	request->buffer_count = (word)count;
	request->size = buffers_size(buffers, count);
}

// Sends with a request; `bytes` gets how much was taken. Returns the error for the thread, 0 if there was none.
__forceinline long send_with(c_stack *stack, s_socket *socket, s_send_request *request, dword *bytes)
{
	long error;
	long status = stack->socket_send(socket, request);
	if (SUCCEEDED(status))
	{
		*bytes = request->size;
		error = 0;
	}
	else
		error = RtlNtStatusToDosError(status);
	return error;
}

// ---- the methods. Nearly all begin with the same two steps, "are the sockets started?" and acquire_socket, and end with letting go of the
// socket and reporting the error. Not so call_socket, which makes the socket, call_closesocket, which closes it, and call_recvfrom and
// call_sendto, which leave all that to the method that they call.

// Makes a socket. Protocol k_protocol_split makes one for datagrams that begin with the size of their encrypted part. With 0 for
// the type or the protocol, that follows from the other one; if both are 0, it is a stream.
// @retail 0x3cf777
dword c_stack::call_socket(long family, long type, long protocol)
{
	if (!check_started(this))
		return INVALID_SOCKET;
	dword error;
	if (family != 0 && family != AF_INET)
	{
		error = WSAEAFNOSUPPORT;
		goto failed;
	}
	if (type != 0 && type != SOCK_STREAM && type != SOCK_DGRAM)
	{
		error = WSAESOCKTNOSUPPORT;
		goto failed;
	}
	if (protocol != 0 && protocol != k_protocol_tcp && protocol != k_protocol_udp && protocol != k_protocol_split)
	{
		error = WSAEPROTONOSUPPORT;
		goto failed;
	}
	// what was left open follows from the other one; then the two must fit together
	if (type == 0)
		type = protocol == k_protocol_udp || protocol == k_protocol_split ? SOCK_DGRAM : SOCK_STREAM;
	if (protocol == 0)
		protocol = type == SOCK_DGRAM ? k_protocol_udp : k_protocol_tcp;
	if ((type == SOCK_STREAM) != (protocol == k_protocol_tcp))
	{
		error = WSAEPROTONOSUPPORT;
		goto failed;
	}
	s_irql irql;
	irql.raise();
	s_socket *socket;
	socket = socket_allocate(type == SOCK_STREAM, 0);
	if (socket != 0)
	{
		socket->set(k_socket_held);
		if (protocol == k_protocol_split)
			socket->set(k_socket_split);
		LINK_INSERT_LAST(&sockets, (LIST_ENTRY *)socket);
		irql.lower();
		return SHORT_ADDRESS(socket);
	}
	irql.lower();
	SetLastError(WSAENOBUFS);
	return INVALID_SOCKET;
failed:
	SetLastError(error);
	return INVALID_SOCKET;
}

// Closes a socket. A connected stream has some time to send what waits (SO_LINGER, or that of the parameters); with SO_LINGER and
// a time of 0 it ends at once.
// @retail 0x3cf621
long c_stack::call_closesocket(dword handle)
{
	if (!check_started(this))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	long status;
	s_irql irql;
	irql.raise();
	if (socket->flags & k_socket_gone)
	{
		socket_free(socket);
		status = 0;
	}
	else
	{
		socket->clear(k_socket_held);
		status = socket_close(socket, 0);
	}
	irql.lower();
	if (report_error(error_of(status)))
		return SOCKET_ERROR;
	return 0;
}

// Closes one or both directions of a socket (`how`: SD_RECEIVE, SD_SEND, anything else for both). Returns an error for a stream
// that is not connected.
// @retail 0x3cd893
long c_stack::call_shutdown(dword handle, long how)
{
	if (!check_started(this))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	long parts;
	switch (how)
	{
	case SD_RECEIVE: parts = k_socket_receive_closed; break;
	case SD_SEND: parts = k_socket_send_closed; break;
	default: parts = k_socket_receive_closed | k_socket_send_closed; break;
	}
	long error, status;
	if (!(socket->flags & k_socket_stream))
		status = udp_shutdown(socket, parts);
	else
	{
		if (!(socket->flags & k_socket_connected))
		{
			error = WSAENOTCONN;
			goto done;
		}
		status = tcp_shutdown(socket, parts, 1);
	}
	error = error_of(status);
done:
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Gives a socket the port in `address`. Port 0 lets the stack choose under the usual sharing rules. The IP address must be 0. Fails if
// the socket has a port already.
// @retail 0x3ce595
long c_stack::call_bind(dword handle, const s_socket_address *address, long)
{
	long error = socket_start_error();
	if (report_error(error))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	if (socket->flags & k_socket_bound)
		error = WSAEINVAL;
	else if (address->address != 0)
		error = WSAEADDRNOTAVAIL;
	else
		error = error_of(socket_bind(socket, address->port));
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Connects a stream and waits until the connection is established or has failed; a non-blocking socket gets WSAEWOULDBLOCK at once if the
// connect has begun. For datagrams it only sets the address of the other side, or takes it back for address and port 0; if that
// changes something, the datagrams that were not read yet are lost. With an address, a socket without a port gets one (udp_connect).
// @retail 0x3ce619
long c_stack::call_connect(dword handle, const s_socket_address *address, long)
{
	if (!check_started(this))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	long error;
	if ((socket->flags & k_socket_connected) && (socket->flags & k_socket_stream))
		error = WSAEISCONN;
	else
	{
		long status;
		dword remote = address->address;
		s_port port(address->port);
		if (is_dead_address(remote))
			status = NET_ERROR(WSAEHOSTUNREACH);
		else if (!(socket->flags & k_socket_stream))
			status = udp_connect(socket, remote, port);
		else if (socket->flags & k_socket_non_blocking)
		{
			status = tcp_connect(socket, remote, port, 0);
			if (SUCCEEDED(status))
				status = NET_ERROR(WSAEWOULDBLOCK);
		}
		else
		{
			status = tcp_connect(socket, remote, port, 0);
			if (SUCCEEDED(status))
			{
				status = socket_wait(socket, k_event_connected, 0);
				socket->set(k_socket_connect_reported);
			}
		}
		error = error_of(status);
	}
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Receives into one buffer. Returns the number of bytes; 0 if a stream has ended.
// @retail 0x3cefd1
long c_stack::call_recv(dword handle, char *data, dword size, dword flags)
{
	if (!check_started(this))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	dword result;
	s_receive_request request;
	request.data = (byte *)data;
	request.size = size;
	request.address = 0;
	request.flags = flags;
	request.bytes = &result;
	request.overlapped = 0;
	long error = error_of(socket_receive(socket, &request));
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return result;
}

// Receives into the first of `buffers`; the others are not used. There are no completion routines.
// @retail 0x3cf062
long c_stack::call_wsa_recv(dword handle, s_buffer *buffers, dword, dword *bytes, dword *flags, s_overlapped *overlapped, void *)
{
	if (!check_started(this))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	s_receive_request request;
	set_receive_request(&request, buffers, bytes, *flags, overlapped, 0);
	long error = receive_with(this, socket, &request, flags);
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Receives into one buffer and tells the address of the sender if asked. Returns the number of bytes or SOCKET_ERROR.
// @retail 0x3cf6b2
long c_stack::call_recvfrom(dword handle, char *data, dword size, dword flags, s_socket_address *address, long *address_size)
{
	s_buffer buffer;
	buffer.size = size;
	buffer.data = (byte *)data;
	if (call_wsa_recv_from(handle, &buffer, 1, &size, &flags, address, address_size, 0, 0) == 0)
		return size;
	return SOCKET_ERROR;
}

// Receives into the first of `buffers` and tells the address of the sender, if `address` is not 0. It then needs room for a whole
// s_socket_address: that is cleared and `size` gets its size, whatever the caller has put there.
// @retail 0x3cf0ff
long c_stack::call_wsa_recv_from(dword handle, s_buffer *buffers, dword, dword *bytes, dword *flags, s_socket_address *address, long *size,
	s_overlapped *overlapped, void *)
{
	if (!check_started(this))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	s_receive_request request;
	set_receive_request(&request, buffers, bytes, *flags, overlapped, address);
	if (address != 0)
	{
		memset(address, 0, sizeof(*address));
		*size = sizeof(*address);
		address->family = AF_INET;
	}
	long error = receive_with(this, socket, &request, flags);
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Sends one buffer. Returns the number of bytes.
// @retail 0x3cf1bd
long c_stack::call_send(dword handle, const char *data, dword size, dword)
{
	if (!check_started(this))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	s_buffer buffer;
	buffer.size = size;
	buffer.data = (byte *)data;
	s_send_request request;
	request.overlapped = 0;
	request.buffers = &buffer;
	request.buffer_count = 1;
	request.size = size;
	request.address = 0;
	long error = error_of(socket_send(socket, &request));
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return request.size;
}

// Sends the content of several buffers with one request: one datagram, or the next bytes of a stream. `bytes` tells how much was
// taken; a stream may take only a part. There are no completion routines.
// @retail 0x3cf252
long c_stack::call_wsa_send(dword handle, s_buffer *buffers, dword count, dword *bytes, dword, s_overlapped *overlapped, void *)
{
	if (!check_started(this))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	s_send_request request;
	set_send_request(&request, buffers, count, overlapped);
	request.address = 0;
	long error = send_with(this, socket, &request, bytes);
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Sends one buffer to an address. A stream ignores the address. Returns the number of bytes or SOCKET_ERROR.
// @retail 0x3cf6f3
long c_stack::call_sendto(dword handle, char *data, dword size, dword flags, const s_socket_address *address, long address_size)
{
	s_buffer buffer;
	buffer.size = size;
	buffer.data = (byte *)data;
	if (call_wsa_send_to(handle, &buffer, 1, &size, flags, address, address_size, 0, 0) == 0)
		return size;
	return SOCKET_ERROR;
}

// Sends the content of several buffers to an address with one request, see call_wsa_send. For a stream the address does not
// count.
// @retail 0x3cf2ed
long c_stack::call_wsa_send_to(dword handle, s_buffer *buffers, dword count, dword *bytes, dword, const s_socket_address *address, long,
	s_overlapped *overlapped, void *)
{
	long error = socket_start_error();
	if (report_error(error))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	long status;
	s_send_request request;
	set_send_request(&request, buffers, count, overlapped);
	if (!(socket->flags & k_socket_stream) && address != 0)
	{
		// can a datagram go there, and may this socket send to everybody? Without a port the socket gets one
		dword remote = address->address;
		if (remote == 0 || address->port == 0 || ((byte)remote == k_loopback_network && remote != k_address_loopback)
			|| (s_ip_address(remote).multicast() && remote != k_address_everybody && !(socket->flags & k_socket_plain)))
		{
			error = WSAEADDRNOTAVAIL;
			goto done;
		}
		if (remote == k_address_everybody && !(socket->flags & k_socket_broadcast))
		{
			error = WSAEACCES;
			goto done;
		}
		if (!(socket->flags & k_socket_bound))
		{
			status = socket_bind(socket, 0);
			if (FAILED(status))
			{
				error = RtlNtStatusToDosError(status);
				goto done;
			}
		}
		request.address = (s_socket_address *)address;
	}
	else
		request.address = 0;
	error = send_with(this, socket, &request, bytes);
done:
	let_go(socket);
	if (report_error(error))
		return SOCKET_ERROR;
	return 0;
}

// Gives the result of an overlapped request, and waits for its event if `wait` is set. A request that still runs after that is ended: it
// was good if it has moved any bytes, else it has failed with WSAECANCELLED. True, with the number of bytes and the flags, if the request was
// good. False if there is no result yet (WSA_IO_INCOMPLETE) or the request has failed.
// @retail 0x3cea9b
long c_stack::call_get_overlapped_result(dword handle, s_overlapped *overlapped, dword *bytes, long wait, dword *flags)
{
	if (!check_started(this))
		return 0;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return 0;
	if (overlapped->status == k_status_pending && wait)
	{
		// if the request is still pending when the wait returns, it ends here with what it has
		WaitForSingleObject(overlapped->event, INFINITE);
		s_irql irql;
		irql.raise();
		if (overlapped->status == k_status_pending)
			socket_finish_request(socket, overlapped->request, overlapped->bytes != 0 ? 0 : NET_ERROR(WSAECANCELLED));
		irql.lower();
	}
	long status = overlapped->status;
	if (status != k_status_pending && SUCCEEDED(status))
	{
		*bytes = overlapped->bytes;
		*flags = overlapped->flags;
	}
	long error = status == k_status_pending ? WSA_IO_INCOMPLETE : error_of(status);
	let_go(socket);
	if (report_error(error))
		return 0;
	return 1;
}

// Ends the waiting requests of a socket with WSAECANCELLED.
// @retail 0x3ceb6f
long c_stack::call_cancel_requests(dword handle)
{
	if (!check_started(this))
		return SOCKET_ERROR;
	s_socket *socket = acquire_socket(handle);
	if (socket == 0)
		return SOCKET_ERROR;
	s_irql irql;
	irql.raise();
	socket_finish_request(socket, socket->receive, NET_ERROR(WSAECANCELLED));
	socket_finish_request(socket, socket->send, NET_ERROR(WSAECANCELLED));
	irql.lower();
	let_go(socket);
	return 0;
}
