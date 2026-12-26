// Network library, the stream sockets: window and options of a packet, the lists of received data, the time of an answer,
// packets to send, sockets made by a listening one, short answers, the connection (start, end, repeats, timer), sending
// what waits, what was confirmed, data that arrives, closing, every packet that comes in.
// @flags /O1 /Oi
#include "xnet.h"

#define MINIMUM(a, b) ((a) < (b) ? (a) : (b))
#define MAXIMUM(a, b) ((a) > (b) ? (a) : (b))

enum
{
	k_answer_now = 0x20000,           // added to s_socket::unanswered
};

enum                              // s_tcp_fields::flags
{
	k_finish = 1,
	k_start = 2,
	k_reset = 4,
	k_push = 8,
	k_confirm = 0x10,
	k_urgent = 0x20,
};

enum                              // s_socket::state
{
	k_state_closed = 0,
	k_state_listening = 1,
	k_state_asked = 2,
	k_state_answered = 3,
	k_state_open = 4,
	k_state_finished = 5,         // we have closed, not confirmed
	k_state_half_open = 6,        // confirmed, the other side still sends
	k_state_both_finished = 7,    // the other side has closed too, ours is not confirmed
	k_state_waiting = 8,          // for late packets
	k_state_other_finished = 9,
	k_state_last = 10,            // after 9 we have closed too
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

__forceinline s_stream_packet *packet_or_none(LIST_ENTRY *entry, const LIST_ENTRY *list)
{
	return entry != list ? (s_stream_packet *)PACKET_OF_LINK(entry) : 0;
}

__forceinline s_stream_packet *first_packet(s_socket *socket)
{
	return packet_or_none(socket->sending.Flink, &socket->sending);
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
	if (socket->field_60 == 0 && !((socket->flags >> 24) & 1))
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

s_socket *c_stack::function_3dda6e(s_socket *socket)
{
	if (socket->field_7d >= socket->field_7e)
		return 0;
	s_socket *child = function_3cf450(1, 1);
	if (child == 0)
		return 0;
	socket->function_3dd87b(child);
	if (socket->flags & 0x2000000)
		child->set(0x2000000);
	return child;
}

void c_stack::function_3ddab2(s_socket *socket, s_ip_address address, word port, word remote_port, dword sequence, dword confirmed, byte flags)
{
	s_packet *packet = function_3dd6d3(socket, address.value, port, remote_port, 0x40000, 0, 0, 0);
	if (packet != 0)
	{
		s_tcp_fields *tcp = (s_tcp_fields *)packet->function_3d0821();
		tcp->sequence = _byteswap_ulong(sequence);
		tcp->acknowledge = _byteswap_ulong(confirmed);
		tcp->flags = flags | k_reset;
		tcp->offset = 0x50;
		tcp->window = 0;
		function_3d409b(packet, address, 6, 0);
	}
}

void c_stack::function_3ddb17(s_socket *socket)
{
	function_3ddab2(socket, socket->remote_address, socket->port, socket->remote_port, function_3dd2ef(socket), socket->receive_next, k_confirm);
}

void c_stack::function_3ddb4c(s_socket *socket)
{
	s_packet *packet = function_3dd6d3(socket, socket->remote_address.value, socket->port, socket->remote_port, 0x40000, 0, 0, 0);
	if (packet != 0)
	{
		dword sequence = function_3dd2ef(socket);
		socket->unanswered = 0;
		s_tcp_fields *tcp = (s_tcp_fields *)packet->function_3d0821();
		tcp->sequence = _byteswap_ulong(sequence);
		tcp->acknowledge = _byteswap_ulong(socket->receive_next);
		tcp->flags = k_confirm;
		tcp->offset = 0x50;
		tcp->window = _byteswap_ushort((word)socket->receive_window);
		function_3d409b(packet, socket->remote_address, 6, (s_route **)&socket->field_4c);
	}
}

long c_stack::function_3ddbd3(s_socket *socket)
{
	s_stream_packet *packet = first_packet(socket);
	if (packet->data_size <= socket->send_window)
	{
		socket->clear(0x200);
		if (packet->tries != 0)
		{
			packet->tries = 0;
			function_3dd756(socket, packet, 1);
		}
		else
			socket->repeat_time = 0;
		return 0;
	}
	return 1;
}

void c_stack::function_3ddc34(s_socket *socket)
{
	socket->field_b8 = (socket->send_next - socket->confirmed) / 2;
	if (socket->field_b8 < socket->field_bc * 2)
		socket->field_b8 = socket->field_bc * 2;
	socket->field_b4 = socket->field_bc * 3 + socket->field_b8;
	socket->set(0x400);
	socket->field_7f = 0;
	function_3dd756(socket, first_packet(socket), 1);
}

// the time after which late packets are forgotten
__forceinline void start_waiting(c_stack *stack, s_socket *socket)
{
	dword due = stack->time + stack->parameters.wait_seconds * 10;
	if (socket->close_time == 0 || due < socket->close_time)
		socket->close_time = stack->function_3cff61(&socket->timer, due - stack->time);
}

void c_stack::function_3ddca2(s_socket *socket, dword sequence)
{
	if (sequence != socket->receive_next)
		return;
	socket->unanswered += k_answer_now;
	socket->receive_next = sequence + 1;
	if (socket->flags & 0x8000)
		KeSetEvent(&socket->event, 1, 0);
	function_3ce216(socket, socket->receive, 0);
	dword state = socket->state;
	switch (state)
	{
	case k_state_answered:
	case k_state_open:
		if (socket->flags & 0x800)
			KeSetEvent(&socket->event, 1, 0);
		socket->state = k_state_other_finished;
		break;
	case k_state_finished:
		if (socket->sending.Flink == &socket->sending)
		{
			socket->state = k_state_both_finished;
			break;
		}
	case k_state_half_open:
		socket->state = k_state_waiting;
	case k_state_waiting:
		start_waiting(this, socket);
		break;
	}
}

void c_stack::function_3ddd6b(s_socket *socket, const s_tcp_fields *tcp)
{
	s_stream_packet *packet = first_packet(socket);
	dword confirmed = _byteswap_ulong(tcp->acknowledge);
	socket->confirmed = confirmed;
	socket->send_window = _byteswap_ushort(tcp->window);
	socket->window_sequence = _byteswap_ulong(tcp->sequence);
	socket->window_start = confirmed;
	if (socket->measured_time != 0)
		function_3dd35d(socket);
	LINK_REMOVE(&packet->link);
	function_3cd848(packet);
	socket->connect_time = 0;
	socket->repeat_time = 0;
	if (socket->field_bc > socket->field_cc)
		socket->field_bc = socket->field_cc;
	socket->field_b4 = socket->field_bc * 2;
	socket->field_b8 = MAXIMUM(socket->send_window, socket->field_b4);
	socket->window_step = MINIMUM((dword)socket->send_size / 2, socket->field_bc);
	if (socket->window_step < 1)
		socket->window_step = 1;
	socket->state = k_state_open;
	socket->set(_socket_connected);
	if (socket->flags & 0x4000)
		KeSetEvent(&socket->event, 1, 0);
	s_socket *parent = socket->field_60;
	if (parent != 0 && (parent->flags & 0x2000))
		KeSetEvent(&parent->event, 1, 0);
}

__forceinline void tell_address(s_receive_request *request, s_ip_address address, word port)
{
	if (request->address != 0)
	{
		request->address->address = address.value;
		request->address->port = port;
	}
}

long c_stack::function_3dde78(s_socket *socket, s_receive_request *request)
{
	long status;
	s_irql irql;
	irql.raise();
	tell_address(request, socket->remote_address, socket->remote_port);
	*request->bytes = 0;
	if (socket->received_size != 0)
	{
		*request->bytes += function_3dd620(socket, request);
		status = 0;
		dword window = socket->receive_window;
		function_3dd31e(socket, 0);
		if (window < socket->window_step && socket->receive_window >= socket->window_step)
			function_3ddb4c(socket);
	}
	else if (socket->state >= k_state_both_finished)
		status = 0;
	else
	{
		status = socket->status;
		if (SUCCEEDED(status))
			status = function_3cdedd(socket, request);
	}
	irql.lower();
	return status;
}

// how much may be sent now
__forceinline long room_of(const s_socket *socket)
{
	dword end = socket->send_window + socket->window_start;
	dword limit = socket->field_b4 + socket->confirmed;
	return (is_after(end, limit) ? limit : end) - socket->send_next;
}

__forceinline bool may_send(s_socket *socket, const s_stream_packet *packet)
{
	return packet->data_size == 0 || (long)packet->data_size <= room_of(socket);
}

long c_stack::function_3ddf2a(s_socket *socket)
{
	s_stream_packet *packet = socket->unsent;
	if (may_send(socket, packet))
	{
		socket->clear(0x200);
		if (socket->measured_time == 0)
		{
			socket->measured_time = time;
			socket->measured_sequence = packet->sequence;
		}
		packet->send_time = time;
		function_3dd756(socket, packet, packet->tries != 0);
		socket->send_next = packet->end_sequence;
		socket->unsent = packet_or_none(packet->link.Flink, &socket->sending);
		return 1;
	}
	if (socket->send_next == socket->confirmed)
	{
		// nothing is on its way: ask again later
		socket->set(0x200);
		socket->repeat_time = function_3cff61(&socket->timer, MAXIMUM(socket->field_dc, (dword)parameters.min_wait_seconds * 5));
	}
	return 0;
}

s_socket *c_stack::function_3de021(s_socket *socket)
{
	LIST_ENTRY *entry = socket->sending.Flink;
	if (entry == &socket->sending)
		return socket;
	s_stream_packet *packet = (s_stream_packet *)PACKET_OF_LINK(entry);
	if (packet->tries >= parameters.field_37)
		return function_3dd914(socket, NET_ERROR(0x274c));
	socket->measured_time = 0;
	if (socket->flags & 0x200)
	{
		if (packet->tries == 0)
		{
			function_3dd756(socket, packet, 0);
			socket->send_next = packet->end_sequence;
			socket->unsent = packet_or_none(packet->link.Flink, &socket->sending);
			return socket;
		}
	}
	else
	{
		socket->field_b8 = (socket->send_next - socket->confirmed) / 2;
		if (socket->field_b8 < socket->field_bc * 2)
			socket->field_b8 = socket->field_bc * 2;
		socket->field_b4 = socket->field_bc;
		socket->clear(0x400);
		socket->field_7f = 0;
	}
	function_3dd756(socket, packet, packet->tries != 0);
	return socket;
}

void c_stack::function_3de0f0(s_socket *socket, s_packet *packet_, byte flags, dword size)
{
	s_stream_packet *packet = (s_stream_packet *)packet_;
	packet->socket = socket;
	packet->data_size = 0;
	packet->references = 1;
	packet->tries = 0;
	packet->stream_flags = flags;
	packet->header_size = (flags & k_start) ? 0x18 : 0x14;
	packet->sequence = socket->send_end;
	if (flags & (k_start | k_finish))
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
		function_3ddf2a(socket);
	}
}

void c_stack::function_3de188(s_timer *timer)
{
	s_socket *socket = (s_socket *)((byte *)timer - 0x6c);
	dword now = time;
	if (socket->unanswered != 0)
		function_3ddb4c(socket);
	if (socket->connect_time != 0 && now >= socket->connect_time)
	{
		socket->connect_time = 0;
		if (function_3dd914(socket, NET_ERROR(0x274c)) == 0)
			return;
	}
	if (socket->repeat_time != 0 && now >= socket->repeat_time)
	{
		socket->repeat_time = 0;
		if (function_3de021(socket) == 0)
			return;
	}
	if (socket->close_time != 0 && now >= socket->close_time)
	{
		socket->close_time = 0;
		function_3cef53(socket, 1);
		return;
	}
	dword next = socket->unanswered != 0 ? now : 0xffffffff;
	if (socket->connect_time > 0 && socket->connect_time < next)
		next = socket->connect_time;
	if (socket->repeat_time > 0 && socket->repeat_time < next)
		next = socket->repeat_time;
	if (socket->close_time > 0 && socket->close_time < next)
		next = socket->close_time;
	function_3cfefc(&socket->timer, next);
}

long c_stack::function_3de265(s_socket *socket, long answer)
{
	if (socket->sending.Flink != &socket->sending)
	{
		LIST_ENTRY *entry = socket->sending.Flink;
		LINK_REMOVE(entry);
		function_3cd848(PACKET_OF_LINK(entry));
	}
	socket->confirmed = socket->send_next = socket->send_end = socket->first_sequence;
	s_packet *packet = function_3dd6d3(socket, socket->remote_address.value, socket->port, socket->remote_port, answer ? 0x40000 : 0, 4,
		sizeof(s_stream_packet), &c_stack::function_3dd744);
	if (packet == 0)
	{
		long status = NET_ERROR(k_error_no_buffers);
		function_3dd914(socket, status);
		return status;
	}
	byte *option = packet->function_3d0501();
	*option++ = 2;
	*option++ = 4;
	*option++ = (byte)(socket->field_cc >> 8);
	*option = (byte)socket->field_cc;
	socket->connect_time = function_3cff61(&socket->timer, parameters.start_seconds * 5);
	function_3de0f0(socket, packet, answer ? k_start | k_confirm : k_start, 0);
	return 0;
}

long c_stack::function_3de348(s_socket *socket)
{
	s_packet *packet = function_3dd6d3(socket, socket->remote_address.value, socket->port, socket->remote_port, 0, 0, sizeof(s_stream_packet),
		&c_stack::function_3dd744);
	if (packet == 0)
		return NET_ERROR(k_error_no_buffers);
	function_3de0f0(socket, packet, k_confirm | k_finish, 0);
	return 0;
}

long c_stack::function_3de391(s_socket *socket, const s_tcp_fields *tcp, const byte *options, dword size)
{
	if (!function_3dd22b(options, size, &size))
		return 0;
	socket->remote_sequence = _byteswap_ulong(tcp->sequence);
	socket->receive_next = socket->remote_sequence + 1;
	socket->field_bc = size;
	long result;
	if (tcp->flags & k_confirm)
	{
		function_3ddd6b(socket, tcp);
		socket->unanswered += k_answer_now;
		result = 0;
	}
	else
	{
		socket->state = k_state_answered;
		result = function_3de265(socket, 1);
	}
	return SUCCEEDED(result);
}

long c_stack::function_3de405(s_socket *socket, long how, long quiet)
{
	long result = 0;
	s_irql irql;
	irql.raise();
	if ((how & _socket_receive_closed) && !(socket->flags & _socket_receive_closed))
	{
		socket->set(_socket_receive_closed);
		if (socket->received_size != 0)
		{
			function_3ddb17(socket);
			result = quiet ? 0 : NET_ERROR(0x2746);
			socket = function_3dd914(socket, NET_ERROR(0x2746));
		}
		else if (socket->receive != 0)
			function_3ce216(socket, socket->receive, NET_ERROR(0x274a));
	}
	if ((how & _socket_send_closed) && !(socket->flags & _socket_send_closed))
	{
		if (socket->send != 0)
			function_3ce216(socket, socket->send, NET_ERROR(0x274a));
		dword state = socket->state;
		switch (state)
		{
		case k_state_answered:
		case k_state_open:
			result = function_3de348(socket);
			if (SUCCEEDED(result))
			{
				socket->state = k_state_finished;
				socket->set(_socket_send_closed);
			}
			break;
		case k_state_other_finished:
			result = function_3de348(socket);
			if (SUCCEEDED(result))
			{
				socket->state = k_state_last;
				socket->set(_socket_send_closed);
			}
			break;
		default:
			result = NET_ERROR(k_error_not_connected);
			break;
		}
	}
	socket->clear(0x80);
	irql.lower();
	return result;
}

long c_stack::function_3de502(s_socket *socket, s_send_request *request, long flags)
{
	long status = 0;
	s_buffer *buffer = request->buffers;
	dword left = request->size;
	dword most = socket->field_bc;
	dword room = MAXIMUM(socket->send_size - socket->sending_size, most);
	if (left > room)
		request->size = left = most;
	char *data = buffer->data;
	dword data_left = buffer->size;
	while (left > 0)
	{
		dword size = MINIMUM(most, left);
		s_packet *packet = function_3dd6d3(socket, socket->remote_address.value, socket->port, socket->remote_port, flags, size,
			sizeof(s_stream_packet), &c_stack::function_3dd744);
		if (packet == 0)
		{
			request->size -= left;
			if (request->size == 0)
				status = NET_ERROR(k_error_no_buffers);
			break;
		}
		left -= size;
		byte *to = packet->function_3d0501();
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
				dword part = MINIMUM(rest, data_left);
				memcpy(to, data, part);
				to += part;
				data += part;
				data_left -= part;
				rest -= part;
			}
		}
		s_irql irql;
		irql.raise();
		status = socket->status;
		if (FAILED(status))
		{
			function_3d03cf(packet);
			irql.lower();
			break;
		}
		function_3de0f0(socket, packet, left == 0 ? k_confirm | k_push : k_confirm, size);
		irql.lower();
	}
	socket->set(0x100);
	return status;
}

void c_stack::function_3de6a1(s_socket *socket, dword confirmed)
{
	long count = 0;
	if (is_after(confirmed, socket->confirmed))
	{
		socket->confirmed = confirmed;
		if (socket->measured_time != 0 && is_after(confirmed, socket->measured_sequence))
			function_3dd35d(socket);
		s_stream_packet *packet = first_packet(socket);
		while (packet != 0)
		{
			if (packet->tries == 0 || is_before(confirmed, packet->end_sequence))
				break;
			LIST_ENTRY *next = packet->link.Flink;
			LINK_REMOVE(socket->sending.Flink);
			socket->sending_size -= packet->data_size;
			function_3cd848(packet);
			count++;
			packet = packet_or_none(next, &socket->sending);
		}
	}
	long repeating = (socket->flags >> 10) & 1;
	if (repeating)
	{
		if (count != 0)
			socket->field_b4 = socket->field_b8;
		else
		{
			socket->field_b4 += socket->field_bc;
			if (socket->field_b4 > 0xffff)
				socket->field_b4 = 0xffff;
		}
	}
	else
	{
		if (socket->field_b4 < socket->field_b8)
		{
			socket->field_b4 += socket->field_bc;
			if (socket->field_b4 > 0xffff)
				socket->field_b4 = 0xffff;
		}
		else
		{
			dword more = socket->field_bc * socket->field_bc / socket->field_b4;
			if (more < 1)
				more = 1;
			socket->field_b4 += more;
			if (socket->field_b4 > 0xffff)
				socket->field_b4 = 0xffff;
		}
	}
	if (count != 0)
	{
		socket->clear(0x200);
		socket->clear(0x400);
		socket->repeat_time = 0;
		socket->field_7f = 0;
		if (socket->confirmed != socket->send_next)
		{
			s_stream_packet *packet = first_packet(socket);
			if (packet->send_time + socket->field_dc <= time)
				function_3de021(socket);
			else
			{
				dword due = packet->send_time + socket->field_dc;
				socket->repeat_time = function_3cff61(&socket->timer, due - time);
			}
		}
		if (socket->sending_size < (dword)socket->send_size)
		{
			s_send_request *request = socket->send;
			if (request != 0)
			{
				long status = function_3de502(socket, request, 0x40000);
				request->overlapped->bytes = request->size;
				function_3ce216(socket, request, status);
			}
			else if (socket->flags & 0x1000)
				KeSetEvent(&socket->event, 1, 0);
		}
	}
	else if (socket->flags & 0x200)
	{
		s_stream_packet *packet = first_packet(socket);
		if (!is_before(confirmed, packet->sequence) && packet->tries >= parameters.field_37 - 1)
			packet->tries--;
	}
	else if (socket->confirmed != socket->send_next && !repeating)
	{
		if (++socket->field_7f >= 4)
			function_3ddc34(socket);
	}
	if ((socket->flags & 0x200) && function_3ddbd3(socket))
		return;
	while (socket->unsent != 0 && function_3ddf2a(socket))
		;
}

s_socket *c_stack::function_3de91e(s_socket *socket, const s_tcp_fields *tcp, byte *data, dword size)
{
	dword sequence = _byteswap_ulong(tcp->sequence);
	if (tcp->flags & k_confirm)
	{
		dword confirmed = _byteswap_ulong(tcp->acknowledge);
		if (!is_before(confirmed, socket->confirmed))
		{
			if (is_after(confirmed, socket->send_next))
			{
				socket->unanswered += k_answer_now;
				return socket;
			}
			if (is_before(socket->window_sequence, sequence) || (socket->window_sequence == sequence && !is_after(socket->window_start, confirmed)))
			{
				socket->send_window = _byteswap_ushort(tcp->window);
				socket->window_sequence = sequence;
				socket->window_start = confirmed;
			}
			function_3de6a1(socket, confirmed);
			if (socket->state >= k_state_finished && socket->state != k_state_other_finished && socket->sending.Flink == &socket->sending)
			{
				switch (socket->state)
				{
				case k_state_finished:
					socket->state = k_state_half_open;
					break;
				case k_state_both_finished:
					socket->state = k_state_waiting;
					start_waiting(this, socket);
					return 0;
				case k_state_last:
					function_3cef53(socket, 1);
					return 0;
				}
			}
		}
	}
	if (socket->state < k_state_both_finished && size != 0)
	{
		socket->unanswered += size;
		if (sequence != socket->receive_next || size > socket->receive_window)
		{
			dword first, end;
			if (!function_3dd1d2(socket, sequence, sequence + size, &first, &end))
			{
				socket->unanswered += k_answer_now;
				return socket;
			}
			data += first - sequence;
			sequence = first;
			size = end - sequence;
		}
		if (socket->flags & _socket_receive_closed)
		{
			function_3ddb17(socket);
			function_3dd914(socket, NET_ERROR(0x2746));
			return 0;
		}
		if (socket->receive != 0 && sequence == socket->receive_next && socket->received.Flink == &socket->received)
		{
			dword part = function_3dd56c(socket, tcp->flags, data, size);
			if (part == size)
				return socket;
			data += part;
			size -= part;
			sequence += part;
		}
		s_segment *segment = (s_segment *)function_3d0130(size + 0x14, 'bTEN');
		if (segment == 0)
			return socket;
		segment->end_sequence = sequence + size;
		segment->start = 0x14;
		segment->flags = tcp->flags;
		segment->size = size;
		memcpy(segment->data, data, size);
		if (sequence == socket->receive_next)
		{
			dword total;
			s_segment *last = previous_segment(socket, 0);
			if (last != 0 && last->end_sequence != sequence)
				total = function_3dd418(socket, sequence, segment);
			else
			{
				total = size;
				LINK_INSERT_LAST(&socket->received, &segment->link);
			}
			socket->received_size += total;
			function_3dd31e(socket, total);
			s_receive_request *request = socket->receive;
			if (request != 0)
			{
				request->overlapped->bytes += function_3dd620(socket, request);
				if (request->size == 0)
					function_3ce216(socket, request, 0);
				function_3dd31e(socket, 0);
			}
			else if (socket->flags & 0x800)
				KeSetEvent(&socket->event, 1, 0);
		}
		else
		{
			socket->unanswered += k_answer_now;
			function_3dd4ca(socket, sequence, segment);
		}
	}
	return socket;
}

long c_stack::function_3dec03(s_socket *socket, long now)
{
	if (!now && socket->state >= k_state_answered && (socket->linger_on == 0 || socket->linger_time > 0)
		&& SUCCEEDED(function_3de405(socket, _socket_send_closed | _socket_receive_closed, 0)))
	{
		socket->close_time = function_3cff61(&socket->timer, (socket->linger_on != 0 ? socket->linger_time : parameters.field_36) * 5);
		return 0;
	}
	if (socket->field_60 != 0)
		socket->field_60->function_3dd29e(socket);
	else
		function_3dd5d4(socket, 0);
	function_3cfefc(&socket->timer, 0xffffffff);
	return 1;
}

long c_stack::function_3dec98(s_socket *socket, dword address, s_port port, long answer)
{
	s_ip_address remote(address);
	if (port.value == 0 || address == 0 || address == 0xffffffff || remote.multicast() || ((byte)address == 127 && address != 0x100007f))
		return NET_ERROR(0x2741);
	if (socket->state == k_state_listening)
		return NET_ERROR(k_error_invalid);
	if (!(socket->flags & _socket_bound))
	{
		long status = function_3cdbe1(socket, 0);
		if (FAILED(status))
			return status;
	}
	long result;
	s_irql irql;
	irql.raise();
	if (socket->flags & 0x80)
	{
		LINK_REMOVE((LIST_ENTRY *)socket);
		socket->linger_time = parameters.field_36;
		socket->field_cc = socket->field_bc = 0x200;
		socket->linger_on = 0;
		socket->field_84 = 0;
		socket->field_b8 = socket->field_b4 = 0xffff;
		socket->field_d4 = 0;
		socket->field_dc = socket->field_d8 = parameters.field_38 * 5;
		LINK_INITIALIZE(&socket->field_64);
		socket->timer.initialize(&c_stack::function_3de188);
		socket->clear(0x1f998);
		socket->event.Header.SignalState = 0;
		socket->status = 0;
		LINK_INSERT_LAST(&sockets, (LIST_ENTRY *)socket);
	}
	else if (FAILED(socket->status))
	{
		result = socket->status;
		goto done;
	}
	if (socket->state > k_state_listening && !answer)
	{
		result = NET_ERROR(0x2735);
		goto done;
	}
	{
		s_socket *other = next_socket(0);
		while (other != 0)
		{
			s_socket *following = next_socket(other);
			if ((other->flags & _socket_stream) && other->port == socket->port && other->remote_address.value == address && other->remote_port == port.value)
			{
				if (!(other->flags & 0x1000000))
				{
					result = NET_ERROR(0x2740);
					goto done;
				}
				function_3cef53(other, 1);
			}
			other = following;
		}
	}
	if (!answer)
		socket->state = k_state_asked;
	socket->field_cc = 0x518;
	socket->receive_size = ((dword)socket->receive_size + 0x517) / 0x518 * 0x518;
	if ((dword)socket->receive_size > (dword)parameters.max_receive_kilobytes * 1024)
		socket->receive_size = parameters.max_receive_kilobytes * 1024;
	socket->remote_address.value = address;
	socket->remote_port = port.value;
	{
		LARGE_INTEGER counter;
		function_3dcfe2(&counter);
		socket->first_sequence = counter.LowPart;
	}
	socket->receive_window = socket->receive_size;
	result = function_3de265(socket, answer);
done:
	irql.lower();
	return result;
}

long c_stack::function_3deee1(s_socket *socket, const s_tcp_fields *tcp, dword address, s_port port, const byte *options, dword size)
{
	if (!function_3dd22b(options, size, &size))
		return 0;
	s_socket *child = function_3dda6e(socket);
	if (child != 0)
	{
		child->state = k_state_answered;
		child->remote_sequence = _byteswap_ulong(tcp->sequence);
		child->receive_next = child->remote_sequence + 1;
		child->field_bc = size;
		child->set(0x400000);
		long result = function_3dec98(child, address, port, 1);
		child->clear(0x400000);
		if (FAILED(result))
		{
			if (child->flags & 0x800000)
				function_3cd81b(child);
			else
				function_3cef53(child, 1);
		}
		else
			LINK_INSERT_LAST(&sockets, (LIST_ENTRY *)child);
	}
	return 1;
}

void c_stack::function_3def9e(s_packet *packet, s_ip_header *ip, s_port source, s_port destination, s_tcp_fields *tcp, byte *data, dword size)
{
	dword options_size = ((tcp->offset >> 2) & 0x3c) - sizeof(s_tcp_header);
	s_socket *socket = function_3ceeb8(destination.value, ip->source.value, source.value, 1, tcp->flags & k_start);
	if ((packet->flags & 7) < 4 && !(packet->flags & 0x2000000) && (socket == 0 || !(socket->flags & 0x2000000)))
		return;
	byte state;
	if (socket == 0)
		goto reject;
	state = socket->state;
	if (state >= k_state_open && !(tcp->flags & (k_finish | k_start | k_reset)))
	{
			socket = function_3de91e(socket, tcp, data, size);
			if (socket == 0)
				return;
			if (tcp->flags & k_push)
				socket->unanswered += k_answer_now;
	}
	else
	{
		if (state == k_state_closed)
			goto reject;
			byte flags = tcp->flags;
			long confirms = flags & k_confirm;
			switch ((dword)state)
			{
			default:
			{
				dword sequence = _byteswap_ulong(tcp->sequence);
				dword first, end;
				if (!function_3dd1d2(socket, sequence, sequence + ((flags >> 1) & 1) + (flags & 1) + size, &first, &end))
				{
					if (!(flags & k_reset))
						socket->unanswered += k_answer_now;
					break;
				}
				if (flags & k_reset)
				{
					function_3dd914(socket, NET_ERROR(0x2746));
					return;
				}
				if (flags & k_start)
				{
					if (sequence != first)
						return;
					function_3dd914(socket, NET_ERROR(0x2746));
					goto reject;
				}
				if (!(flags & k_confirm))
					return;
				if (socket->state == k_state_answered)
				{
					dword confirmed = _byteswap_ulong(tcp->acknowledge);
					if (!is_after(confirmed, socket->confirmed) || is_after(confirmed, socket->send_next))
						goto reject;
					function_3ddd6b(socket, tcp);
				}
				socket = function_3de91e(socket, tcp, data, size);
				if (socket == 0)
					return;
				if (tcp->flags & k_finish)
					function_3ddca2(socket, end - 1);
				break;
			}
			case k_state_asked:
				if (confirms)
				{
					dword confirmed = _byteswap_ulong(tcp->acknowledge);
					if (!is_after(confirmed, socket->confirmed) || is_after(confirmed, socket->send_next))
						goto reject;
				}
				if (flags & k_reset)
				{
					if (confirms)
						function_3dd914(socket, NET_ERROR(0x2746));
					return;
				}
				if (!(flags & k_start))
					return;
				if (!function_3de391(socket, tcp, data - options_size, options_size))
					goto reject;
				break;
			case k_state_listening:
				if (flags & k_reset)
					return;
				if (confirms)
					goto reject;
				if (!(flags & k_start))
					return;
				if (!function_3deee1(socket, tcp, ip->source.value, source, data - options_size, options_size))
					goto reject;
				break;
			}
	}
	if (socket->unanswered > 0)
	{
		if (socket->unanswered < socket->field_cc * 2 && socket->receive_window != 0)
			function_3cfefc(&socket->timer, time);
		else
			function_3ddb4c(socket);
	}
	return;
reject:
	byte asked = tcp->flags;
	if (!(asked & k_reset))
	{
		dword sequence, confirmed;
		byte flags;
		if (asked & k_confirm)
		{
			sequence = _byteswap_ulong(tcp->acknowledge);
			confirmed = 0;
			flags = 0;
		}
		else
		{
			confirmed = _byteswap_ulong(tcp->sequence) + ((asked >> 1) & 1) + size + (asked & 1);
			sequence = 0;
			flags = k_confirm;
		}
		function_3ddab2(socket, ip->source, destination.value, source.value, sequence, confirmed, flags);
	}
}
