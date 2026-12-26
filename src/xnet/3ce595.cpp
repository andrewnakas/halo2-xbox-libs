// Network library: the socket calls that move data and wait (bind, connect, select, receive, send, results of
// overlapped calls), creating and closing sockets, the disk partition with the network settings.
// @flags /O1 /Oi
#include "xnet.h"

// memory from the kernel's pool, all zero
__forceinline void *allocate_zero(dword size, dword tag)
{
	void *result = ExAllocatePoolWithTag(size, tag);
	if (result != 0)
		memset(result, 0, size);
	return result;
}

// the event object behind the caller's handle, with a reference; 0 if there is none
__forceinline KEVENT *reference_event(HANDLE handle)
{
	void *object;
	if (handle != 0 && ObReferenceObjectByHandle(handle, &ExEventObjectType, &object) == 0)
		return (KEVENT *)object;
	return 0;
}

// waiting time for the kernel: relative, in units of 100 ns
__forceinline NTSTATUS wait_for_event(KEVENT *event, long milliseconds)
{
	LARGE_INTEGER time;
	time.QuadPart = (int64)milliseconds * -10000;
	return KeWaitForSingleObject(event, (KWAIT_REASON)6, 1, 0, milliseconds != 0 ? &time : 0);
}

long c_stack::function_3ce595(dword handle, const s_address *address, long)
{
	long error = start_error();
	if (report_error(error))
		return -1;
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	if (socket->flags & _socket_bound)
		error = k_error_invalid;
	else if (address->address != 0)
		error = 0x2741;
	else
		error = error_of(function_3cdbe1(socket, address->port));
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}

long c_stack::function_3ce619(dword handle, const s_address *address, long)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	long error;
	if ((socket->flags & _socket_connected) && (socket->flags & _socket_stream))
		error = 0x2748;
	else
	{
		long status;
		dword remote = address->address;
		s_port port(address->port);
		if (function_3d1664(remote))
			status = NET_ERROR(0x2751);
		else if (!(socket->flags & _socket_stream))
			status = function_3df61c(socket, remote, port);
		else if (socket->flags & 0x40000)
		{
			status = function_3dec98(socket, remote, port, 0);
			if (SUCCEEDED(status))
				status = NET_ERROR(k_error_would_block);
		}
		else
		{
			status = function_3dec98(socket, remote, port, 0);
			if (SUCCEEDED(status))
			{
				status = function_3ce193(socket, 0x4000, 0);
				socket->set(0x100);
			}
		}
		error = error_of(status);
	}
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}

long c_stack::function_3ce714(long count, s_fd_set *read, s_fd_set *write, s_fd_set *except, const long *timeout)
{
	KWAIT_BLOCK few_blocks[3];
	long result = 0;
	KWAIT_BLOCK *blocks = few_blocks;
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	long read_count = read != 0 ? read->count & 0xffff : 0;
	long write_end = read_count + (write != 0 ? write->count & 0xffff : 0);
	count = write_end + (except != 0 ? except->count & 0xffff : 0);
	if (count == 0)
	{
		SetLastError(k_error_invalid);
		return -1;
	}
	long error;
	s_select_entry one_entry;
	KEVENT *one_event;
	s_select_entry *entries;
	KEVENT **events;
	if (count == 1)
	{
		events = &one_event;
		entries = &one_entry;
		memset(&one_entry, 0, sizeof(one_entry));
	}
	else
	{
		entries = (s_select_entry *)allocate_zero(count * sizeof(s_select_entry), 'hTEN');
		events = (KEVENT **)ExAllocatePoolWithTag(count * sizeof(KEVENT *), 'hTEN');
		if (entries == 0 || events == 0)
		{
			count = 0;
			error = k_error_no_buffers;
			goto done;
		}
	}
	error = function_3cdcfa(read, entries, 0, 0x1a800);
	if (error != 0)
		goto done;
	error = function_3cdcfa(write, entries, read_count, 0x5000);
	if (error != 0)
		goto done;
	error = function_3cdcfa(except, entries, write_end, 0x10000);
	if (error != 0)
		goto done;

	LARGE_INTEGER time;
	LARGE_INTEGER *time_pointer;
	if (timeout != 0)
	{
		time_pointer = &time;
		time.QuadPart = ((int64)timeout[0] * -1000000 - timeout[1]) * 10;
	}
	else
		time_pointer = 0;
	if (time_pointer == 0 || time.QuadPart != 0)
	{
		long event_count = 0;
		long i;
		for (i = 0; i < count; i++)
		{
			s_socket *socket = entries[i].socket;
			if (entries[i].all_events != 0)
			{
				if (function_3cddd8(socket, entries[i].all_events, -1) != 0)
					break;
				events[event_count++] = &socket->event;
			}
		}
		if (i == count)
		{
			if (event_count > 3)
			{
				blocks = (KWAIT_BLOCK *)allocate_zero(event_count * sizeof(KWAIT_BLOCK), 'hTEN');
				if (blocks == 0)
				{
					error = k_error_no_buffers;
					goto done;
				}
			}
			NTSTATUS status = KeWaitForMultipleObjects(event_count, (void **)events, (WAIT_TYPE)1, (KWAIT_REASON)6, 1, 0, time_pointer, blocks);
			if ((status < 0 || status >= event_count) && status != 0x102)
			{
				error = k_error_fault;
				goto done;
			}
		}
	}
	if (read != 0)
		read->count = 0;
	if (write != 0)
		write->count = 0;
	if (except != 0)
		except->count = 0;
	result = 0;
	{
		for (long i = 0; i < count; i++)
		{
			if (function_3cddd8(entries[i].socket, entries[i].events, 0) != 0)
			{
				dword j;
				for (j = 0; j < entries[i].set->count; j++)
					if (entries[i].set->sockets[j] == entries[i].handle)
						break;
				if (j == entries[i].set->count && entries[i].set->count < 64)
				{
					entries[i].set->sockets[j] = entries[i].handle;
					entries[i].set->count++;
				}
				result++;
			}
		}
	}
	error = 0;
done:
	{
		for (long i = 0; i < count; i++)
		{
			s_socket *socket = entries[i].socket;
			if (socket != 0 && entries[i].all_events != 0)
			{
				socket->clear(0x1f800);
				socket->signature = k_socket_free;
			}
		}
	}
	if (blocks != few_blocks && blocks != 0)
		ExFreePool(blocks);
	if (entries != &one_entry && entries != 0)
		ExFreePool(entries);
	if (events != &one_event && events != 0)
		ExFreePool(events);
	if (report_error(error))
		return -1;
	return result;
}

long c_stack::function_3cea9b(dword handle, s_overlapped *overlapped, dword *bytes, long wait, dword *flags)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return 0;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return 0;
	if (overlapped->status == k_status_pending && wait)
	{
		WaitForSingleObject(overlapped->event, 0xffffffff);
		s_irql irql;
		irql.raise();
		if (overlapped->status == k_status_pending)
			function_3ce216(socket, overlapped->request, overlapped->bytes != 0 ? 0 : NET_ERROR(0x2777));
		irql.lower();
	}
	long status = overlapped->status;
	if (status != k_status_pending && SUCCEEDED(status))
	{
		*bytes = overlapped->bytes;
		*flags = overlapped->flags;
	}
	long error = status == k_status_pending ? 0x3e4 : error_of(status);
	socket->signature = k_socket_free;
	if (report_error(error))
		return 0;
	return 1;
}

long c_stack::function_3ceb6f(dword handle)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	s_irql irql;
	irql.raise();
	function_3ce216(socket, socket->receive, NET_ERROR(0x2777));
	function_3ce216(socket, socket->send, NET_ERROR(0x2777));
	irql.lower();
	socket->signature = k_socket_free;
	return 0;
}

long c_stack::function_3cebe3(s_socket *socket, s_receive_request *request)
{
	if (socket->flags & _socket_stream)
	{
		if (!(socket->flags & _socket_connected))
			return NET_ERROR(k_error_not_connected);
	}
	else if (!(socket->flags & _socket_bound))
		return NET_ERROR(k_error_invalid);
	if (socket->flags & _socket_receive_closed)
		return socket->closed_status();

	s_overlapped *overlapped = request->overlapped;
	if (overlapped != 0)
	{
		request->event = reference_event(overlapped->event);
		if (request->event == 0)
			return NET_ERROR(0x277b);
	}
	else
		request->event = 0;

	s_overlapped waiting;
	dword stream = (socket->flags >> 1) & 1;
	long empty = !stream ? socket->received.Flink == &socket->received : socket->received_size == 0;
	if (empty && overlapped == 0)
	{
		if (socket->flags & 0x40000)
		{
			if (!stream || socket->state < 7)
				return NET_ERROR(k_error_would_block);
		}
		else
		{
			request->overlapped = &waiting;
			request->event = &socket->event;
			request->event->Header.SignalState = 0;
		}
	}
	dword status = !(socket->flags & _socket_stream) ? function_3df2f3(socket, request) : function_3dde78(socket, request);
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
					function_3ce216(socket, request, NET_ERROR(0x274c));
				irql.lower();
			}
			*request->bytes = waiting.bytes;
			request->flags = waiting.flags;
			status = waiting.status;
		}
	}
	else if (overlapped != 0)
	{
		overlapped->flags = request->flags;
		overlapped->bytes = *request->bytes;
		overlapped->status = status;
		KeSetEvent(request->event, 0, 0);
		ObfDereferenceObject(request->event);
	}
	return status;
}

long c_stack::function_3ced9f(s_socket *socket, s_send_request *request)
{
	if (!(socket->flags & _socket_connected) && request->address == 0)
		return NET_ERROR(k_error_not_connected);
	if (socket->flags & _socket_send_closed)
		return socket->closed_status();
	s_overlapped *overlapped = request->overlapped;
	if (overlapped != 0)
	{
		request->event = reference_event(overlapped->event);
		if (request->event == 0)
			return NET_ERROR(0x277b);
	}
	long status;
	if (socket->sending_size >= (dword)socket->send_size)
	{
		if (overlapped != 0)
		{
			status = function_3cdf52(socket, request);
			if (status == k_status_pending)
				return k_status_pending;
			if (FAILED(status))
				goto done;
		}
		else
		{
			if ((socket->flags & 0x40000) || socket->send != 0)
				return NET_ERROR(k_error_would_block);
			status = function_3ce193(socket, 0x1000, socket->send_timeout);
			if (FAILED(status))
				return status;
		}
	}
	if (!(socket->flags & _socket_stream))
		status = function_3df3b2(socket, request, 0);
	else
		status = function_3de502(socket, request, 0);
done:
	if (overlapped != 0)
	{
		overlapped->flags = 0;
		overlapped->bytes = request->size;
		overlapped->status = status;
		KeSetEvent(request->event, 0, 0);
		ObfDereferenceObject(request->event);
	}
	return status;
}

s_socket *c_stack::function_3ceeb8(word port, dword remote_address, word remote_port, byte type, long open_only)
{
	s_socket *best = 0;
	long datagram = type == 2;
	dword best_score = 3;
	for (s_socket *socket = next_socket(0); socket != 0; socket = next_socket(socket))
	{
		if (!(socket->flags & _socket_stream) != datagram || socket->port != port || (open_only && (socket->flags & 0x1000000)))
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

long c_stack::function_3cef53(s_socket *socket, long now)
{
	s_irql irql;
	irql.raise();
	if ((socket->flags & _socket_stream) && function_3dec03(socket, now) == 0)
	{
		socket->set(0x1000000 | _socket_send_closed | _socket_receive_closed);
		socket->signature = k_socket_closed;
	}
	else
	{
		LINK_REMOVE((LIST_ENTRY *)socket);
		function_3ce2e6(socket);
		if (socket->flags & 0x400000)
			socket->set(0x800000);
		else
			function_3cd81b(socket);
	}
	irql.lower();
	return 0;
}

long c_stack::function_3cefd1(dword handle, char *data, dword size, dword flags)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	dword result;
	s_receive_request request;
	request.data = data;
	request.size = size;
	request.address = 0;
	request.flags = flags;
	request.bytes = &result;
	request.overlapped = 0;
	long error = error_of(function_3cebe3(socket, &request));
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return result;
}

long c_stack::function_3cf062(dword handle, s_buffer *buffers, dword, dword *bytes, dword *flags, s_overlapped *overlapped, void *)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	s_receive_request request;
	request.data = buffers->data;
	request.size = buffers->size;
	request.address = 0;
	request.flags = *flags;
	request.bytes = bytes;
	request.overlapped = overlapped;
	long status = function_3cebe3(socket, &request);
	*flags = request.flags;
	long error = error_of(status);
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}

long c_stack::function_3cf0ff(dword handle, s_buffer *buffers, dword, dword *bytes, dword *flags, s_address *address, long *size, s_overlapped *overlapped, void *)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	s_receive_request request;
	request.data = buffers->data;
	request.size = buffers->size;
	request.flags = *flags;
	request.bytes = bytes;
	request.overlapped = overlapped;
	request.address = address;
	if (address != 0)
	{
		memset(address, 0, sizeof(*address));
		*size = sizeof(*address);
		address->family = 2;
	}
	long status = function_3cebe3(socket, &request);
	*flags = request.flags;
	long error = error_of(status);
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}

long c_stack::function_3cf1bd(dword handle, const char *data, dword size, dword)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	s_buffer buffer;
	buffer.size = size;
	buffer.data = (char *)data;
	s_send_request request;
	request.overlapped = 0;
	request.buffers = &buffer;
	request.buffer_count = 1;
	request.size = size;
	request.address = 0;
	long error = error_of(function_3ced9f(socket, &request));
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return request.size;
}

long c_stack::function_3cf252(dword handle, s_buffer *buffers, dword count, dword *bytes, dword, s_overlapped *overlapped, void *)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	s_send_request request;
	request.overlapped = overlapped;
	request.buffers = buffers;
	request.buffer_count = (word)count;
	request.size = function_3cd695(buffers, count);
	request.address = 0;
	long error;
	long status = function_3ced9f(socket, &request);
	if (SUCCEEDED(status))
	{
		*bytes = request.size;
		error = 0;
	}
	else
		error = RtlNtStatusToDosError(status);
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}

long c_stack::function_3cf2ed(dword handle, s_buffer *buffers, dword count, dword *bytes, dword, const s_address *address, long, s_overlapped *overlapped, void *)
{
	long error = start_error();
	if (report_error(error))
		return -1;
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	long status;
	s_send_request request;
	request.overlapped = overlapped;
	request.buffers = buffers;
	request.buffer_count = (word)count;
	request.size = function_3cd695(buffers, count);
	if (!(socket->flags & _socket_stream) && address != 0)
	{
		dword remote = address->address;
		if (remote == 0 || address->port == 0 || ((byte)remote == 0x7f && remote != 0x100007f)
			|| ((remote & 0xf0) == 0xe0 && remote != 0xffffffff && !(socket->flags & 0x2000000)))
		{
			error = 0x2741;
			goto done;
		}
		if (remote == 0xffffffff && !(socket->flags & 0x20000))
		{
			error = k_error_access;
			goto done;
		}
		if (!(socket->flags & _socket_bound))
		{
			status = function_3cdbe1(socket, 0);
			if (FAILED(status))
				goto failed;
		}
		request.address = (s_address *)address;
	}
	else
		request.address = 0;
	status = function_3ced9f(socket, &request);
	if (SUCCEEDED(status))
	{
		*bytes = request.size;
		error = 0;
	}
	else
failed:
		error = RtlNtStatusToDosError(status);
done:
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}

void c_stack::function_3cf400()
{
	if (flags & 0x2000000)
	{
		s_irql irql;
		irql.raise();
		while (sockets.Flink != &sockets)
			function_3cef53((s_socket *)sockets.Flink, 1);
		while (closing_sockets.Flink != &closing_sockets)
			function_3cef53((s_socket *)closing_sockets.Flink, 1);
		irql.lower();
	}
}

s_socket *c_stack::function_3cf450(long stream, long pooled)
{
	dword size = stream ? 0xe8 : 0x60;
	dword tag = stream ? 'aTEN' : '8TEN';
	while (socket_count >= parameters.max_sockets)
	{
		s_socket *oldest = 0;
		for (s_socket *socket = next_socket(0); socket != 0; socket = next_socket(socket))
			if ((socket->flags & _socket_stream) && (socket->flags & 0x1000000) && (oldest == 0 || socket->close_time < oldest->close_time))
				oldest = socket;
		if (oldest == 0)
			break;
		function_3cef53(oldest, 1);
	}
	if (socket_count >= parameters.max_sockets)
		return 0;
	s_socket *socket = (s_socket *)(pooled ? function_3d0233(size, tag) : allocate_zero(size, tag));
	if (socket != 0)
	{
		socket->signature = k_socket_free;
		socket->flags = (stream ? _socket_stream : 0) | (pooled != 0);
		socket->send_size = parameters.send_kilobytes * 1024;
		socket->receive_size = parameters.receive_kilobytes * 1024;
		LINK_INITIALIZE(&socket->received);
		LINK_INITIALIZE(&socket->sending);
		socket->next = socket->previous = socket;
		socket->event.Header.Type = 0;
		socket->event.Header.Size = 4;
		socket->event.Header.SignalState = 0;
		LINK_INITIALIZE(&socket->event.Header.WaitListHead);
		if (stream)
		{
			socket->linger_time = parameters.field_36;
			socket->field_cc = socket->field_bc = 0x200;
			socket->field_b8 = socket->field_b4 = 0xffff;
			socket->linger_on = 0;
			socket->field_84 = 0;
			socket->field_d4 = 0;
			socket->field_dc = socket->field_d8 = parameters.field_38 * 5;
			LINK_INITIALIZE(&socket->field_64);
			socket->timer.initialize(&c_stack::function_3de188);
		}
		socket_count++;
	}
	return socket;
}

long c_stack::function_3cf621(dword handle)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	long status;
	s_irql irql;
	irql.raise();
	if (socket->flags & 0x800000)
	{
		function_3cd81b(socket);
		status = 0;
	}
	else
	{
		socket->clear(0x400000);
		status = function_3cef53(socket, 0);
	}
	irql.lower();
	if (report_error(error_of(status)))
		return -1;
	return 0;
}

long c_stack::function_3cf6b2(dword handle, char *data, dword size, dword flags, s_address *address, long *address_size)
{
	s_buffer buffer;
	buffer.size = size;
	buffer.data = data;
	if (function_3cf0ff(handle, &buffer, 1, &size, &flags, address, address_size, 0, 0) == 0)
		return size;
	return -1;
}

long c_stack::function_3cf6f3(dword handle, char *data, dword size, dword flags, const s_address *address, long address_size)
{
	s_buffer buffer;
	buffer.size = size;
	buffer.data = data;
	if (function_3cf2ed(handle, &buffer, 1, &size, flags, address, address_size, 0, 0) == 0)
		return size;
	return -1;
}

void c_stack::function_3cf733()
{
	s_irql irql;
	irql.raise();
	if (flags & 0x2000000)
	{
		function_3d3236();
		function_3cf400();
	}
	function_3dd052(0x20000000);
	function_3d3725();
	irql.lower();
	function_3d0a14();
}

dword c_stack::function_3cf777(long family, long type, long protocol)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return 0xffffffff;
	}
	dword error;
	if (family != 0 && family != 2)
	{
		error = 0x273f;
		goto failed;
	}
	if (type != 0 && type != 1 && type != 2)
	{
		error = 0x273c;
		goto failed;
	}
	if (protocol != 0 && protocol != 6 && protocol != 0x11 && protocol != 0xfe)
	{
		error = 0x273b;
		goto failed;
	}
	if (type == 0)
		type = protocol == 0x11 || protocol == 0xfe ? 2 : 1;
	if (protocol == 0)
		protocol = type == 2 ? 0x11 : 6;
	if ((type == 1) != (protocol == 6))
	{
		error = 0x273b;
failed:
		SetLastError(error);
		return 0xffffffff;
	}
	s_irql irql;
	irql.raise();
	s_socket *socket = function_3cf450(type == 1, 0);
	if (socket != 0)
	{
		socket->set(0x400000);
		if (protocol == 0xfe)
			socket->set(_socket_raw);
		LINK_INSERT_LAST(&sockets, (LIST_ENTRY *)socket);
		irql.lower();
		return (dword)socket;
	}
	irql.lower();
	SetLastError(k_error_no_buffers);
	return 0xffffffff;
}

HANDLE __stdcall function_3cf8ae()
{
	HANDLE disk;
	ANSI_STRING name;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK status;
	RtlInitAnsiString(&name, "\\Device\\Harddisk0\\partition0");
	attributes.RootDirectory = 0;
	attributes.ObjectName = &name;
	attributes.Attributes = 0x40;
	if (FAILED(NtOpenFile(&disk, 0xc0100000, &attributes, &status, 3, 0x10)))
		disk = (HANDLE)-1;
	return disk;
}

long __stdcall function_3cf8fc(HANDLE disk)
{
	if (disk != (HANDLE)-1)
		NtClose(disk);
	return 1;
}

long __stdcall function_3cf913(long a)
{
	return data_48481c->function_3d36f5(a);
}
