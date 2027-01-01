// Streams (TCP): the data. First sending and what the other side has confirmed, then receiving. The requests of the program come
// to tcp_send and tcp_receive, the packets of the other side to tcp_receive_data. Begin with these three.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// Returns the data that a link in the list of a socket belongs to, or 0 at the end of the list.
__forceinline s_segment *segment_or_none(LIST_ENTRY *entry, const LIST_ENTRY *list)
{
	return entry != list ? (s_segment *)entry : 0;
}

// Returns the data in front of this one; for 0 the last one of the list.
__forceinline s_segment *previous_segment(s_socket *socket, s_segment *segment)
{
	return segment_or_none(segment == 0 ? socket->received.Blink : segment->link.Blink, &socket->received);
}

// Returns the data after this one; for 0 the first one of the list.
__forceinline s_segment *next_segment(s_socket *socket, s_segment *segment)
{
	if (segment == 0)
		return segment_or_none(socket->received.Flink, &socket->received);
	return segment_or_none(segment->link.Flink, &socket->received);
}

// Returns the sequence number of the first byte of the data.
__forceinline dword first_sequence(const s_segment *segment)
{
	return segment->end_sequence - segment->size;
}

// Returns how many bytes may be sent now: up to the end of the other side's window or of the congestion window, whichever comes
// first.
__forceinline long room_of(const s_socket *socket)
{
	dword end = socket->send_window + socket->window_start;
	dword limit = socket->congestion_window + socket->confirmed;
	return (is_after(end, limit) ? limit : end) - socket->send_next;
}

// Returns true if a packet fits into the windows; one without data always does.
__forceinline bool may_send(s_socket *socket, const s_stream_packet *packet)
{
	return packet->data_size == 0 || (long)packet->data_size <= room_of(socket);
}

// Notes that `packet`, the first one that waits to be sent, is under way.
__forceinline void step_after(s_socket *socket, const s_stream_packet *packet)
{
	socket->send_next = packet->end_sequence;
	socket->unsent = packet_or_none(packet->link.Flink, &socket->sending);
}

// Cuts bytes off the end of received data.
__forceinline void cut_end(s_segment *segment, dword size)
{
	segment->size -= size;
	segment->end_sequence -= size;
}

// Returns true if received data ends behind the start of the data after it; `overlap` gets the bytes from that start to its end,
// which can be more than either has.
__forceinline bool overlaps(const s_segment *segment, const s_segment *next, dword &overlap)
{
	if (!is_after(segment->end_sequence, first_sequence(next)))
		return false;
	overlap = segment->end_sequence - first_sequence(next);
	return true;
}

// Lowers the limits after a loss: half of what is under way is the limit for the quick growth of the congestion window, but at
// least two packets.
__forceinline void lower_slow_start_limit(s_socket *socket)
{
	socket->slow_start_limit = (socket->send_next - socket->confirmed) / 2;
	if (socket->slow_start_limit < socket->send_segment_size * 2)
		socket->slow_start_limit = socket->send_segment_size * 2;
}

// Lets more data be under way without a confirmation, up to the largest window.
__forceinline void grow_congestion_window(s_socket *socket, dword more)
{
	socket->congestion_window += more;
	if (socket->congestion_window > k_tcp_max_window)
		socket->congestion_window = k_tcp_max_window;
}

// Cuts data into packets and queues them; `flags` are more flags for the packets. If there is not enough room for all, only one
// packet is made. Returns 0, and `request->size` tells how much was taken. Returns a status if nothing was taken for lack of
// memory or the connection is broken; in the second case `request->size` also counts what was not queued anymore.
// @retail 0x3de502
long c_stack::tcp_send(s_socket *socket, s_send_request *request, long flags)
{
	// how much now: all, or one packet
	long status = 0;
	s_buffer *buffer = request->buffers;
	dword left = request->size;
	dword most = socket->send_segment_size;
	dword room = MAX(socket->send_size - socket->sending_size, most);
	if (left > room)
		request->size = left = most;
	byte *data = buffer->data;
	dword data_left = buffer->size;
	while (left > 0)
	{
		dword size = MIN(most, left);
		s_packet *packet = tcp_allocate_packet(socket, socket->remote_address.value, socket->port, socket->remote_port, flags, size,
			sizeof(s_stream_packet), &c_stack::tcp_packet_sent);
		if (packet == 0)
		{
			request->size -= left;
			if (request->size == 0)
				status = NET_ERROR(WSAENOBUFS);
			break;
		}
		// the data of a packet may come from several buffers of the request
		left -= size;
		byte *to = packet->payload();
		if (size <= data_left)
		{
			memcpy(to, data, size);
			data += size;
			data_left -= size;
		}
		else
		{
			dword rest = size;
			while (rest != 0)
			{
				while (data_left == 0)
				{
					buffer++;
					data = buffer->data;
					data_left = buffer->size;
				}
				dword part = MIN(rest, data_left);
				memcpy(to, data, part);
				to += part;
				data += part;
				data_left -= part;
				rest -= part;
			}
		}
		// into the queue, if the connection is not broken; the last packet asks the other side to hand the data on at once
		s_irql irql;
		irql.raise();
		status = socket->status;
		if (FAILED(status))
		{
			packet_free(packet);
			irql.lower();
			break;
		}
		tcp_queue_packet(socket, packet, left == 0 ? k_tcp_ack | k_tcp_psh : k_tcp_ack, size);
		irql.lower();
	}
	socket->set(k_socket_connect_reported);
	return status;
}

// Makes a packet for a stream, a protected one if the other side has a made-up address. `socket` may be 0. Returns 0 if there is
// no memory.
// @retail 0x3dd6d3
s_packet *c_stack::tcp_allocate_packet(s_socket *socket, dword address, word port, word remote_port, dword flags, dword size, dword header,
	packet_callback release)
{
	if (s_ip_address(address).is_made_up())
		flags |= PACKET_SET_PORT_SIZE(port_size(port, remote_port)) | k_packet_secure_tcp;
	else
	{
		flags |= k_packet_tcp;
		if (socket != 0 && (socket->flags & k_socket_plain))
			flags |= k_packet_plain;
	}
	s_packet *packet = packet_allocate(k_tcp_packet_tag, flags, size, 0, header, release);
	if (packet != 0)
		packet->set_ports(port, remote_port);
	return packet;
}

// Numbers a packet and puts it after the others that wait to be sent or confirmed. If no other one waits to be sent, it goes out
// at once, as far as the windows allow that.
// @retail 0x3de0f0
void c_stack::tcp_queue_packet(s_socket *socket, s_packet *packet_, byte flags, dword size)
{
	s_stream_packet *packet = (s_stream_packet *)packet_;
	packet->socket = socket;
	packet->data_size = 0;
	packet->references = 1;
	packet->tries = 0;
	packet->stream_flags = flags;
	packet->header_size = (flags & k_tcp_syn) ? sizeof(s_tcp_header) + k_segment_size_option_size : sizeof(s_tcp_header);
	packet->sequence = socket->send_end;
	if (flags & (k_tcp_syn | k_tcp_fin))
		packet->end_sequence = packet->sequence + 1;
	else
	{
		packet->data_size = size;
		packet->end_sequence = packet->sequence + size;
	}
	socket->send_end = packet->end_sequence;
	socket->sending_size += packet->data_size;
	LINK_INSERT_LAST(&socket->sending, &packet->link);
	if (socket->unsent == 0)
	{
		socket->unsent = packet;
		tcp_send_next(socket);
	}
}

// Sends the next packet if the windows allow it. True means that the packet behind it is the next one now, even if tcp_send_packet
// could not send this one: it is repeated then. False if it has to wait; if then nothing is on its way that could be confirmed, the
// timer is set to ask again.
// @retail 0x3ddf2a
long c_stack::tcp_send_next(s_socket *socket)
{
	s_stream_packet *packet = socket->unsent;
	if (may_send(socket, packet))
	{
		socket->clear(k_socket_window_closed);
		if (socket->measured_time == 0)
		{
			socket->measured_time = time;
			socket->measured_sequence = packet->sequence;
		}
		packet->send_time = time;
		tcp_send_packet(socket, packet, packet->tries != 0);
		step_after(socket, packet);
		return 1;
	}
	if (socket->send_next == socket->confirmed)
	{
		socket->set(k_socket_window_closed);
		socket->repeat_time = timer_set_before(&socket->timer, MAX(socket->repeat_delay, (dword)SECONDS(parameters.min_wait_seconds)));
	}
	return 0;
}

// Returns the sequence number for a packet without data: that of the next byte. Once the connection is established, it is at most
// the end of the other side's window.
// @retail 0x3dd2ef
dword c_stack::tcp_next_sequence(s_socket *socket)
{
	dword end = socket->send_window + socket->window_start;
	return socket->state >= k_state_established && is_after(socket->send_next, end) ? end : socket->send_next;
}

// Fills in the TCP header and sends a packet of the queue; `again`: it has been sent before. If the last try has not left the
// console yet, or its encryption cannot be undone, nothing is sent, but the try counts. For the first packet of the queue the
// time is set after which it is repeated.
// @retail 0x3dd756
void c_stack::tcp_send_packet(s_socket *socket, s_stream_packet *packet, long again)
{
	// 2 or more: the last try has not left the console yet
	if (packet->references <= 1)
	{
		socket->unconfirmed = 0;
		// a protected packet is encrypted in place when it is sent: for the next try that has to be undone
		if (!again || (packet->flags & k_packet_type) < k_packet_message || packet_unprotect(packet, socket->remote_address.value))
		{
			s_tcp_fields *tcp = (s_tcp_fields *)packet->tcp_fields();
			tcp->offset = TCP_OFFSET((dword)packet->header_size + 3);
			packet->set_ports(socket->port, socket->remote_port);
			tcp->sequence = _byteswap_ulong(packet->sequence);
			tcp->acknowledge = _byteswap_ulong(socket->receive_next);
			tcp->flags = packet->stream_flags;
			tcp->window = _byteswap_ushort((word)socket->receive_window);
			packet->references++;
			send_ip_packet(packet, socket->remote_address, k_protocol_tcp, &socket->route);
		}
	}
	// for the first packet, double the base delay for each retry before applying the lower and upper limits
	if (packet == first_packet(socket))
	{
		dword least = SECONDS((socket->flags & k_socket_window_closed) ? parameters.min_wait_seconds : parameters.min_repeat_seconds);
		socket->repeat_time = socket->repeat_delay << (byte)packet->tries;
		if (socket->repeat_time < least)
			socket->repeat_time = least;
		dword most = SECONDS(parameters.max_repeat_seconds);
		if (socket->repeat_time > most)
			socket->repeat_time = most;
		socket->repeat_time = timer_set_before(&socket->timer, socket->repeat_time);
	}
	packet->tries++;
}

// Drops the sender's reference to a packet that has left the console or was dropped (s_packet::release), and frees the packet if
// it is confirmed already.
// @retail 0x3dd744
void c_stack::tcp_packet_sent(s_packet *packet)
{
	if (--packet->references == 0)
		packet_free(packet);
}

// Sends the first packet of the queue again when no confirmation came in time, and starts slowly. If the window of the other side
// is closed, this only finds out whether it has room now, and may be the first try for this packet. After the last try the
// connection is broken. Returns 0 if the socket is gone then.
// @retail 0x3de021
s_socket *c_stack::tcp_repeat(s_socket *socket)
{
	LIST_ENTRY *entry = socket->sending.Flink;
	if (entry == &socket->sending)
		return socket;
	s_stream_packet *packet = (s_stream_packet *)PACKET_OF_LINK(entry);
	if (packet->tries >= parameters.repeat_tries)
		return tcp_break(socket, NET_ERROR(WSAETIMEDOUT));
	socket->measured_time = 0;
	if (socket->flags & k_socket_window_closed)
	{
		if (packet->tries == 0)   // it is sent although there is no room for it
		{
			tcp_send_packet(socket, packet, 0);
			step_after(socket, packet);
			return socket;
		}
	}
	else
	{
		lower_slow_start_limit(socket);
		socket->congestion_window = socket->send_segment_size;
		socket->clear(k_socket_recovering);
		socket->same_confirmations = 0;
	}
	tcp_send_packet(socket, packet, packet->tries != 0);
	return socket;
}

// A confirmation that frees no packet mostly shows that a later packet has arrived behind a lost one. After k_same_confirmations_limit of them
// in a row the lost one is repeated; this many of the later ones count as arrived then, and the window grows by them (RFC 2581).
enum { k_segments_arrived = 3 };

// Repeats the first packet of the queue at once and slows down, because several confirmations in a row have freed no packet: then
// it counts as lost (RFC 2581, fast retransmit).
// @retail 0x3ddc34
void c_stack::tcp_repeat_early(s_socket *socket)
{
	lower_slow_start_limit(socket);
	socket->congestion_window = socket->send_segment_size * k_segments_arrived + socket->slow_start_limit;
	socket->set(k_socket_recovering);
	socket->same_confirmations = 0;
	tcp_send_packet(socket, first_packet(socket), 1);
}

// Finds out if the window of the other side is still closed. True if the first packet of the queue does not fit into it. If it
// fits now and was sent before, it is sent again; one that was never sent is left to the caller.
// @retail 0x3ddbd3
long c_stack::tcp_window_is_closed(s_socket *socket)
{
	s_stream_packet *packet = first_packet(socket);
	if (packet->data_size <= socket->send_window)
	{
		socket->clear(k_socket_window_closed);
		if (packet->tries != 0)
		{
			packet->tries = 0;
			tcp_send_packet(socket, packet, 1);
		}
		else
			socket->repeat_time = 0;
		return 0;
	}
	return 1;
}

// Takes a confirmation of the other side: frees the packets that have arrived whole, adapts how much may be under way, and sends the
// next ones. `confirmed` is the number of the next byte that the other side expects. An acknowledgment inside a packet can
// advance that number and finish a round trip measurement. The packet stays until its last byte is acknowledged.
// @retail 0x3de6a1
void c_stack::tcp_receive_ack(s_socket *socket, dword confirmed)
{
	// frees what is confirmed
	long count = 0;
	if (is_after(confirmed, socket->confirmed))
	{
		socket->confirmed = confirmed;
		if (socket->measured_time != 0 && is_after(confirmed, socket->measured_sequence))
			tcp_measure_round_trip(socket);
		s_stream_packet *packet = first_packet(socket);
		// Stop at the first unsent packet or one whose last byte is still unconfirmed.
		while (packet != 0)
		{
			if (packet->tries == 0 || is_before(confirmed, packet->end_sequence))
				break;
			LIST_ENTRY *next = packet->link.Flink;
			LINK_REMOVE(socket->sending.Flink);
			socket->sending_size -= packet->data_size;
			packet_drop(packet);
			count++;
			packet = packet_or_none(next, &socket->sending);
		}
	}
	// the window grows quickly at first, then slowly. In recovery, freeing a packet brings it back to the slow start limit.
	long recovering = HAS_FLAG(socket->flags, k_socket_recovering);
	if (recovering)
	{
		if (count != 0)
			socket->congestion_window = socket->slow_start_limit;
		else
			grow_congestion_window(socket, socket->send_segment_size);
	}
	else if (socket->congestion_window < socket->slow_start_limit)
		grow_congestion_window(socket, socket->send_segment_size);
	else
	{
		dword more = socket->send_segment_size * socket->send_segment_size / socket->congestion_window;
		if (more < 1)
			more = 1;
		grow_congestion_window(socket, more);
	}
	if (count != 0)
	{
		// there is progress: the timer starts over, and a sender that waits for room can go on
		socket->clear(k_socket_window_closed);
		socket->clear(k_socket_recovering);
		socket->repeat_time = 0;
		socket->same_confirmations = 0;
		if (socket->confirmed != socket->send_next)
		{
			s_stream_packet *packet = first_packet(socket);
			if (packet->send_time + socket->repeat_delay <= time)
				tcp_repeat(socket);
			else
			{
				dword due = packet->send_time + socket->repeat_delay;
				socket->repeat_time = timer_set_before(&socket->timer, due - time);
			}
		}
		if (socket->sending_size < (dword)socket->send_size)
		{
			s_send_request *request = socket->send;
			if (request != 0)
			{
				long status = tcp_send(socket, request, k_packet_from_heap);
				request->overlapped->bytes = request->size;
				socket_finish_request(socket, request, status);
			}
			else if (socket->flags & k_event_writable)
				KeSetEvent(&socket->event, 1, 0);
		}
	}
	else if (socket->flags & k_socket_window_closed)
	{
		// for a closed window, take one try off near the limit if the acknowledgment reaches the packet's start
		s_stream_packet *packet = first_packet(socket);
		if (!is_before(confirmed, packet->sequence) && packet->tries >= parameters.repeat_tries - 1)
			packet->tries--;
	}
	else if (socket->confirmed != socket->send_next && !recovering)
	{
		// data is under way, but the confirmation frees no packet: perhaps a later packet has come before an earlier one. If this happens
		// several times in a row, the earlier one counts as lost. As in the original a packet with data counts here, too, which only repeats the last
		// confirmation: so in a stream with data both ways packets go out twice that were not lost
		if (++socket->same_confirmations >= k_same_confirmations_limit)
			tcp_repeat_early(socket);
	}
	if ((socket->flags & k_socket_window_closed) && tcp_window_is_closed(socket))
		return;
	while (socket->unsent != 0 && tcp_send_next(socket))
		;
}

// Takes a packet for a connection that is established or ending. The steps: what it confirms, with the window of the other
// side; the next state if that was our FIN; then its data, cut to our window, straight to a waiting request as far as that goes,
// and the rest into the list of received data. Returns the socket, or 0 if there is nothing more to do with the packet: the
// connection is broken, the socket is gone, or with this packet it begins to wait for late ones only (k_state_time_wait).
// @retail 0x3de91e
s_socket *c_stack::tcp_receive_data(s_socket *socket, const s_tcp_fields *tcp, byte *data, dword size)
{
	dword sequence = _byteswap_ulong(tcp->sequence);
	if (tcp->flags & k_tcp_ack)
	{
		dword confirmed = _byteswap_ulong(tcp->acknowledge);
		if (!is_before(confirmed, socket->confirmed))
		{
			// something is confirmed that was never sent: tells the other side where we are
			if (is_after(confirmed, socket->send_next))
			{
				socket->unconfirmed += k_confirm_now;
				return socket;
			}
			// the window; an older packet must not set it back
			if (is_before(socket->window_sequence, sequence) || (socket->window_sequence == sequence && !is_after(socket->window_start, confirmed)))
			{
				socket->send_window = _byteswap_ushort(tcp->window);
				socket->window_sequence = sequence;
				socket->window_start = confirmed;
			}
			tcp_receive_ack(socket, confirmed);
			// if we have closed and now everything is confirmed, our FIN too: goes to the next state
			if (socket->state >= k_state_fin_wait_1 && socket->state != k_state_close_wait && socket->sending.Flink == &socket->sending)
			{
				switch (socket->state)
				{
				case k_state_fin_wait_1:
					socket->state = k_state_fin_wait_2;
					break;
				case k_state_closing:
					socket->state = k_state_time_wait;
					start_waiting(this, socket);
					return 0;
				case k_state_last_ack:
					socket_close(socket, 1);
					return 0;
				}
			}
		}
	}
	if (socket->state < k_state_closing && size != 0)
	{
		// cuts off what we have already, and what lies after the window
		socket->unconfirmed += size;
		if (sequence != socket->receive_next || size > socket->receive_window)
		{
			dword first, end;
			if (!tcp_clip_to_window(socket, sequence, sequence + size, &first, &end))
			{
				socket->unconfirmed += k_confirm_now;
				return socket;
			}
			data += first - sequence;
			sequence = first;
			size = end - sequence;
		}
		if (socket->flags & k_socket_receive_closed)    // it will not be read
		{
			tcp_send_socket_reset(socket);
			tcp_break(socket, NET_ERROR(WSAECONNRESET));
			return 0;
		}
		// straight to a caller who waits, if nothing is missing in front; the rest is kept
		if (socket->receive != 0 && sequence == socket->receive_next && socket->received.Flink == &socket->received)
		{
			dword part = tcp_give_data(socket, tcp->flags, data, size);
			if (part == size)
				return socket;
			data += part;
			size -= part;
			sequence += part;
		}
		// the rest goes into the list. Without memory it is lost and has to be sent again.
		s_segment *segment = (s_segment *)heap_allocate(size + k_received_header_size, k_received_segment_tag);
		if (segment == 0)
			return socket;
		segment->end_sequence = sequence + size;
		segment->start = k_received_header_size;
		segment->flags = tcp->flags;
		segment->size = size;
		memcpy(segment->data, data, size);
		if (sequence == socket->receive_next)
		{
			// the next bytes: they can be read, and with them those after a gap that they close
			dword total;
			s_segment *last = previous_segment(socket, 0);
			if (last != 0 && last->end_sequence != sequence)
				total = tcp_fill_gap(socket, sequence, segment);
			else
			{
				total = size;
				LINK_INSERT_LAST(&socket->received, &segment->link);
			}
			socket->received_size += total;
			tcp_move_window(socket, total);
			s_receive_request *request = socket->receive;
			if (request != 0)
			{
				request->overlapped->bytes += tcp_read_segments(socket, request);
				if (request->size == 0)
					socket_finish_request(socket, request, 0);
				tcp_move_window(socket, 0);
			}
			else if (socket->flags & k_event_readable)
				KeSetEvent(&socket->event, 1, 0);
		}
		else
		{
			// something in front is missing: the confirmation tells the other side what
			socket->unconfirmed += k_confirm_now;
			tcp_keep_early(socket, sequence, segment);
		}
	}
	return socket;
}

// Finds the part of the received sequence numbers `start` to `end` that lies in the window. False if there is none; a packet
// without any is good if it lies in the window or right after it.
// @retail 0x3dd1d2
long c_stack::tcp_clip_to_window(s_socket *socket, dword start, dword end, dword *from, dword *to)
{
	dword limit = socket->receive_next + socket->receive_window;
	*from = is_before(start, socket->receive_next) ? socket->receive_next : start;
	*to = is_after(end, limit) ? limit : end;
	return is_before(*from, *to) || (*from == *to && start == end);
}

// Reads the options of a TCP header; the only one that counts is the largest segment, which `most` gets, or the usual size if
// there is none or it is too small. False if the options are damaged.
// @retail 0x3dd22b
long c_stack::tcp_read_options(const byte *start, dword total, dword *most)
{
	const byte *options = start;
	dword size = total;
	*most = k_default_segment_size;
	while (size != 0)
	{
		byte kind = options[0];
		if (kind == k_tcp_option_end)
			break;
		if (kind == k_tcp_option_none)
		{
			options++;
			size--;
		}
		else
		{
			if (size < 2)
				return 0;
			byte length = options[1];
			if (length < 2 || length > size)
				return 0;
			switch (kind)
			{
			case k_tcp_option_segment_size:
				if (length != k_segment_size_option_size)
					return 0;
				*most = options[2] << 8 | options[3];
				if (*most < k_least_segment_size)
					*most = k_default_segment_size;
				break;
			}
			options += length;
			size -= length;
		}
	}
	return 1;
}

// Copies new data directly to a waiting request and returns how much that took. Ends the request if it is full or the other side
// wants the data to be read at once (k_tcp_psh or k_tcp_urg in `flags`).
// @retail 0x3dd56c
dword c_stack::tcp_give_data(s_socket *socket, dword flags, const byte *data, dword size)
{
	s_receive_request *request = socket->receive;
	dword part = request->size;
	if (size < part)
		part = size;
	memcpy(request->data, data, part);
	request->overlapped->bytes += part;
	request->data += part;
	request->size -= part;
	if (request->size == 0 || (flags & (k_tcp_psh | k_tcp_urg)))
		socket_finish_request(socket, request, 0);
	tcp_move_window(socket, part);
	return part;
}

// Puts data that was missing into the first gap of the list. The data begins at the first missing byte (receive_next, `sequence`),
// and the list must have data behind the gap. Of the new data only that part is kept that lies in front of the next segment, as in
// tcp_keep_early. Returns how many more bytes can be read now: these, and those after them up to the next gap.
// @retail 0x3dd418
dword c_stack::tcp_fill_gap(s_socket *socket, dword sequence, s_segment *segment)
{
	s_segment *before = previous_segment(socket, 0);
	while (before = previous_segment(socket, before), before != 0 && before->end_sequence != sequence)
		;
	s_segment *next = next_segment(socket, before);
	dword overlap;
	if (overlaps(segment, next, overlap))
		cut_end(segment, overlap);
	socket->insert_segment(segment, before);
	dword size = segment->size;
	dword total = size;
	do
	{
		if (segment->end_sequence != first_sequence(next))
			break;
		total += next->size;
		segment = next;
		next = segment_or_none(next->link.Flink, &socket->received);
	}
	while (next != 0);
	if (total > size)
		socket->unconfirmed += k_confirm_now;
	return total;
}

// Keeps data that came too early, after a gap. What is there already is not kept twice. As in the original only that part of the
// new data is kept that lies in front of the next segment: what reaches beyond that one is thrown away, and the other side has to
// send it again.
// @retail 0x3dd4ca
void c_stack::tcp_keep_early(s_socket *socket, dword sequence, s_segment *segment)
{
	s_segment *before = previous_segment(socket, 0);
	if (before != 0 && is_before(sequence, before->end_sequence))
	{
		while (before = previous_segment(socket, before), before != 0 && is_before(sequence, before->end_sequence))
			;
		s_segment *next = next_segment(socket, before);
		dword overlap;
		if (overlaps(segment, next, overlap))
		{
			if (overlap >= segment->size)
			{
				heap_free(segment);
				return;
			}
			cut_end(segment, overlap);
		}
		socket->insert_segment(segment, before);
	}
	else
		LINK_INSERT_LAST(&socket->received, &segment->link);
}

// Puts received data into the list, after `after` or at the front.
// @retail 0x3dd2c2
void s_socket::insert_segment(s_segment *segment, s_segment *after)
{
	if (after == 0)
	{
		LINK_INSERT_FIRST(&received, &segment->link);
	}
	else
	{
		LINK_INSERT_AFTER(&after->link, &segment->link);
	}
}

// Counts `size` more bytes as received, and works out the window: how much the other side may send now. Its end moves on only if
// that is by at least `window_step`, so that the other side does not send many small packets. With 0 for `size` it only counts
// the room that reading has made.
// @retail 0x3dd31e
void c_stack::tcp_move_window(s_socket *socket, dword size)
{
	dword room = socket->receive_size - socket->received_size;
	dword window = socket->receive_window;
	socket->receive_next += size;
	if (room - window + size >= socket->window_step)
		socket->receive_window = room;
	else
		socket->receive_window = window - size;
}

// Sends a packet without data that confirms what has arrived and tells the window. Without memory for it nothing is sent.
// @retail 0x3ddb4c
void c_stack::tcp_send_ack(s_socket *socket)
{
	s_packet *packet = tcp_allocate_packet(socket, socket->remote_address.value, socket->port, socket->remote_port, k_packet_from_heap, 0, 0, 0);
	if (packet != 0)
	{
		dword sequence = tcp_next_sequence(socket);
		socket->unconfirmed = 0;
		s_tcp_fields *tcp = (s_tcp_fields *)packet->tcp_fields();
		tcp->sequence = _byteswap_ulong(sequence);
		tcp->acknowledge = _byteswap_ulong(socket->receive_next);
		tcp->flags = k_tcp_ack;
		tcp->offset = TCP_OFFSET(sizeof(s_tcp_header));
		tcp->window = _byteswap_ushort((word)socket->receive_window);
		send_ip_packet(packet, socket->remote_address, k_protocol_tcp, &socket->route);
	}
}

// Gives a request the data that is there, or keeps the request (socket_keep_receive). Returns 0, k_status_pending or another
// status. If the request has room for data, 0 without any bytes means that the other side has closed and everything is read.
// @retail 0x3dde78
long c_stack::tcp_receive(s_socket *socket, s_receive_request *request)
{
	long status;
	s_irql irql;
	irql.raise();
	tell_address(request, socket->remote_address, socket->remote_port);
	*request->bytes = 0;
	if (socket->received_size != 0)
	{
		*request->bytes += tcp_read_segments(socket, request);
		status = 0;
		dword window = socket->receive_window;
		tcp_move_window(socket, 0);
		if (window < socket->window_step && socket->receive_window >= socket->window_step)
			tcp_send_ack(socket);
	}
	else if (socket->state >= k_state_closing)
		status = 0;
	else
	{
		status = socket->status;
		if (SUCCEEDED(status))
			status = socket_keep_receive(socket, request);
	}
	irql.lower();
	return status;
}

// Copies received data, of which there must be some, to a request and frees what is read. Returns the number of bytes. If the
// other side wanted any of the data to be read at once (k_tcp_psh or k_tcp_urg), `request->size` becomes 0: the request has what
// it needs.
// @retail 0x3dd620
dword c_stack::tcp_read_segments(s_socket *socket, s_receive_request *request)
{
	dword total = 0;
	byte flags = 0;
	do
	{
		s_segment *segment = segment_or_none(socket->received.Flink, &socket->received);
		dword part = segment->size < request->size ? segment->size : request->size;
		memcpy(request->data, (byte *)segment + segment->start, part);
		socket->received_size -= part;
		request->data += part;
		request->size -= part;
		flags |= segment->flags;
		total += part;
		if (part == segment->size)
		{
			LINK_REMOVE(&segment->link);
			heap_free(segment);
		}
		else
		{
			segment->start += (word)part;
			segment->size -= part;
		}
	}
	while (request->size != 0 && socket->received_size != 0);
	if (flags & (k_tcp_psh | k_tcp_urg))
		request->size = 0;
	return total;
}
