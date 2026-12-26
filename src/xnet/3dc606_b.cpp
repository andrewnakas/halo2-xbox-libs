// Network library, streams: window and options of a packet, the lists of received data, the time of an answer, packets to
// send, new sockets of a listening one, a socket that was reset.
// @flags /O1 /Oi
#include "xnet.h"

enum
{
	k_answer_now = 0x20000,           // added to s_socket::unanswered
	k_push = 8,                       // s_tcp_fields::flags
	k_urgent = 0x20,
	k_state_open = 4,
};

__forceinline s_segment *segment_or_none(LIST_ENTRY *entry, const LIST_ENTRY *list)
{
	return entry != list ? (s_segment *)entry : 0;
}

// the one before; the last one for 0
__forceinline s_segment *previous_segment(s_socket *socket, s_segment *segment)
{
	return segment_or_none(segment == 0 ? socket->received.Blink : segment->link.Blink, &socket->received);
}

// the one behind; the first one for 0
__forceinline s_segment *next_segment(s_socket *socket, s_segment *segment)
{
	if (segment == 0)
		return segment_or_none(socket->received.Flink, &socket->received);
	return segment_or_none(segment->link.Flink, &socket->received);
}

__forceinline s_stream_packet *first_packet(s_socket *socket)
{
	LIST_ENTRY *entry = socket->sending.Flink;
	return entry != &socket->sending ? (s_stream_packet *)PACKET_OF_LINK(entry) : 0;
}

#define SOCKET_OF_LINK(entry) ((s_socket *)((byte *)(entry) - 0x64))

__forceinline s_socket *child_or_none(LIST_ENTRY *entry, const LIST_ENTRY *list)
{
	return entry != list ? SOCKET_OF_LINK(entry) : 0;
}

// sequence numbers wrap around
__forceinline bool is_before(dword a, const dword &b)
{
	return (long)(a - b) < 0;
}

__forceinline bool is_after(const dword &a, dword b)
{
	return (long)(a - b) > 0;
}

__forceinline dword first_sequence(const s_segment *segment)
{
	return segment->end_sequence - segment->size;
}

// the part of the data that lies in the window; 0 if there is none
long c_stack::function_3dd1d2(s_socket *socket, dword start, dword end, dword *from, dword *to)
{
	dword limit = socket->receive_next + socket->receive_window;
	*from = is_before(start, socket->receive_next) ? socket->receive_next : start;
	*to = is_after(end, limit) ? limit : end;
	return is_before(*from, *to) || (*from == *to && start == end);
}

long c_stack::function_3dd22b(const byte *start, dword total, dword *most)
{
	const byte *options = start;
	dword size = total;
	*most = 0x200;
	while (size != 0)
	{
		byte kind = options[0];
		if (kind == 0)
			break;
		if (kind == 1)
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
			case 2:
				if (length != 4)
					return 0;
				*most = options[2] << 8 | options[3];
				if (*most < 0x58)
					*most = 0x200;
				break;
			}
			options += length;
			size -= length;
		}
	}
	return 1;
}

void s_socket::function_3dd29e(s_socket *child)
{
	LINK_REMOVE(&child->field_64);
	child->field_60 = 0;
	LINK_INITIALIZE(&child->field_64);
	field_7d--;
}

void s_socket::function_3dd2c2(s_segment *segment, s_segment *after)
{
	if (after == 0)
		LINK_INSERT_FIRST(&received, &segment->link)
	else
	{
		segment->link.Flink = after->link.Flink;
		segment->link.Blink = &after->link;
		after->link.Flink->Blink = &segment->link;
		after->link.Flink = &segment->link;
	}
}

dword c_stack::function_3dd2ef(s_socket *socket)
{
	dword end = socket->send_window + socket->window_start;
	return socket->state >= k_state_open && is_after(socket->send_next, end) ? end : socket->send_next;
}

void c_stack::function_3dd31e(s_socket *socket, dword size)
{
	dword room = socket->receive_size - socket->received_size;
	dword window = socket->receive_window;
	socket->receive_next += size;
	if (room - window + size >= socket->window_step)
		socket->receive_window = room;
	else
		socket->receive_window = window - size;
}

void c_stack::function_3dd35d(s_socket *socket)
{
	long passed = time - socket->measured_time;
	socket->measured_time = 0;
	if (socket->field_d4 != 0)
	{
		long difference = passed - ((long)socket->field_d4 >> 3);
		socket->field_d4 += difference;
		if ((long)socket->field_d4 <= 0)
			socket->field_d4 = 1;
		if (difference < 0)
			difference = -difference;
		difference += socket->field_d8 - ((long)socket->field_d8 >> 2);
		socket->field_d8 = difference;
		if (difference <= 0)
			socket->field_d8 = 1;
	}
	else if (passed == 0)
	{
		socket->field_d8 = 1;
		socket->field_d4 = 1;
	}
	else
	{
		socket->field_d4 = passed << 3;
		socket->field_d8 = passed << 1;
	}
	socket->field_dc = ((long)socket->field_d4 >> 3) + socket->field_d8;
	if (socket->field_dc < (dword)parameters.min_repeat_seconds * 5)
		socket->field_dc = parameters.min_repeat_seconds * 5;
}

dword c_stack::function_3dd418(s_socket *socket, dword sequence, s_segment *segment)
{
	s_segment *before = previous_segment(socket, 0);
	while (before = previous_segment(socket, before), before != 0 && before->end_sequence != sequence)
		;
	s_segment *behind = next_segment(socket, before);
	if (is_after(segment->end_sequence, first_sequence(behind)))
	{
		dword overlap = segment->end_sequence - first_sequence(behind);
		segment->size -= overlap;
		segment->end_sequence -= overlap;
	}
	socket->function_3dd2c2(segment, before);
	dword size = segment->size;
	dword total = size;
	do
	{
		if (segment->end_sequence != first_sequence(behind))
			break;
		total += behind->size;
		segment = behind;
		behind = segment_or_none(behind->link.Flink, &socket->received);
	}
	while (behind != 0);
	if (total > size)
		socket->unanswered += k_answer_now;
	return total;
}

void c_stack::function_3dd4ca(s_socket *socket, dword sequence, s_segment *segment)
{
	s_segment *before = previous_segment(socket, 0);
	if (before != 0 && is_before(sequence, before->end_sequence))
	{
		while (before = previous_segment(socket, before), before != 0 && is_before(sequence, before->end_sequence))
			;
		s_segment *behind = next_segment(socket, before);
		if (is_after(segment->end_sequence, first_sequence(behind)))
		{
			dword overlap = segment->end_sequence - first_sequence(behind);
			if (overlap >= segment->size)
			{
				function_3d0265(segment);
				return;
			}
			segment->size -= overlap;
			segment->end_sequence -= overlap;
		}
		socket->function_3dd2c2(segment, before);
	}
	else
		LINK_INSERT_LAST(&socket->received, &segment->link);
}

dword c_stack::function_3dd56c(s_socket *socket, dword flags, const byte *data, dword size)
{
	s_receive_request *request = socket->receive;
	dword part = request->size;
	if (size < part)
		part = size;
	memcpy(request->data, data, part);
	request->overlapped->bytes += part;
	request->data += part;
	request->size -= part;
	if (request->size == 0 || (flags & (k_push | k_urgent)))
		function_3ce216(socket, request, 0);
	function_3dd31e(socket, part);
	return part;
}

void c_stack::function_3dd5d4(s_socket *socket, dword count)
{
	while (socket->field_7d > count)
	{
		s_socket *child = child_or_none(socket->field_64.Blink, &socket->field_64);
		socket->function_3dd29e(child);
		function_3cef53(child, 1);
	}
}

dword c_stack::function_3dd620(s_socket *socket, s_receive_request *request)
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
			function_3d0265(segment);
		}
		else
		{
			segment->start += (word)part;
			segment->size -= part;
		}
	}
	while (request->size != 0 && socket->received_size != 0);
	if (flags & (k_push | k_urgent))
		request->size = 0;
	return total;
}

s_packet *c_stack::function_3dd6d3(s_socket *socket, dword address, word port, word remote_port, dword flags, dword size, dword header, packet_callback release)
{
	if (address != 0 && (byte)address == 0)
		flags |= function_3d04b9(port, remote_port) << 16 | 5;
	else
	{
		flags |= 2;
		if (socket != 0 && (socket->flags & 0x2000000))
			flags |= 0x10000000;
	}
	s_packet *packet = function_3d0732('mTEN', flags, size, 0, header, release);
	if (packet != 0)
		packet->function_3d040e(port, remote_port);
	return packet;
}

void c_stack::function_3dd744(s_packet *packet)
{
	if (--packet->references == 0)
		function_3d03cf(packet);
}

void c_stack::function_3dd756(s_socket *socket, s_stream_packet *packet, long again)
{
	if (packet->references <= 1)
	{
		socket->unanswered = 0;
		if (!again || (packet->flags & 7) < 4 || function_3d16ad(packet, socket->remote_address.value))
		{
			s_tcp_fields *tcp = (s_tcp_fields *)packet->function_3d0821();
			tcp->offset = ((dword)packet->header_size + 3) / 4 << 4;
			packet->function_3d040e(socket->port, socket->remote_port);
			tcp->sequence = _byteswap_ulong(packet->sequence);
			tcp->acknowledge = _byteswap_ulong(socket->receive_next);
			tcp->flags = packet->stream_flags;
			tcp->window = _byteswap_ushort((word)socket->receive_window);
			packet->references++;
			function_3d409b(packet, socket->remote_address, 6, (s_route **)&socket->field_4c);
		}
	}
	if (packet == first_packet(socket))
	{
		dword least = ((socket->flags & 0x200) ? parameters.min_wait_seconds : parameters.min_repeat_seconds) * 5;
		socket->repeat_time = socket->field_dc << (byte)packet->tries;
		if (socket->repeat_time < least)
			socket->repeat_time = least;
		dword most = parameters.max_repeat_seconds * 5;
		if (socket->repeat_time > most)
			socket->repeat_time = most;
		socket->repeat_time = function_3cff61(&socket->timer, socket->repeat_time);
	}
	packet->tries++;
}

void s_socket::function_3dd87b(s_socket *child)
{
	field_7d++;
	child->field_60 = this;
	LINK_INSERT_LAST(&field_64, &child->field_64);
	child->change(0x3e0020, (flags & 0x3e0000) | _socket_bound);
	child->port = port;
	child->send_timeout = send_timeout;
	child->receive_timeout = receive_timeout;
	child->send_size = send_size;
	child->receive_size = receive_size;
	child->linger = linger;
}

s_socket *s_socket::function_3dd8e5()
{
	s_socket *child = child_or_none(field_64.Flink, &field_64);
	while (child != 0 && !(child->flags & _socket_connected))
		child = child_or_none(child->field_64.Flink, &field_64);
	return child;
}

s_socket *c_stack::function_3dd914(s_socket *socket, dword status)
{
	if (socket->field_60 == 0 && !(socket->flags & 0x1000000))
	{
		LINK_REMOVE((LIST_ENTRY *)socket);
		LINK_INSERT_LAST(&closing_sockets, (LIST_ENTRY *)socket);
		if (status == NET_ERROR(0x2746) && socket->state < k_state_open)
			status += 7;
		socket->status = status;
		long again = socket->state < k_state_open && !(socket->flags & (_socket_send_closed | _socket_receive_closed));
		socket->set(_socket_send_closed | _socket_receive_closed);
		socket->state = 0;
		memset(&socket->field_88, 0, 0x60);
		function_3cfefc(&socket->timer, 0xffffffff);
		socket->linger_time = parameters.field_36;
		socket->field_cc = socket->field_bc = 0x200;
		socket->linger_on = 0;
		socket->field_84 = 0;
		socket->field_d4 = 0;
		socket->field_b8 = socket->field_b4 = 0xffff;
		socket->field_dc = socket->field_d8 = parameters.field_38 * 5;
		LINK_INITIALIZE(&socket->field_64);
		socket->timer.initialize(&c_stack::function_3de188);
		socket->clear(0x600);
		socket->field_7f = 0;
		if (socket->flags & 0x1f800)
			KeSetEvent(&socket->event, 1, 0);
		function_3ce2e6(socket);
		if (again)
			socket->set(0x80);
		return socket;
	}
	function_3cef53(socket, 1);
	return 0;
}
