// Network library, the datagram sockets: shutdown, receiving, sending (with a part that is not encrypted), the address of
// the other side, delivery of what arrives, a packet that was sent.
// @flags /O1 /Oi
#include "xl.h"

struct s_certificate { byte unknown_00[8]; dword title_id; byte unknown_0c[0xa0]; dword version; };

#include "xnet.h"

#define MINIMUM(a, b) ((a) < (b) ? (a) : (b))

// where the address of a sender goes
__forceinline void tell_address(s_receive_request *request, s_ip_address address, word port)
{
	if (request->address != 0)
	{
		request->address->address = address.value;
		request->address->port = port;
	}
}

long c_stack::function_3df28f(s_socket *socket, long how)
{
	s_irql irql;
	irql.raise();
	if (how & _socket_receive_closed)
	{
		function_3ce216(socket, socket->receive, NET_ERROR(0x274a));
		function_3cd863(socket);
	}
	if (how & _socket_send_closed)
		function_3ce216(socket, socket->send, NET_ERROR(0x274a));
	socket->set(how);
	irql.lower();
	return 0;
}

long c_stack::function_3df2f3(s_socket *socket, s_receive_request *request)
{
	long status;
	s_irql irql;
	irql.raise();
	s_received *entry = (s_received *)socket->received.Flink;
	if (&entry->link == &socket->received)
	{
		status = function_3cdedd(socket, request);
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
		request->flags = 0x8000;
		status = NET_ERROR(0x2738);
	}
	*request->bytes = size;
	memcpy(request->data, entry->data, size);
	function_3d0265(entry);
	return status;
}

long c_stack::function_3df3b2(s_socket *socket, s_send_request *request, long flags)
{
	s_ip_address address;
	word port;
	s_route **route;
	const s_address *to = request->address;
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
		route = (s_route **)&socket->field_4c;
	}
	if (function_3d1664(address.value))
		return NET_ERROR(0x2751);
	long split = (socket->flags >> 2) & 1;
	dword start = 0;                  // of the data in the buffers
	dword size = request->size;
	dword open_size = 0;              // of the part that is not encrypted
	struct { dword title_id, version; } title;
	if (split)
	{
		word secret_size;
		if (size < 2)
			return NET_ERROR(0x2738);
		function_3cd6ae(request->buffers, request->buffer_count, 0, (char *)&secret_size, 2);
		if ((dword)secret_size + 2 > size)
			return NET_ERROR(0x2738);
		start = 2;
		open_size = size - secret_size - 2;
		size = secret_size;
	}
	if (address.value != 0 && (address.value & 0xff) == 0)
		flags |= split ? 7 : 6;
	else if (address.value == 0xffffffff)
	{
		if (socket->flags & 0x2000000)
			flags |= 0x10000003;
		else
		{
			const s_certificate *certificate = *(const s_certificate **)0x10118;
			title.title_id = certificate->title_id;
			title.version = certificate->version;
			flags |= 7;
			open_size = 8;
		}
	}
	else
	{
		flags |= 3;
		if (socket->flags & 0x2000000)
			flags |= 0x10000000;
	}
	if (address.value != 0 && (address.value & 0xff) == 0)
	{
		if (open_size + size > 0x518)
			return NET_ERROR(0x2738);
	}
	else if (open_size + size > 0x554)
		return NET_ERROR(0x2738);
	if (((dword)flags & 7) >= 6)
		flags |= function_3d04b9(socket->port, port) << 16;
	else if (split)
	{
		start = 0;
		open_size = 0;
		size = request->size;
	}
	s_packet *packet = function_3d0732('nTEN', flags, size, open_size, sizeof(s_packet), &c_stack::function_3df850);
	if (packet == 0)
		return NET_ERROR(k_error_no_buffers);
	packet->data_size = request->size;
	packet->socket = socket;
	packet->references = 2;
	packet->function_3d040e(socket->port, port);
	if (size > 0)
		function_3cd6ae(request->buffers, request->buffer_count, start, (char *)packet->function_3d0501(), size);
	if (open_size > 0)
	{
		if (address.value == 0xffffffff)
			memcpy(packet->function_3d0542(), &title, open_size);
		else
			function_3cd6ae(request->buffers, request->buffer_count, start + size, (char *)packet->function_3d0542(), open_size);
	}
	s_irql irql;
	irql.raise();
	socket->sending_size += request->size;
	LINK_INSERT_LAST(&socket->sending, &packet->link);
	function_3d409b(packet, address, 0x11, route);
	irql.lower();
	return 0;
}

long c_stack::function_3df61c(s_socket *socket, dword address, s_port port)
{
	if ((address != 0 || port.value != 0) && (address == 0 || port.value == 0))
		return NET_ERROR(0x2741);
	if (s_ip_address(address).multicast() && address != 0xffffffff)
		return NET_ERROR(0x2741);
	if ((byte)address == 127 && address != 0x100007f)
		return NET_ERROR(0x2741);
	if (address == socket->remote_address.value && port.value == socket->remote_port)
		return 0;
	if (address == 0xffffffff && !(socket->flags & 0x20000))
		return NET_ERROR(k_error_access);
	long status;
	s_irql irql;
	irql.raise();
	if (socket->flags & _socket_connected)
	{
		socket->remote_address.value = 0;
		socket->remote_port = 0;
		if (socket->field_4c != 0)
		{
			function_3d0a69(socket->field_4c);
			socket->field_4c = 0;
		}
		socket->clear(_socket_connected);
	}
	function_3cd863(socket);
	if (address != 0)
	{
		if (!(socket->flags & _socket_bound))
		{
			long result = function_3cdbe1(socket, 0);
			if (FAILED(result))
			{
				status = result;
				goto done;
			}
		}
		socket->remote_address.value = address;
		socket->remote_port = port.value;
		socket->set(_socket_connected);
	}
	status = 0;
done:
	irql.lower();
	return status;
}

void c_stack::function_3df710(s_socket *socket, s_ip_address address, word port, const void *data, dword size, const void *more, dword more_size, long split)
{
	s_buffer buffers[3];
	dword count;
	dword total = size;
	dword first_size;
	if (split)
	{
		first_size = size;
		buffers[0].data = (char *)&first_size;
		buffers[0].size = 2;
		buffers[1].data = (char *)data;
		buffers[1].size = size;
		buffers[2].data = (char *)more;
		buffers[2].size = more_size;
		count = 3;
		total = size + more_size + 2;
	}
	else
	{
		buffers[0].data = (char *)data;
		buffers[0].size = size;
		count = 1;
	}
	s_receive_request *request = socket->receive;
	if (request != 0)
	{
		s_overlapped *overlapped = request->overlapped;
		tell_address(request, address, port);
		dword part = MINIMUM(total, request->size);
		function_3cd6ae(buffers, count, 0, request->data, part);
		overlapped->bytes = part;
		long status;
		if (part < total)
		{
			overlapped->flags = 0x8000;
			status = NET_ERROR(0x2738);
		}
		else
		{
			overlapped->flags = 0;
			status = 0;
		}
		function_3ce216(socket, request, status);
	}
	else if (socket->received_size < (dword)socket->receive_size)
	{
		s_received *entry = (s_received *)function_3d0130(total + 0x14, '9TEN');
		if (entry != 0)
		{
			function_3cd6ae(buffers, count, 0, (char *)entry->data, total);
			entry->address = address.value;
			entry->port = port;
			entry->size = total;
			socket->received_size += total;
			LINK_INSERT_LAST(&socket->received, &entry->link);
			if (socket->flags & 0x800)
				KeSetEvent(&socket->event, 1, 0);
		}
	}
}

void c_stack::function_3df850(s_packet *packet)
{
	if (--packet->references > 0)
	{
		s_socket *socket = packet->socket;
		LINK_REMOVE(&packet->link);
		socket->sending_size -= packet->data_size;
		if (socket->sending_size < (dword)socket->send_size)
		{
			s_send_request *request = socket->send;
			if (request != 0)
			{
				long status = function_3df3b2(socket, request, 0x40000);
				request->overlapped->bytes = request->size;
				function_3ce216(socket, request, status);
			}
			else if (socket->flags & 0x1000)
				KeSetEvent(&socket->event, 1, 0);
		}
	}
	function_3d03cf(packet);
}

void c_stack::function_3df8d3(s_packet *packet, s_ip_header *ip, s_port source, s_port destination, const void *data, dword size, const void *more, dword more_size)
{
	s_ip_address to = ip->destination;
	s_ip_address from = ip->source;
	long found = 0;
	long split = (packet->flags & 7) == 7;
	if (to.value == 0xffffffff)
	{
		for (s_socket *socket = next_socket(0); socket != 0; socket = next_socket(socket))
		{
			if ((socket->flags & (_socket_bound | _socket_receive_closed | _socket_raw | _socket_stream)) == _socket_bound && socket->port == destination.value
				&& (socket->remote_address.value == from.value || socket->remote_address.value == 0)
				&& (socket->remote_port == source.value || socket->remote_port == 0) && (socket->flags & 0x20000)
				&& ((packet->flags & 7) >= 4 || (socket->flags & 0x2000000)))
			{
				function_3df710(socket, from, source.value, data, size, 0, 0, 0);
				found = 1;
			}
		}
		if (!found)
			return;
	}
	else
	{
		s_socket *socket = function_3ceeb8(destination.value, from.value, source.value, 2, 0);
		if ((packet->flags & 7) < 4 && !(packet->flags & 0x2000000) && (socket == 0 || !(socket->flags & 0x2000000)))
			return;
		if (socket != 0 && (socket->flags & _socket_bound) && !(socket->flags & _socket_receive_closed) && ((socket->flags & _socket_raw) || !split))
			function_3df710(socket, from, source.value, data, size, more, more_size, split);
	}
}
