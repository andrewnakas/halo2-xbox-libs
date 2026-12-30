// What streams and datagrams share: making and closing sockets, ports, receiving and sending, requests that wait. Begin with
// socket_allocate and socket_close, then socket_receive and socket_send; what differs is in the tcp_... files and in udp.cpp.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// Notes that a request, of either kind, waits for data or for room from now on.
__forceinline void begin_waiting(s_request *kept, long &status)
{
	kept->overlapped->bytes = 0;
	kept->overlapped->flags = 0;
	kept->overlapped->request = kept;
	kept->overlapped->status = status = k_status_pending;
}

// Makes a socket, for a stream or for datagrams; `pooled`: with memory from the stack's own heap. If there are too many, the
// closing stream whose time ends first is closed at once. Returns 0 if there is none or no memory.
// @retail 0x3cf450
s_socket *c_stack::socket_allocate(long stream, long pooled)
{
	dword size = stream ? sizeof(s_socket) : k_datagram_socket_size;
	dword tag = stream ? k_stream_socket_tag : k_datagram_socket_tag;
	while (socket_count >= parameters.max_sockets)
	{
		s_socket *first = 0;
		for (s_socket *socket = next_socket(0); socket != 0; socket = next_socket(socket))
			if ((socket->flags & k_socket_stream) && socket->is_ending && (first == 0 || socket->close_time < first->close_time))
				first = socket;
		if (first == 0)
			break;
		socket_close(first, 1);
	}
	if (socket_count >= parameters.max_sockets)
		return 0;
	s_socket *socket = (s_socket *)(pooled ? heap_allocate_zero(size, tag) : allocate_zero(size, tag));
	if (socket != 0)
	{
		socket->signature = k_signature_free;
		socket->flags = (stream ? k_socket_stream : 0) | (pooled ? k_socket_pooled : 0);
		socket->send_size = parameters.send_kilobytes * 1024;
		socket->receive_size = parameters.receive_kilobytes * 1024;
		LINK_INITIALIZE(&socket->received);
		LINK_INITIALIZE(&socket->sending);
		socket->next = socket->previous = socket;
		socket->event.Header.Type = NotificationEvent;
		socket->event.Header.Size = sizeof(KEVENT) / sizeof(dword);
		socket->event.Header.SignalState = 0;
		LINK_INITIALIZE(&socket->event.Header.WaitListHead);
		if (stream)
			begin_stream(this, socket);
		socket_count++;
	}
	return socket;
}

// Closes a socket. A connected stream first ends its connection, for which it has some time, unless `now` is set or the program
// has set that time to 0 (tcp_close). The memory stays while the program holds the handle or a function of the stack still uses
// the socket (k_socket_held). Returns 0.
// @retail 0x3cef53
long c_stack::socket_close(s_socket *socket, long now)
{
	s_irql irql;
	irql.raise();
	if ((socket->flags & k_socket_stream) && tcp_close(socket, now) == 0)
	{
		socket->set(k_socket_ending | k_socket_send_closed | k_socket_receive_closed);
		socket->signature = k_signature_closed;
	}
	else
	{
		LINK_REMOVE((LIST_ENTRY *)socket);
		socket_drop_all(socket);
		if (socket->flags & k_socket_held)
			socket->set(k_socket_gone);
		else
			socket_free(socket);
	}
	irql.lower();
	return 0;
}

// Frees the memory of a socket.
// @retail 0x3cd81b
void c_stack::socket_free(s_socket *socket)
{
	socket->signature = k_signature_closed;
	if (socket->flags & k_socket_pooled)
		heap_free(socket);
	else
		ExFreePool(socket);
	socket_count--;
}

// Closes all sockets without any time to end their connections.
// @retail 0x3cf400
void c_stack::sockets_close_all()
{
	if (flags & k_stack_sockets_started)
	{
		s_irql irql;
		irql.raise();
		while (sockets.Flink != &sockets)
			socket_close((s_socket *)sockets.Flink, 1);
		while (closing_sockets.Flink != &closing_sockets)
			socket_close((s_socket *)closing_sockets.Flink, 1);
		irql.lower();
	}
}

// Keeps the flags in `mask` and sets `bits`, in one step.
// @retail 0x3cd7e7
void s_socket::change_flags(dword mask, dword bits)
{
	dword old;
	do
	{
		old = flags;
	}
	while (compare_exchange(&flags, (old & mask) | bits, old) != old);
}

// Gives the socket a port; for port 0 the next free one of 1024 to 1255. Two sockets of the same kind can have the same port if
// the new one allows it (k_socket_reuse) and neither wants it alone (k_socket_exclusive). Returns 0, or WSAEADDRINUSE as a status
// if the port, or each one that was tried, is taken.
// @retail 0x3cdbe1
long c_stack::socket_bind(s_socket *socket, s_port port)
{
	long attempts;
	long status;
	if (port.value != 0)
		attempts = 0;
	else
		attempts = parameters.max_sockets < k_free_port_count ? parameters.max_sockets : k_free_port_count;
	s_irql irql;
	irql.raise();
	do
	{
		if (attempts-- > 0)
		{
			word free_port = next_port;
			port.value = _byteswap_ushort(free_port);
			next_port = free_port + 1;
			if (next_port > k_last_free_port)
				next_port = k_first_free_port;
		}
		s_socket *other;
		for (other = next_socket(0); other != 0; other = next_socket(other))
		{
			if ((other->flags & k_socket_bound) && !(socket->flags & k_socket_stream) == !(other->flags & k_socket_stream) && other->port == port.value
				&& ((other->flags & k_socket_exclusive) || (socket->flags & k_socket_exclusive) || !(socket->flags & k_socket_reuse)))
				break;
		}
		if (other == 0)
		{
			socket->port = port.value;
			socket->set(k_socket_bound);
			status = 0;
			goto done;
		}
	}
	while (attempts > 0);
	status = NET_ERROR(WSAEADDRINUSE);
done:
	irql.lower();
	return status;
}

// Finds the socket that a packet is for. One that is connected to the sender goes before one that takes packets from anybody.
// `type`: SOCK_STREAM or SOCK_DGRAM. `open_only`: leaves out streams that are closing. Returns 0 if there is none.
// @retail 0x3ceeb8
s_socket *c_stack::socket_find(word port, dword remote_address, word remote_port, byte type, long open_only)
{
	s_socket *best = 0;
	long datagram = type == SOCK_DGRAM;
	dword best_score = 3;         // the smaller the better: how many of address and port of the sender are left open
	for (s_socket *socket = next_socket(0); socket != 0; socket = next_socket(socket))
	{
		if ((!(socket->flags & k_socket_stream)) != datagram || socket->port != port || (open_only && socket->is_ending))
			continue;
		dword score = 0;
		if (socket->remote_address.value != remote_address)
		{
			if (socket->remote_address.value != 0)
				continue;
			score = 1;
		}
		if (socket->remote_port != remote_port)
		{
			if (socket->remote_port != 0)
				continue;
			score++;
		}
		if (score == 0)
		{
			best = socket;
			break;
		}
		if (score < best_score)
		{
			best = socket;
			best_score = score;
		}
	}
	return best;
}

// Gets a reference to the event of an overlapped request. False if it has none.
__forceinline bool take_event(s_request *request, const s_overlapped *overlapped)
{
	request->event = reference_event(overlapped->event);
	return request->event != 0;
}

// Ends an overlapped request that did not have to wait, once its flags and bytes are stored: stores the status, sets the event and gives
// back the reference to it.
__forceinline void finish_at_once(s_overlapped *overlapped, const s_request *request, dword status)
{
	overlapped->status = status;
	KeSetEvent(request->event, 0, 0);
	ObfDereferenceObject(request->event);
}

// Receives from either kind of socket. Returns 0 or a status. If there is no data yet, an overlapped request is kept
// (k_status_pending); any other caller waits, or gets WSAEWOULDBLOCK if the socket is a non-blocking one. Only one receive can wait
// at a socket, beside one send: a second one gets WSAEWOULDBLOCK in any case. If the other side of a stream has closed and all is
// read, the result is 0 without any bytes. `*request->bytes` gets how much came; for a request that is kept, its s_overlapped::bytes
// does at the end.
// @retail 0x3cebe3
long c_stack::socket_receive(s_socket *socket, s_receive_request *request)
{
	if (socket->flags & k_socket_stream)
	{
		if (!(socket->flags & k_socket_connected))
			return NET_ERROR(WSAENOTCONN);
	}
	else if (!(socket->flags & k_socket_bound))
		return NET_ERROR(WSAEINVAL);
	if (socket->flags & k_socket_receive_closed)
		return socket->closed_status();

	s_overlapped *overlapped = request->overlapped;
	if (overlapped != 0)
	{
		if (!take_event((s_request *)request, overlapped))
			return NET_ERROR(WSASYSCALLFAILURE);
	}
	else
		request->event = 0;

	// a caller without an overlapped request waits on the event of the socket
	s_overlapped waiting;
	dword stream = HAS_FLAG(socket->flags, k_socket_stream);
	long empty = !stream ? socket->received.Flink == &socket->received : socket->received_size == 0;
	if (empty && overlapped == 0)
	{
		if (socket->flags & k_socket_non_blocking)
		{
			if (!stream || socket->state < k_state_closing)
				return NET_ERROR(WSAEWOULDBLOCK);
		}
		else
		{
			request->overlapped = &waiting;
			request->event = &socket->event;
			request->event->Header.SignalState = 0;
		}
	}
	// either the data is there, or the request is kept
	dword status = !(socket->flags & k_socket_stream) ? udp_receive(socket, request) : tcp_receive(socket, request);
	if (status == k_status_pending)
	{
		if (overlapped == 0)
		{
			wait_for_event(request->event, socket->receive_timeout);
			if (waiting.status == k_status_pending)
			{
				s_irql irql;
				irql.raise();
				if (waiting.status == k_status_pending)
					socket_finish_request(socket, request, NET_ERROR(WSAETIMEDOUT));
				irql.lower();
			}
			*request->bytes = waiting.bytes;
			request->flags = waiting.flags;
			status = waiting.status;
		}
	}
	else if (overlapped != 0)
	{
		// it did not have to wait
		overlapped->flags = request->flags;
		overlapped->bytes = *request->bytes;
		finish_at_once(overlapped, (s_request *)request, status);
	}
	return status;
}

// Sends through either kind of socket. If too much is waiting to be sent already, an overlapped request is kept
// (k_status_pending); any other caller waits, or gets WSAEWOULDBLOCK if the socket is a non-blocking one. Only one send can wait at
// a socket, beside one receive: a second one gets WSAEWOULDBLOCK in any case. Returns 0 or a status. If it is 0, `request->size` tells how
// much was taken; for a request that is kept s_overlapped::bytes does at the end, if that is good.
// @retail 0x3ced9f
long c_stack::socket_send(s_socket *socket, s_send_request *request)
{
	if (!(socket->flags & k_socket_connected) && request->address == 0)
		return NET_ERROR(WSAENOTCONN);
	if (socket->flags & k_socket_send_closed)
		return socket->closed_status();
	s_overlapped *overlapped = request->overlapped;
	if (overlapped != 0)
	{
		if (!take_event((s_request *)request, overlapped))
			return NET_ERROR(WSASYSCALLFAILURE);
	}
	// no room
	long status;
	if (socket->sending_size >= (dword)socket->send_size)
	{
		if (overlapped != 0)
		{
			status = socket_keep_send(socket, request);
			if (status == k_status_pending)
				return k_status_pending;
			if (FAILED(status))
				goto done;
		}
		else
		{
			if ((socket->flags & k_socket_non_blocking) || socket->send != 0)
				return NET_ERROR(WSAEWOULDBLOCK);
			status = socket_wait(socket, k_event_writable, socket->send_timeout);
			if (FAILED(status))
				return status;
		}
	}
	if (!(socket->flags & k_socket_stream))
		status = udp_send(socket, request, 0);
	else
		status = tcp_send(socket, request, 0);
done:
	if (overlapped != 0)
	{
		// it did not have to wait
		overlapped->flags = 0;
		overlapped->bytes = request->size;
		finish_at_once(overlapped, (s_request *)request, status);
	}
	return status;
}

// Keeps a request that has to wait for data. An overlapped one is copied, since its caller goes on; the memory for the data, that
// for the address of the sender, and the s_overlapped have to stay until the end. Returns k_status_pending; WSAEWOULDBLOCK if
// another request waits or the caller does not want to wait; or WSAENOBUFS.
// @retail 0x3cdedd
long c_stack::socket_keep_receive(s_socket *socket, s_receive_request *request)
{
	s_receive_request *kept;
	if (socket->receive != 0)
		return NET_ERROR(WSAEWOULDBLOCK);
	if (request->event == 0)
		return NET_ERROR(WSAEWOULDBLOCK);
	if (request->event == &socket->event)
		kept = request;
	else
	{
		kept = (s_receive_request *)ExAllocatePoolWithTag(sizeof(s_receive_request), k_receive_request_tag);
		if (kept == 0)
			return NET_ERROR(WSAENOBUFS);
		*kept = *request;
	}
	socket->receive = kept;
	long status;
	begin_waiting((s_request *)kept, status);
	return status;
}

// Keeps an overlapped request that has to wait until less data is under way. The list of buffers and the address are copied; the
// data and the s_overlapped have to stay. Returns k_status_pending; 0 if there is room now, so nothing was kept; WSAEWOULDBLOCK
// if another request waits; or WSAENOBUFS.
// @retail 0x3cdf52
long c_stack::socket_keep_send(s_socket *socket, s_send_request *request)
{
	long status;
	s_irql irql;
	irql.raise();
	if (socket->send != 0)
		status = NET_ERROR(WSAEWOULDBLOCK);
	else if (socket->sending_size < (dword)socket->send_size)
		status = 0;
	else
	{
		dword size = sizeof(s_send_request) + request->buffer_count * sizeof(s_buffer) + (request->address != 0 ? sizeof(s_socket_address) : 0);
		s_send_request *kept = (s_send_request *)ExAllocatePoolWithTag(size, k_send_request_tag);
		if (kept == 0)
			status = NET_ERROR(WSAENOBUFS);
		else
		{
			socket->send = kept;
			*kept = *request;
			byte *end = (byte *)(kept + 1);
			if (request->address != 0)
			{
				kept->address = (s_socket_address *)end;
				*kept->address = *request->address;
				end = (byte *)(kept->address + 1);
			}
			kept->buffers = (s_buffer *)end;
			memcpy(kept->buffers, request->buffers, request->buffer_count * sizeof(s_buffer));
			begin_waiting((s_request *)kept, status);
		}
	}
	irql.lower();
	return status;
}

// Ends a waiting request, of either kind: stores the result and wakes its caller. Does nothing for 0.
// @retail 0x3ce216
void c_stack::socket_finish_request(s_socket *socket, void *waiting, dword status)
{
	s_request *request = (s_request *)waiting;
	if (request != 0)
	{
		if ((s_request *)socket->send == request)
			socket->send = 0;
		else if ((s_request *)socket->receive == request)
			socket->receive = 0;
		request->overlapped->status = status;
		KeSetEvent(request->event, 1, 0);
		if (request->event != &socket->event)    // a copy that socket_keep_... has made
		{
			ObfDereferenceObject(request->event);
			ExFreePool(request);
		}
	}
}

// Ends the waiting requests and throws away all data, received and not yet sent, and the route.
// @retail 0x3ce2e6
void c_stack::socket_drop_all(s_socket *socket)
{
	long status = NET_ERROR(WSAECANCELLED);
	if (FAILED(socket->status))
		status = socket->status;
	socket_finish_request(socket, socket->receive, status);
	socket_finish_request(socket, socket->send, status);
	socket_drop_received(socket);
	while (socket->sending.Flink != &socket->sending)
	{
		LIST_ENTRY *entry = socket->sending.Flink;
		LINK_REMOVE(entry);
		packet_drop(PACKET_OF_LINK(entry));
	}
	socket->sending_size = 0;
	if (socket->route != 0)
	{
		route_release(socket->route);
		socket->route = 0;
	}
}

// Throws away the data that was not read yet.
// @retail 0x3cd863
void c_stack::socket_drop_received(s_socket *socket)
{
	while (socket->received.Flink != &socket->received)
	{
		LIST_ENTRY *entry = socket->received.Flink;
		LINK_REMOVE(entry);
		heap_free(entry);
	}
	socket->received_size = 0;
}

// Breaks all streams to an address that is no longer good; 0 stands for all real addresses, so that the channels stay.
// @retail 0x3ce268
void c_stack::sockets_drop_address(dword address)
{
	if ((flags & k_stack_sockets_started) && !(flags & k_stack_sockets_stopped))
	{
		s_socket *socket = next_socket(0);
		while (socket != 0)
		{
			s_socket *following = next_socket(socket);
			if ((socket->flags & k_socket_stream) && socket->state > k_state_listen && socket->remote_address.value != 0
				&& (socket->remote_address.value == address || (address == 0 && !socket->remote_address.is_made_up())))
				tcp_break(socket, NET_ERROR(WSAECONNRESET));
			socket = following;
		}
	}
}

// Returns the number of bytes in all buffers together.
// @retail 0x3cd695
dword __stdcall buffers_size(const s_buffer *buffers, dword count)
{
	dword size = 0;
	for (; count != 0; count--)
		size += (buffers++)->size;
	return size;
}

// Copies `size` bytes from a list of buffers, beginning `offset` bytes after its start; less if the list ends before.
// @retail 0x3cd6ae
void __stdcall buffers_read(const s_buffer *buffers, dword count, dword offset, char *destination, dword size)
{
	while (size > 0 && count-- != 0)
	{
		char *data = buffers->data;
		dword length = buffers->size;
		if (offset > 0)
		{
			dword skip = offset < length ? offset : length;
			data += skip;
			length -= skip;
			offset -= skip;
		}
		if (length > 0)
		{
			if (size < length)
				length = size;
			size -= length;
			memcpy(destination, data, length);
			destination += length;
		}
		buffers++;
	}
}
