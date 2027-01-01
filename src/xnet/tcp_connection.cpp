// Streams (TCP, RFC 793): every packet that comes in, opening and closing connections, the timer. Begin with tcp_receive_packet.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// Returns the connection that a link in a list of children belongs to, or 0 at the end of the list.
__forceinline s_socket *child_or_none(LIST_ENTRY *entry, const LIST_ENTRY *list)
{
	return entry != list ? AROUND(s_socket, children, entry) : 0;
}

// Returns how many sequence numbers SYN and FIN take: one each, as if they were a byte of data.
__forceinline dword control_size(byte flags)
{
	return HAS_FLAG(flags, k_tcp_syn) + HAS_FLAG(flags, k_tcp_fin);
}

// Returns true if a packet confirms something that has been sent and was not confirmed before.
__forceinline bool confirms_news(const s_socket *socket, const s_tcp_fields *tcp)
{
	dword confirmed = _byteswap_ulong(tcp->acknowledge);
	return is_after(confirmed, socket->confirmed) && !is_after(confirmed, socket->send_next);
}

// Checks a TCP header and its checksum, and hands a good packet to tcp_receive_packet. Packets to everybody, damaged ones and
// those without an address of the sender are left out. The checksum of a packet from this console itself is not looked at.
// @retail 0x3d0f09
void c_stack::tcp_check_packet(s_packet *packet, s_ip_header *ip, s_tcp_header *tcp, dword size)
{
	dword flags = packet->flags;
	if (flags & k_packet_broadcast)
		return;
	dword destination = ip->destination.value;
	if (destination == k_address_everybody)
		return;
	if (size < sizeof(s_tcp_header))
		return;
	dword offset = tcp_header_size(&tcp->fields);
	if (offset < sizeof(s_tcp_header) || offset > size || tcp->destination.value == 0 || tcp->source.value == 0)
		return;
	if (!(flags & k_packet_loopback))
	{
		s_pseudo_header pseudo;
		pseudo.fill(ip->source.value, destination, k_protocol_tcp, _byteswap_ushort((word)size));
		if (checksum_add_3dfe90(checksum_add_3dfe90(0, &pseudo, sizeof(pseudo)), tcp, size) != k_checksum_good)
			return;
	}
	if (ip->source.value == 0)
		return;
	s_port destination_port = tcp->destination;
	s_port source = tcp->source;
	tcp_receive_packet(packet, ip, source, destination_port, &tcp->fields, (byte *)tcp + offset, size - offset);
}

// Takes a TCP packet: finds the socket and acts by its state. One without protection from outside of this console is dropped
// silently unless there is a socket for it that has allowed that (k_socket_plain). Any other packet that fits nothing is answered
// with a reset (RST), unless it is one itself. The steps: the socket; an established connection; one that begins, ends or breaks;
// the confirmation of what has come; and, at `reject`, the reset.
// @retail 0x3def9e
void c_stack::tcp_receive_packet(s_packet *packet, s_ip_header *ip, s_port source, s_port destination, s_tcp_fields *tcp, byte *data, dword size)
{
	dword options_size = tcp_header_size(tcp) - sizeof(s_tcp_header);
	s_socket *socket = socket_find(destination.value, ip->source.value, source.value, SOCK_STREAM, tcp->flags & k_tcp_syn);
	// without protection only a socket that has asked for it can talk to the outside
	if ((packet->flags & k_packet_type) < k_packet_message && !(packet->flags & k_packet_loopback) && (socket == 0 || !(socket->flags & k_socket_plain)))
		return;
	byte state;
	if (socket == 0)
		goto reject;
	state = socket->state;
	// the usual case first: a connection that is established or ending, and a packet without FIN, SYN or RST
	if (state >= k_state_established && !(tcp->flags & (k_tcp_fin | k_tcp_syn | k_tcp_rst)))
	{
		socket = tcp_receive_data(socket, tcp, data, size);
		if (socket == 0)
			return;
		if (tcp->flags & k_tcp_psh)
			socket->unconfirmed += k_confirm_now;
	}
	else
	{
		if (state == k_state_closed)
			goto reject;
		byte flags = tcp->flags;
		long confirms = flags & k_tcp_ack;
		switch ((dword)state)
		{
		default:                  // k_state_syn_received, or a standing connection that ends or breaks
		{
			// a packet that lies outside of the window only gets a confirmation, which tells the other side where we are; a reset not
			// even that
			dword sequence = _byteswap_ulong(tcp->sequence);
			dword first, end;
			if (!tcp_clip_to_window(socket, sequence, sequence + control_size(flags) + size, &first, &end))
			{
				if (!(flags & k_tcp_rst))
					socket->unconfirmed += k_confirm_now;
				break;
			}
			if (flags & k_tcp_rst)
			{
				tcp_break(socket, NET_ERROR(WSAECONNRESET));
				return;
			}
			if (flags & k_tcp_syn)    // an in-window SYN breaks the connection. A SYN clipped off the front is ignored
			{
				if (sequence != first)
					return;
				tcp_break(socket, NET_ERROR(WSAECONNRESET));
				goto reject;
			}
			if (!(flags & k_tcp_ack))
				return;
			if (socket->state == k_state_syn_received)
			{
				if (!confirms_news(socket, tcp))
					goto reject;
				tcp_connected(socket, tcp);
			}
			socket = tcp_receive_data(socket, tcp, data, size);
			if (socket == 0)
				return;
			if (tcp->flags & k_tcp_fin)
				tcp_receive_fin(socket, end - 1);
			break;
		}
		case k_state_syn_sent:    // we have asked for the connection
			if (confirms)
			{
				if (!confirms_news(socket, tcp))
					goto reject;
			}
			if (flags & k_tcp_rst)
			{
				if (confirms)
					tcp_break(socket, NET_ERROR(WSAECONNRESET));
				return;
			}
			if (!(flags & k_tcp_syn))
				return;
			if (!tcp_receive_syn(socket, tcp, data - options_size, options_size))
				goto reject;
			break;
		case k_state_listen:      // somebody asks for a connection
			if (flags & k_tcp_rst)
				return;
			if (confirms)
				goto reject;
			if (!(flags & k_tcp_syn))
				return;
			if (!tcp_accept(socket, tcp, ip->source.value, source, data - options_size, options_size))
				goto reject;
			break;
		}
	}
	// confirms at once if the bytes of two full packets have come in (or k_confirm_now is set) or the window is closed, else in the next tick
	if (socket->unconfirmed > 0)
	{
		if (socket->unconfirmed < socket->receive_segment_size * 2 && socket->receive_window != 0)
			timer_set(&socket->timer, time);
		else
			tcp_send_ack(socket);
	}
	return;
reject:             // Missing sockets and failed connection checks share the reset path.
	// a reset, but not for a reset. Its number is the one that the packet has confirmed; if there is none, it confirms the packet itself
	byte asked = tcp->flags;
	if (!(asked & k_tcp_rst))
	{
		dword sequence, confirmed;
		byte flags;
		if (asked & k_tcp_ack)
		{
			sequence = _byteswap_ulong(tcp->acknowledge);
			confirmed = 0;
			flags = 0;
		}
		else
		{
			confirmed = _byteswap_ulong(tcp->sequence) + control_size(asked) + size;
			sequence = 0;
			flags = k_tcp_ack;
		}
		tcp_send_reset(socket, ip->source, destination.value, source.value, sequence, confirmed, flags);
	}
}

// Begins a connection, or answers one that a listening socket got if `answer` is set. A socket without a port gets one. Returns 0
// if the SYN is on its way (the connection is established only later, see tcp_connected), or a status.
// @retail 0x3dec98
long c_stack::tcp_connect(s_socket *socket, dword address, s_port port, long answer)
{
	s_ip_address remote(address);
	if (port.value == 0 || address == 0 || address == k_address_everybody || remote.multicast()
		|| ((byte)address == k_loopback_network && address != k_address_loopback))
		return NET_ERROR(WSAEADDRNOTAVAIL);
	if (socket->state == k_state_listen)
		return NET_ERROR(WSAEINVAL);
	if (!(socket->flags & k_socket_bound))
	{
		long status = socket_bind(socket, 0);
		if (FAILED(status))
			return status;
	}
	long result;
	s_irql irql;
	irql.raise();
	// after a failed try the socket starts over
	if (socket->flags & k_socket_may_connect_again)
	{
		LINK_REMOVE((LIST_ENTRY *)socket);
		begin_stream(this, socket);
		socket->clear(k_events | k_socket_connect_reported | k_socket_may_connect_again | k_socket_send_closed | k_socket_receive_closed);
		socket->event.Header.SignalState = 0;
		socket->status = 0;
		LINK_INSERT_LAST(&sockets, (LIST_ENTRY *)socket);
	}
	else if (FAILED(socket->status))
	{
		result = socket->status;
		goto done;
	}
	if (socket->state > k_state_listen && !answer)
	{
		result = NET_ERROR(WSAEALREADY);
		goto done;
	}
	// an old connection between the same ports may be ending: it has to go
	{
		s_socket *other = next_socket(0);
		// Check every matching socket. A connection still in use stops the attempt immediately.
		while (other != 0)
		{
			s_socket *following = next_socket(other);
			if ((other->flags & k_socket_stream) && other->port == socket->port && other->remote_address.value == address && other->remote_port == port.value)
			{
				if (!other->is_ending)
				{
					result = NET_ERROR(WSAEADDRINUSE);
					goto done;
				}
				socket_close(other, 1);
			}
			other = following;
		}
	}
	if (!answer)
		socket->state = k_state_syn_sent;
	// the window: rounded up to whole packets of the largest size, but not above the limit of the parameters
	socket->receive_segment_size = k_channel_data_limit;
	socket->receive_size = ((dword)socket->receive_size + k_channel_data_limit - 1) / k_channel_data_limit * k_channel_data_limit;
	if ((dword)socket->receive_size > (dword)parameters.max_receive_kilobytes * 1024)
		socket->receive_size = parameters.max_receive_kilobytes * 1024;
	socket->remote_address.value = address;
	socket->remote_port = port.value;
	{
		LARGE_INTEGER counter;
		read_performance_counter(&counter);
		socket->first_sequence = counter.LowPart;
	}
	socket->receive_window = socket->receive_size;
	result = tcp_send_syn(socket, answer);
done:               // Setup errors and the result of the SYN attempt both return through this exit.
	irql.lower();
	return result;
}

// Asks for a connection with a SYN, or answers with SYN and ACK if `answer` is set. Returns 0; if there is no memory for the
// packet, the connection is broken and the status comes back.
// @retail 0x3de265
long c_stack::tcp_send_syn(s_socket *socket, long answer)
{
	// a SYN that was sent before goes: this one takes its place
	if (socket->sending.Flink != &socket->sending)
	{
		LIST_ENTRY *entry = socket->sending.Flink;
		LINK_REMOVE(entry);
		packet_drop(PACKET_OF_LINK(entry));
	}
	socket->confirmed = socket->send_next = socket->send_end = socket->first_sequence;
	s_packet *packet = tcp_allocate_packet(socket, socket->remote_address.value, socket->port, socket->remote_port, answer ? k_packet_from_heap : 0,
		k_segment_size_option_size, sizeof(s_stream_packet), &c_stack::tcp_packet_sent);
	if (packet == 0)
	{
		long status = NET_ERROR(WSAENOBUFS);
		tcp_break(socket, status);
		return status;
	}
	byte *option = packet->payload();
	*option++ = k_tcp_option_segment_size;
	*option++ = k_segment_size_option_size;
	*option++ = (byte)(socket->receive_segment_size >> 8);
	*option = (byte)socket->receive_segment_size;
	socket->connect_time = timer_set_before(&socket->timer, SECONDS(parameters.start_seconds));
	tcp_queue_packet(socket, packet, answer ? k_tcp_syn | k_tcp_ack : k_tcp_syn, 0);
	return 0;
}

// Takes the answer to our SYN, which establishes the connection, or a SYN that crossed ours, which is answered. False if the
// options are damaged or there is no memory for the answer.
// @retail 0x3de391
long c_stack::tcp_receive_syn(s_socket *socket, const s_tcp_fields *tcp, const byte *options, dword options_size)
{
	dword segment_size;
	if (!tcp_read_options(options, options_size, &segment_size))
		return 0;
	socket->remote_sequence = _byteswap_ulong(tcp->sequence);
	socket->receive_next = socket->remote_sequence + 1;
	socket->send_segment_size = segment_size;
	long result;
	if (tcp->flags & k_tcp_ack)
	{
		tcp_connected(socket, tcp);
		socket->unconfirmed += k_confirm_now;
		result = 0;
	}
	else
	{
		socket->state = k_state_syn_received;
		result = tcp_send_syn(socket, 1);
	}
	return SUCCEEDED(result);
}

// Works out the mean round trip and its variation once the measured packet is confirmed, and from both the time after which a
// packet is repeated (RFC 2988). All are in ticks, but the mean is kept times 8 and the variation times 4.
// @retail 0x3dd35d
void c_stack::tcp_measure_round_trip(s_socket *socket)
{
	long passed = time - socket->measured_time;
	socket->measured_time = 0;
	if (socket->round_trip != 0)
	{
		long difference = passed - ((long)socket->round_trip >> 3);
		socket->round_trip += difference;
		if ((long)socket->round_trip <= 0)
			socket->round_trip = 1;
		if (difference < 0)
			difference = -difference;
		difference += socket->round_trip_variation - ((long)socket->round_trip_variation >> 2);
		socket->round_trip_variation = difference;
		if (difference <= 0)
			socket->round_trip_variation = 1;
	}
	else if (passed == 0)
	{
		socket->round_trip_variation = 1;
		socket->round_trip = 1;
	}
	else
	{
		socket->round_trip = passed << 3;
		socket->round_trip_variation = passed << 1;
	}
	socket->repeat_delay = ((long)socket->round_trip >> 3) + socket->round_trip_variation;
	if (socket->repeat_delay < (dword)SECONDS(parameters.min_repeat_seconds))
		socket->repeat_delay = SECONDS(parameters.min_repeat_seconds);
}

// Establishes a connection once our SYN is confirmed: sets the first values of the windows and wakes whoever waits for it.
// @retail 0x3ddd6b
void c_stack::tcp_connected(s_socket *socket, const s_tcp_fields *tcp)
{
	s_stream_packet *packet = first_packet(socket);
	dword confirmed = _byteswap_ulong(tcp->acknowledge);
	socket->confirmed = confirmed;
	socket->send_window = _byteswap_ushort(tcp->window);
	socket->window_sequence = _byteswap_ulong(tcp->sequence);
	socket->window_start = confirmed;
	if (socket->measured_time != 0)
		tcp_measure_round_trip(socket);
	LINK_REMOVE(&packet->link);
	packet_drop(packet);
	socket->connect_time = 0;
	socket->repeat_time = 0;
	if (socket->send_segment_size > socket->receive_segment_size)
		socket->send_segment_size = socket->receive_segment_size;
	socket->congestion_window = socket->send_segment_size * 2;
	socket->slow_start_limit = MAX(socket->send_window, socket->congestion_window);
	socket->window_step = MIN((dword)socket->send_size / 2, socket->send_segment_size);
	if (socket->window_step < 1)
		socket->window_step = 1;
	socket->state = k_state_established;
	socket->set(k_socket_connected);
	if (socket->flags & k_event_connected)
		KeSetEvent(&socket->event, 1, 0);
	s_socket *parent = socket->parent;
	if (parent != 0 && (parent->flags & k_event_child))
		KeSetEvent(&parent->event, 1, 0);
}

// Takes a SYN for a listening socket: makes a socket for the connection and answers. False only if the options are damaged: then
// the caller sends a reset. If there is no room for one more connection or no memory, the result is true, too, but the SYN is
// left without an answer. The other side may try again.
// @retail 0x3deee1
long c_stack::tcp_accept(s_socket *socket, const s_tcp_fields *tcp, dword address, s_port port, const byte *options, dword options_size)
{
	dword segment_size;
	if (!tcp_read_options(options, options_size, &segment_size))
		return 0;
	s_socket *child = tcp_make_child(socket);
	if (child != 0)
	{
		child->state = k_state_syn_received;
		child->remote_sequence = _byteswap_ulong(tcp->sequence);
		child->receive_next = child->remote_sequence + 1;
		child->send_segment_size = segment_size;
		child->set(k_socket_held);
		long result = tcp_connect(child, address, port, 1);
		child->clear(k_socket_held);
		if (FAILED(result))
		{
			if (child->flags & k_socket_gone)
				socket_free(child);
			else
				socket_close(child, 1);
		}
		else
			LINK_INSERT_LAST(&sockets, (LIST_ENTRY *)child);
	}
	return 1;
}

// Makes the socket for a new connection of a listening one. Returns 0 if too many are waiting or there is no memory.
// @retail 0x3dda6e
s_socket *c_stack::tcp_make_child(s_socket *socket)
{
	if (socket->child_count >= socket->child_limit)
		return 0;
	s_socket *child = socket_allocate(1, 1);
	if (child == 0)
		return 0;
	socket->add_child(child);
	if (socket->flags & k_socket_plain)
		child->set(k_socket_plain);
	return child;
}

// Notes a new connection of a listening socket; it copies the settings.
// @retail 0x3dd87b
void s_socket::add_child(s_socket *child)
{
	child_count++;
	child->parent = this;
	LINK_INSERT_LAST(&children, &child->children);
	child->change(k_socket_options | k_socket_bound, (flags & k_socket_options) | k_socket_bound);
	child->port = port;
	child->send_timeout = send_timeout;
	child->receive_timeout = receive_timeout;
	child->send_size = send_size;
	child->receive_size = receive_size;
	child->linger = linger;
}

// Takes a connection out of the list of its listening socket.
// @retail 0x3dd29e
void s_socket::remove_child(s_socket *child)
{
	LINK_REMOVE(&child->children);
	child->parent = 0;
	LINK_INITIALIZE(&child->children);
	child_count--;
}

// Returns the first connection that `accept` could give to the program, or 0.
// @retail 0x3dd8e5
s_socket *s_socket::first_connected_child()
{
	s_socket *child = child_or_none(children.Flink, &children);
	while (child != 0 && !(child->flags & k_socket_connected))
		child = child_or_none(child->children.Flink, &children);
	return child;
}

// Closes the newest connections that the program has not accepted, until `count` are left.
// @retail 0x3dd5d4
void c_stack::tcp_close_children(s_socket *socket, dword count)
{
	while (socket->child_count > count)
	{
		s_socket *child = child_or_none(socket->children.Blink, &socket->children);
		socket->remove_child(child);
		socket_close(child, 1);
	}
}

// Sends our FIN and goes to the state that follows; nothing changes if there is no memory. Returns 0 or a status.
__forceinline long send_last(c_stack *stack, s_socket *socket, byte next_state)
{
	long result = stack->tcp_send_fin(socket);
	if (SUCCEEDED(result))
	{
		socket->state = next_state;
		socket->set(k_socket_send_closed);
	}
	return result;
}

// Closes one or both directions of a connection (`how`: k_socket_send_closed, k_socket_receive_closed). If the direction to
// receive is closed with unread bytes before the first gap, the whole connection is broken, and unless `quiet` is set that is
// an error. Returns 0 or a status; without memory for the FIN the direction to send stays open.
// @retail 0x3de405
long c_stack::tcp_shutdown(s_socket *socket, long how, long quiet)
{
	long result = 0;
	s_irql irql;
	irql.raise();
	if ((how & k_socket_receive_closed) && !(socket->flags & k_socket_receive_closed))
	{
		socket->set(k_socket_receive_closed);
		if (socket->received_size != 0)
		{
			// data that will not be read is lost: the other side has to know
			tcp_send_socket_reset(socket);
			result = quiet ? 0 : NET_ERROR(WSAECONNRESET);
			socket = tcp_break(socket, NET_ERROR(WSAECONNRESET));
		}
		else if (socket->receive != 0)
			socket_finish_request(socket, socket->receive, NET_ERROR(WSAESHUTDOWN));
	}
	if ((how & k_socket_send_closed) && !(socket->flags & k_socket_send_closed))
	{
		if (socket->send != 0)
			socket_finish_request(socket, socket->send, NET_ERROR(WSAESHUTDOWN));
		dword state = socket->state;
		switch (state)
		{
		case k_state_syn_received:
		case k_state_established:
			result = send_last(this, socket, k_state_fin_wait_1);
			break;
		case k_state_close_wait:
			result = send_last(this, socket, k_state_last_ack);
			break;
		default:
			result = NET_ERROR(WSAENOTCONN);
			break;
		}
	}
	socket->clear(k_socket_may_connect_again);
	irql.lower();
	return result;
}

// Sends a FIN after all data. Returns 0, or a status if there is no memory.
// @retail 0x3de348
long c_stack::tcp_send_fin(s_socket *socket)
{
	s_packet *packet = tcp_allocate_packet(socket, socket->remote_address.value, socket->port, socket->remote_port, 0, 0, sizeof(s_stream_packet),
		&c_stack::tcp_packet_sent);
	if (packet == 0)
		return NET_ERROR(WSAENOBUFS);
	tcp_queue_packet(socket, packet, k_tcp_ack | k_tcp_fin, 0);
	return 0;
}

// Takes a FIN: the other side has nothing more to send. Ends a waiting receive request and goes to the next state. If data in
// front of the FIN is still missing, the FIN is ignored until the other side sends it again.
// @retail 0x3ddca2
void c_stack::tcp_receive_fin(s_socket *socket, dword sequence)
{
	if (sequence != socket->receive_next)
		return;
	socket->unconfirmed += k_confirm_now;
	socket->receive_next = sequence + 1;
	if (socket->flags & k_event_finished)
		KeSetEvent(&socket->event, 1, 0);
	socket_finish_request(socket, socket->receive, 0);
	dword state = socket->state;
	switch (state)
	{
	case k_state_syn_received:
	case k_state_established:
		if (socket->flags & k_event_readable)
			KeSetEvent(&socket->event, 1, 0);
		socket->state = k_state_close_wait;
		break;
	case k_state_fin_wait_1:
		// RFC 793 has it the other way round: CLOSING as long as our own FIN is not confirmed
		if (socket->sending.Flink == &socket->sending)
		{
			socket->state = k_state_closing;
			break;
		}
		// falls through to the next case
	case k_state_fin_wait_2:
		socket->state = k_state_time_wait;
		// and here, too
	case k_state_time_wait:
		start_waiting(this, socket);
		break;
	}
}

// Begins to close a connection. False if the data that waits may still be sent for some time (`linger_time`, or that of the
// parameters), until close_time. True if the socket can go at once: `now` is set, there is no connection, the program wants no
// such time, or tcp_shutdown has failed.
// @retail 0x3dec03
long c_stack::tcp_close(s_socket *socket, long now)
{
	if (!now && socket->state >= k_state_syn_received && (socket->linger_on == 0 || socket->linger_time > 0)
		&& SUCCEEDED(tcp_shutdown(socket, k_socket_send_closed | k_socket_receive_closed, 0)))
	{
		socket->close_time = timer_set_before(&socket->timer, SECONDS(socket->linger_on != 0 ? socket->linger_time : parameters.linger_seconds));
		return 0;
	}
	if (socket->parent != 0)
		socket->parent->remove_child(socket);
	else
		tcp_close_children(socket, 0);
	timer_set(&socket->timer, k_never);
	return 1;
}

// Gives up a connection that is lost: resets the socket, keeps the error in it, and returns it. Returns 0 if the socket is gone,
// because the program does not have it or has closed it.
// @retail 0x3dd914
s_socket *c_stack::tcp_break(s_socket *socket, dword status)
{
	if (socket->parent == 0 && !socket->is_ending)
	{
		LINK_REMOVE((LIST_ENTRY *)socket);
		LINK_INSERT_LAST(&closing_sockets, (LIST_ENTRY *)socket);
		if (status == NET_ERROR(WSAECONNRESET) && socket->state < k_state_established)
			status += WSAECONNREFUSED - WSAECONNRESET;    // refused, not reset
		socket->status = status;
		// a connect that failed may be tried again
		long again = socket->state < k_state_established && !(socket->flags & (k_socket_send_closed | k_socket_receive_closed));
		socket->set(k_socket_send_closed | k_socket_receive_closed);
		socket->state = k_state_closed;
		memset(&socket->unconfirmed, 0, (byte *)(socket + 1) - (byte *)&socket->unconfirmed);    // from this field to the end
		timer_set(&socket->timer, k_never);
		begin_stream(this, socket);
		socket->clear(k_socket_window_closed | k_socket_recovering);
		socket->same_confirmations = 0;
		if (socket->flags & k_events)
			KeSetEvent(&socket->event, 1, 0);
		socket_drop_all(socket);
		if (again)
			socket->set(k_socket_may_connect_again);
		return socket;
	}
	socket_close(socket, 1);
	return 0;
}

// Sends a RST packet to an address; `socket` may be 0. `flags`: k_tcp_ack if `confirmed` counts. Without memory nothing is sent.
// @retail 0x3ddab2
void c_stack::tcp_send_reset(s_socket *socket, s_ip_address address, word port, word remote_port, dword sequence, dword confirmed, byte flags)
{
	s_packet *packet = tcp_allocate_packet(socket, address.value, port, remote_port, k_packet_from_heap, 0, 0, 0);
	if (packet != 0)
	{
		s_tcp_fields *tcp = (s_tcp_fields *)packet->tcp_fields();
		tcp->sequence = _byteswap_ulong(sequence);
		tcp->acknowledge = _byteswap_ulong(confirmed);
		tcp->flags = flags | k_tcp_rst;
		tcp->offset = TCP_OFFSET(sizeof(s_tcp_header));
		tcp->window = 0;
		send_ip_packet(packet, address, k_protocol_tcp, 0);
	}
}

// Tells the other side with a RST packet that the connection is broken.
// @retail 0x3ddb17
void c_stack::tcp_send_socket_reset(s_socket *socket)
{
	tcp_send_reset(socket, socket->remote_address, socket->port, socket->remote_port, tcp_next_sequence(socket), socket->receive_next, k_tcp_ack);
}

// Does what is due for a socket and sets its timer again. One timer serves for all: delayed confirmations, the end of the time
// for connecting, repeating, and the end of the time for closing.
// @retail 0x3de188
void c_stack::tcp_timer_due(s_timer *timer)
{
	s_socket *socket = AROUND(s_socket, timer, timer);
	dword now = time;
	if (socket->unconfirmed != 0)
		tcp_send_ack(socket);
	if (socket->connect_time != 0 && now >= socket->connect_time)
	{
		socket->connect_time = 0;
		if (tcp_break(socket, NET_ERROR(WSAETIMEDOUT)) == 0)
			return;
	}
	if (socket->repeat_time != 0 && now >= socket->repeat_time)
	{
		socket->repeat_time = 0;
		if (tcp_repeat(socket) == 0)
			return;
	}
	if (socket->close_time != 0 && now >= socket->close_time)
	{
		socket->close_time = 0;
		socket_close(socket, 1);
		return;
	}
	dword next = socket->unconfirmed != 0 ? now : k_never;
	if (socket->connect_time > 0 && socket->connect_time < next)
		next = socket->connect_time;
	if (socket->repeat_time > 0 && socket->repeat_time < next)
		next = socket->repeat_time;
	if (socket->close_time > 0 && socket->close_time < next)
		next = socket->close_time;
	timer_set(&socket->timer, next);
}
