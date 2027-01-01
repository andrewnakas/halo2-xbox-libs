// Datagrams (UDP): receiving, sending, and the address of the other side. Packets that come in begin with udp_check_packet, the
// requests of the program with udp_receive, udp_send, udp_connect and udp_shutdown.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// Returns true for a port at which the packets of the channels come in: the usual one, or `own`, which this console has instead
// (c_stack::port).
__forceinline bool is_secure_port(word port, word own)
{
	return port == k_channel_port || port == own;
}

// Checks a UDP header and hands the packet on: to receive_protected_packet if it came to the port of the channels, else to DHCP,
// to the name lookup, or to the sockets. A damaged one is dropped. For a packet from this console itself the checksum is not
// looked at, and it never goes to DHCP or the lookup.
// @retail 0x3d586b
void c_stack::udp_check_packet(s_packet *packet, s_ip_header *ip, s_udp_header *udp, dword size)
{
	if (size < sizeof(s_udp_header))
		return;
	if (_byteswap_ushort(udp->size) != size || udp->destination == 0 || udp->source == 0)
		return;
	if (is_secure_port(udp->destination, this->port))
		receive_protected_packet(packet, ip, udp, size);
	else if (ip->destination.value != k_address_no_ip)    // only protected packets can go without an address
	{
		if (!(packet->flags & k_packet_loopback))
		{
			if (udp->checksum != 0)
			{
				s_pseudo_header pseudo;
				pseudo.fill(ip->source.value, ip->destination.value, k_protocol_udp, udp->size);
				if (checksum_add_3dfe90(checksum_add_3dfe90(0, &pseudo, sizeof(pseudo)), udp, size) != k_checksum_good)
					return;
			}
			if (udp->destination == k_dhcp_client_port)
			{
				dhcp_receive(packet, udp, size - sizeof(s_udp_header));
				return;
			}
			if (udp->destination == k_lookup_port)
			{
				lookup_receive(packet, udp, size - sizeof(s_udp_header));
				return;
			}
		}
		if (ip->source.value != 0)
		{
			s_port destination = udp->destination;
			s_port source = udp->source;
			udp_receive_packet(packet, ip, source, destination, udp + 1, size - sizeof(s_udp_header), 0, 0);
		}
	}
}

// Gives a datagram, plain or decrypted, to the socket that it is for, or to every socket that wants it if it went to everybody.
// A plain one is dropped if the socket has not allowed that (k_socket_plain), unless it was sent by this console to itself; a plain one to
// everybody needs that in any case. A protected one to everybody has the sender's address k_address_no_ip (0.0.0.1), to which nobody can
// answer: whoever wants an answer has to put an address of its own into the data (XNetGetTitleXnAddr). `clear`: the clear part of a split
// datagram.
// @retail 0x3df8d3
void c_stack::udp_receive_packet(s_packet *packet, s_ip_header *ip, s_port source, s_port destination, const void *data, dword size,
	const void *clear, dword clear_size)
{
	s_ip_address to = ip->destination;
	s_ip_address from = ip->source;
	long found = 0;               // noted, but as in the original nothing depends on it: the test below ends a function that ends there anyway
	long split = (packet->flags & k_packet_type) == k_packet_secure_split;
	if (to.value == k_address_everybody)
	{
		// to every socket with this port that has asked for such packets
		for (s_socket *socket = next_socket(0); socket != 0; socket = next_socket(socket))
		{
			if ((socket->flags & (k_socket_bound | k_socket_receive_closed | k_socket_split | k_socket_stream)) == k_socket_bound
				&& socket->port == destination.value
				&& (socket->remote_address.value == from.value || socket->remote_address.value == 0)
				&& (socket->remote_port == source.value || socket->remote_port == 0) && (socket->flags & k_socket_broadcast)
				&& ((packet->flags & k_packet_type) >= k_packet_message || (socket->flags & k_socket_plain)))
			{
				udp_deliver(socket, from, source.value, data, size, 0, 0, 0);
				found = 1;
			}
		}
		if (!found)
			return;
	}
	else
	{
		s_socket *socket = socket_find(destination.value, from.value, source.value, SOCK_DGRAM, 0);
		if ((packet->flags & k_packet_type) < k_packet_message && !(packet->flags & k_packet_loopback) && (socket == 0 || !(socket->flags & k_socket_plain)))
			return;
		if (socket != 0 && (socket->flags & k_socket_bound) && !(socket->flags & k_socket_receive_closed) && ((socket->flags & k_socket_split) || !split))
			udp_deliver(socket, from, source.value, data, size, clear, clear_size, split);
	}
}

// Gives a datagram to a waiting request, or keeps it as long as less than `receive_size` bytes are kept, even if it goes beyond
// that; else, or without memory, it is lost. If it does not fit into the request, the rest is lost, and the request ends with
// WSAEMSGSIZE. `split` puts the size of the encrypted part in front, in two bytes.
// @retail 0x3df710
void c_stack::udp_deliver(s_socket *socket, s_ip_address address, word port, const void *data, dword size, const void *clear, dword clear_size, long split)
{
	s_buffer buffers[3];
	dword count;
	dword total = size;
	dword first_size;
	// the pieces of the data, with the size in front for a split packet
	if (split)
	{
		first_size = size;
		buffers[0].data = (byte *)&first_size;
		buffers[0].size = sizeof(word);    // of `first_size` only the lower half
		buffers[1].data = (byte *)data;
		buffers[1].size = size;
		buffers[2].data = (byte *)clear;
		buffers[2].size = clear_size;
		count = 3;
		total = size + clear_size + sizeof(word);
	}
	else
	{
		buffers[0].data = (byte *)data;
		buffers[0].size = size;
		count = 1;
	}
	// somebody waits for it: hand over as much as fits
	s_receive_request *request = socket->receive;
	if (request != 0)
	{
		s_overlapped *overlapped = request->overlapped;
		tell_address(request, address, port);
		dword part = MIN(total, request->size);
		buffers_read(buffers, count, 0, request->data, part);
		overlapped->bytes = part;
		long status;
		if (part < total)
		{
			overlapped->flags = MSG_PARTIAL;
			status = NET_ERROR(WSAEMSGSIZE);
		}
		else
		{
			overlapped->flags = 0;
			status = 0;
		}
		socket_finish_request(socket, request, status);
	}
	// keep it for later
	else if (socket->received_size < (dword)socket->receive_size)
	{
		s_received *entry = (s_received *)heap_allocate(total + k_received_header_size, k_received_tag);
		if (entry != 0)
		{
			buffers_read(buffers, count, 0, entry->data, total);
			entry->address = address.value;
			entry->port = port;
			entry->size = total;
			socket->received_size += total;
			LINK_INSERT_LAST(&socket->received, &entry->link);
			if (socket->flags & k_event_readable)
				KeSetEvent(&socket->event, 1, 0);
		}
	}
}

// Gives a request the oldest datagram, or keeps the request if there is none (socket_keep_receive). If it does not fit, the rest
// is lost. Returns 0, WSAEMSGSIZE as a status in that case, or what socket_keep_receive gives.
// @retail 0x3df2f3
long c_stack::udp_receive(s_socket *socket, s_receive_request *request)
{
	long status;
	s_irql irql;
	irql.raise();
	s_received *entry = (s_received *)socket->received.Flink;
	if (&entry->link == &socket->received)
	{
		status = socket_keep_receive(socket, request);
		irql.lower();
		return status;
	}
	LINK_REMOVE(&entry->link);
	socket->received_size -= entry->size;
	irql.lower();
	tell_address(request, *(s_ip_address *)&entry->address, entry->port);
	dword size = entry->size;
	if (size <= request->size)
	{
		request->flags = 0;
		status = 0;
	}
	else
	{
		size = request->size;
		request->flags = MSG_PARTIAL;
		status = NET_ERROR(WSAEMSGSIZE);
	}
	*request->bytes = size;
	memcpy(request->data, entry->data, size);
	heap_free(entry);
	return status;
}

// Sends a datagram to the address of the request, or else to that of the socket. `flags`: more flags for the packet. What goes to
// a made-up address is protected; what goes to everybody, too, unless the socket may talk plainly; all else is plain, and leaves
// the console only if the socket may do that. Returns 0 once the packet is handed on, even if it is dropped then, or a status if
// none was made. The steps: the address, the parts of a split datagram, the type of the packet, its size, then the packet itself.
// @retail 0x3df3b2
long c_stack::udp_send(s_socket *socket, s_send_request *request, long flags)
{
	s_ip_address address;
	word port;
	s_route **route;
	const s_socket_address *to = request->address;
	// Use the route saved on the socket only when sending to its usual peer.
	if (to != 0)
	{
		address.value = to->address;
		port = to->port;
		route = 0;
	}
	else
	{
		address.value = socket->remote_address.value;
		port = socket->remote_port;
		route = &socket->route;
	}
	if (is_dead_address(address.value))
		return NET_ERROR(WSAEHOSTUNREACH);
	long split = HAS_FLAG(socket->flags, k_socket_split);
	dword start = 0;                  // of the data in the buffers
	dword size = request->size;       // of the secret part, or of everything
	dword clear_size = 0;             // of the part that is not encrypted
	s_title title;                    // goes to everybody with the datagram, readable: see receive_protected_packet
	if (split)
	{
		// two bytes with the size of the secret part, then this, then the clear part
		word secret_size;
		if (size < sizeof(secret_size))
			return NET_ERROR(WSAEMSGSIZE);
		buffers_read(request->buffers, request->buffer_count, 0, (byte *)&secret_size, sizeof(secret_size));
		if ((dword)secret_size + sizeof(secret_size) > size)
			return NET_ERROR(WSAEMSGSIZE);
		start = sizeof(secret_size);
		clear_size = size - secret_size - sizeof(secret_size);
		size = secret_size;
	}
	// the type of the packet; a plain one without k_packet_plain gets only as far as this console, see send_packet
	if (address.is_made_up())
		flags |= split ? k_packet_secure_split : k_packet_secure_udp;
	else if (address.value == k_address_everybody)
	{
		if (socket->flags & k_socket_plain)
			flags |= k_packet_plain | k_packet_udp;
		else
		{
			const s_certificate *certificate = EXECUTABLE->certificate;
			title.title_id = certificate->title_id;
			title.version = certificate->version;
			flags |= k_packet_secure_split;
			clear_size = sizeof(title);
		}
	}
	else
	{
		flags |= k_packet_udp;
		if (socket->flags & k_socket_plain)
			flags |= k_packet_plain;
	}
	// Check the combined length against the limit for this destination before allocating the packet.
	if (address.is_made_up())
	{
		if (clear_size + size > k_channel_data_limit)
			return NET_ERROR(WSAEMSGSIZE);
	}
	else if (clear_size + size > k_datagram_data_limit)
		return NET_ERROR(WSAEMSGSIZE);
	if (((dword)flags & k_packet_type) >= k_packet_secure_udp)
		flags |= PACKET_SET_PORT_SIZE(port_size(socket->port, port));
	else if (split)               // to a real address nothing is protected: all of it goes as it is, with the two bytes
	{
		start = 0;
		clear_size = 0;
		size = request->size;
	}
	s_packet *packet = packet_allocate(k_udp_packet_tag, flags, size, clear_size, sizeof(s_packet), &c_stack::udp_packet_sent);
	if (packet == 0)
		return NET_ERROR(WSAENOBUFS);
	packet->data_size = request->size;
	packet->socket = socket;
	packet->references = 2;       // the list of the socket, and whoever sends it
	packet->set_ports(socket->port, port);
	// Gather the data from the caller's buffers. A broadcast can supply its own title information.
	if (size > 0)
		buffers_read(request->buffers, request->buffer_count, start, packet->payload(), size);
	if (clear_size > 0)
	{
		if (address.value == k_address_everybody)
			memcpy(packet->clear_payload(), &title, clear_size);
		else
			buffers_read(request->buffers, request->buffer_count, start + size, packet->clear_payload(), clear_size);
	}
	// Account for the packet on the socket before handing it to IP.
	s_irql irql;
	irql.raise();
	socket->sending_size += request->size;
	LINK_INSERT_LAST(&socket->sending, &packet->link);
	send_ip_packet(packet, address, k_protocol_udp, route);
	irql.lower();
	return 0;
}

// Makes room in the socket after a datagram has left the console or was dropped (s_packet::release), goes on with a request that
// waited for room, and frees the packet.
// @retail 0x3df850
void c_stack::udp_packet_sent(s_packet *packet)
{
	if (--packet->references > 0)
	{
		// the socket still has it in its list
		s_socket *socket = packet->socket;
		LINK_REMOVE(&packet->link);
		socket->sending_size -= packet->data_size;
		if (socket->sending_size < (dword)socket->send_size)
		{
			s_send_request *request = socket->send;
			if (request != 0)
			{
				long status = udp_send(socket, request, k_packet_from_heap);
				request->overlapped->bytes = request->size;
				socket_finish_request(socket, request, status);
			}
			else if (socket->flags & k_event_writable)
				KeSetEvent(&socket->event, 1, 0);
		}
	}
	packet_free(packet);
}

// Sets the address and port to which the socket sends if a request names no other, and the only ones from which it takes
// datagrams; 0 for both takes them back. Any change throws away the datagrams that were not read yet. With a new address a socket
// without a port gets one. Returns 0 or a status.
// @retail 0x3df61c
long c_stack::udp_connect(s_socket *socket, dword address, s_port port)
{
	// not one of the two without the other, no group, and of the network 127 only the one address
	if ((address != 0 || port.value != 0) && (address == 0 || port.value == 0))
		return NET_ERROR(WSAEADDRNOTAVAIL);
	if (s_ip_address(address).multicast() && address != k_address_everybody)
		return NET_ERROR(WSAEADDRNOTAVAIL);
	if ((byte)address == k_loopback_network && address != k_address_loopback)
		return NET_ERROR(WSAEADDRNOTAVAIL);
	if (address == socket->remote_address.value && port.value == socket->remote_port)
		return 0;
	if (address == k_address_everybody && !(socket->flags & k_socket_broadcast))
		return NET_ERROR(WSAEACCES);
	long status;
	s_irql irql;
	irql.raise();
	if (socket->flags & k_socket_connected)
	{
		socket->remote_address.value = 0;
		socket->remote_port = 0;
		if (socket->route != 0)
		{
			route_release(socket->route);
			socket->route = 0;
		}
		socket->clear(k_socket_connected);
	}
	socket_drop_received(socket);
	if (address != 0)
	{
		if (!(socket->flags & k_socket_bound))
		{
			long result = socket_bind(socket, 0);
			if (FAILED(result))
			{
				status = result;
				goto done;
			}
		}
		socket->remote_address.value = address;
		socket->remote_port = port.value;
		socket->set(k_socket_connected);
	}
	status = 0;
done:
	irql.lower();
	return status;
}

// Closes one or both directions of a socket for datagrams (`how`: k_socket_send_closed, k_socket_receive_closed) and ends its
// waiting requests in the directions being closed. Returns 0.
// @retail 0x3df28f
long c_stack::udp_shutdown(s_socket *socket, long how)
{
	s_irql irql;
	irql.raise();
	if (how & k_socket_receive_closed)
	{
		socket_finish_request(socket, socket->receive, NET_ERROR(WSAESHUTDOWN));
		socket_drop_received(socket);
	}
	if (how & k_socket_send_closed)
		socket_finish_request(socket, socket->send, NET_ERROR(WSAESHUTDOWN));
	socket->set(how);
	irql.lower();
	return 0;
}
