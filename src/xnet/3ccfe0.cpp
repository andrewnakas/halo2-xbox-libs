// Network library: the public entry points (each forwards to the one stack object, or fails when the library is not
// started), start and stop, socket options, bind, select helpers, finishing of waiting requests, address parsing.
// @flags /O1 /Oi
#include "xnet.h"

long c_stack::function_3ccfe0(void *id, void *key)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d0a95(id, key);
}

long c_stack::function_3ccff1(const void *id, const void *key)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d127f(id, key);
}

long c_stack::function_3cd002(const void *id)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d35d5(id);
}

long c_stack::function_3cd013(void *data, dword size)
{
	if (this == 0)
		return k_error_not_started;
	function_3d038e(data, size);
	return 0;
}

long c_stack::function_3cd030(const char *name, void *result)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d18d5(name, result);
}

dword c_stack::function_3cd041(void *address)
{
	if (this == 0)
		return 1;
	return function_3d17c7(address);
}

long c_stack::function_3cd050(void *a)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d6cf8(a);
}

long c_stack::function_3cd061(long a, long b, long c, long d, long e)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d83a7(a, b, c, d, e);
}

long c_stack::function_3cd077(void *a)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d8567(a);
}

long c_stack::function_3cd088(void *settings, dword b)
{
	if (this == 0)
		return k_error_not_started;
	return function_3daaff(settings, b);
}

long c_stack::function_3cd099(void *a)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d96b0(a);
}

long __stdcall function_3cd0aa(void *a, dword b)
{
	return data_48481c->function_3cd088(a, b);
}

long __stdcall function_3cd0b5(void *a)
{
	return data_48481c->function_3cd099(a);
}

long __stdcall function_3cd0c0(void *a, dword b)
{
	return data_48481c->function_3cd013(a, b);
}

long __stdcall function_3cd0cb(void *a, void *b)
{
	return data_48481c->function_3ccfe0(a, b);
}

long __stdcall function_3cd0d6(const void *a, const void *b)
{
	return data_48481c->function_3ccff1(a, b);
}

long __stdcall function_3cd0e1(const void *a)
{
	return data_48481c->function_3cd002(a);
}

long __stdcall function_3cd0ec(long a, long b, long c)
{
	c_stack *stack = data_48481c;
	if (stack == 0)
		return k_error_not_started;
	return stack->function_3d4cf3(a, b, c);
}

long __stdcall function_3cd103(long a, long b, long c, long d)
{
	c_stack *stack = data_48481c;
	if (stack == 0)
		return k_error_not_started;
	return stack->function_3d4ea9(a, b, c, d);
}

long __stdcall function_3cd11a(const char *a, void *b)
{
	return data_48481c->function_3cd030(a, b);
}

long __stdcall function_3cd125(long a, long b, long c)
{
	c_stack *stack = data_48481c;
	if (stack == 0)
		return k_error_not_started;
	return stack->function_3d7084(a, b, c);
}

long __stdcall function_3cd13c(void *a)
{
	return data_48481c->function_3cd050(a);
}

long __stdcall function_3cd147(long a, long b, long c, long d, long e)
{
	return data_48481c->function_3cd061(a, b, c, d, e);
}

long __stdcall function_3cd156(long a, long b, long c, long d, long e, void *f, void *g, long h, long i, dword j, void *k, void *l)
{
	c_stack *stack = data_48481c;
	if (stack == 0)
		return k_error_not_started;
	return stack->function_3d915c(a, b, c, d, e, f, g, h, i, j, k, l);
}

long __stdcall function_3cd172(void *a)
{
	return data_48481c->function_3cd077(a);
}

dword __stdcall function_3cd17d(void *a)
{
	return data_48481c->function_3cd041(a);
}

dword __stdcall function_3cd188(long a, long b, long c)
{
	return data_48481c->function_3cf777(a, b, c);
}

long __stdcall function_3cd193(dword a)
{
	return data_48481c->function_3cf621(a);
}

long __stdcall function_3cd19e(dword a, long b)
{
	return data_48481c->function_3cd893(a, b);
}

long __stdcall function_3cd1a9(dword a, long b, dword *c)
{
	return data_48481c->function_3cd930(a, b, c);
}

long __stdcall function_3cd1b4(dword a, long b, long c, const char *d, long e)
{
	return data_48481c->function_3ce35a(a, b, c, d, e);
}

long __stdcall function_3cd1c3(dword a, long b, long c, char *d, long *e)
{
	return data_48481c->function_3cda55(a, b, c, d, e);
}

long __stdcall function_3cd1d2(dword a, const s_address *b, long c)
{
	return data_48481c->function_3ce595(a, b, c);
}

long __stdcall function_3cd1dd(dword a, const s_address *b, long c)
{
	return data_48481c->function_3ce619(a, b, c);
}

long __stdcall function_3cd1e8(long a, s_fd_set *b, s_fd_set *c, s_fd_set *d, const long *e)
{
	return data_48481c->function_3ce714(a, b, c, d, e);
}

long __stdcall function_3cd1f7(dword a, s_overlapped *b, dword *c, long d, dword *e)
{
	return data_48481c->function_3cea9b(a, b, c, d, e);
}

long __stdcall function_3cd206(dword a)
{
	return data_48481c->function_3ceb6f(a);
}

long __stdcall function_3cd211(dword a, char *b, dword c, dword d)
{
	return data_48481c->function_3cefd1(a, b, c, d);
}

long __stdcall function_3cd21c(dword a, s_buffer *b, dword c, dword *d, dword *e, s_overlapped *f, void *g)
{
	return data_48481c->function_3cf062(a, b, c, d, e, f, g);
}

long __stdcall function_3cd22b(dword a, char *b, dword c, dword d, s_address *e, long *f)
{
	return data_48481c->function_3cf6b2(a, b, c, d, e, f);
}

long __stdcall function_3cd23a(dword a, const char *b, dword c, dword d)
{
	return data_48481c->function_3cf1bd(a, b, c, d);
}

long __stdcall function_3cd245(dword a, s_buffer *b, dword c, dword *d, dword e, s_overlapped *f, void *g)
{
	return data_48481c->function_3cf252(a, b, c, d, e, f, g);
}

long __stdcall function_3cd254(dword a, char *b, dword c, dword d, const s_address *e, long f)
{
	return data_48481c->function_3cf6f3(a, b, c, d, e, f);
}

long __stdcall function_3cd263(dword a, s_buffer *b, dword c, dword *d, dword e, const s_address *f, long g, s_overlapped *h, void *i)
{
	return data_48481c->function_3cf2ed(a, b, c, d, e, f, g, h, i);
}

long c_stack::function_3cd275(void *a)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d3699(a);
}

long c_stack::function_3cd286(void *a)
{
	if (this == 0)
		return k_error_not_started;
	return function_3d3a13(a);
}

long c_stack::function_3cd297(void *a)
{
	if (this == 0)
		return 3;
	return function_3d20b3(a);
}

long c_stack::function_3cd2a6(long, void *data, void *event)
{
	if (this == 0)
		return k_error_not_started;
	long error = k_error_access;
	dword count = 1;
	dword user = client != 0 ? client->network_get_service_address(1) : 0;
	dword users[1];
	users[0] = user;
	if (user != 0)
		error = function_3d915c(0, 0, 0, 0, 1, users, &count, 0x18, 0, 0x80000000, data, event);
	return error;
}

long __stdcall function_3cd316(long a, long b, long c)
{
	c_stack *stack = data_48481c;
	if (stack == 0)
		return k_error_not_started;
	return stack->function_3d4e14(a, b, c);
}

long __stdcall function_3cd32d(long a, long b, long c)
{
	c_stack *stack = data_48481c;
	if (stack == 0)
		return k_error_not_started;
	return stack->function_3d2010(a, b, c);
}

long __stdcall function_3cd344(void *a)
{
	return data_48481c->function_3cd275(a);
}

long __stdcall function_3cd34f(void *a)
{
	return data_48481c->function_3cd286(a);
}

long __stdcall function_3cd35a(void *a)
{
	return data_48481c->function_3cd297(a);
}

long __stdcall function_3cd365(long a, void *b, void *c)
{
	return data_48481c->function_3cd2a6(a, b, c);
}

__forceinline void *c_stack::operator new(unsigned int size)
{
	void *result = ExAllocatePoolWithTag(size, 'DTEN');
	if (result != 0)
		memset(result, 0, size);
	return result;
}

__forceinline c_stack::c_stack() {}

struct s_start                    // what the start of the stack needs
{
	const byte *parameters;
	void *field_4;
	LARGE_INTEGER counter;        // 0x8
	dword random[5];              // 0x10
};

struct s_version                  // 0x190 bytes
{
	word version;
	word highest_version;
	char description[257];        // 0x4
	char status[129];             // 0x105
	word max_sockets;             // 0x186
	word max_datagram;            // 0x188
	char *vendor;                 // 0x18c
};

long __stdcall function_3cd370(c_stack **slot, void *a, const byte *parameters, long winsock, word version, s_version *out)
{
	while (try_lock(&data_484818))
		function_2d6426(0);

	long error = 0;
	c_stack *stack = *slot;
	if (stack == 0)
	{
		stack = new c_stack;
		*slot = stack;
		if (stack == 0)
		{
			error = RtlNtStatusToDosError(NET_ERROR(k_error_no_buffers));
			goto done;
		}
		s_start start;
		s_settings settings;
		start.parameters = parameters;
		start.field_4 = a;
		function_3dcfe2(&start.counter);
		stack->disk = function_3cf8ae();
		function_3cfbdc(&settings);
		memcpy(start.random, settings.random, sizeof(start.random));
		long status = stack->function_3cd7a0(&start);
		if (FAILED(status))
			error = RtlNtStatusToDosError(status);
		if (error == 0)
		{
			memcpy(settings.random, start.random, sizeof(start.random));
			function_3cfb30(&settings);
			if (parameters == 0 || !(parameters[1] & 0x80))
				error = stack->function_3daaff(&settings, 0);
		}
		if (error != 0)
		{
			function_3cf8fc(stack->disk);
			stack->function_3cf733();
			*slot = 0;
			goto done;
		}
		stack->function_3d600e();
	}
	if (winsock)
	{
		stack->winsock_count++;
		out->version = version;
		out->highest_version = 0x202;
		out->vendor = 0;
		out->max_sockets = 0;
		out->max_datagram = 0;
		out->description[0] = 0;
		out->status[0] = 0;
	}
	else
		stack->start_count++;
done:
	data_484818 = 0;
	if (error != 0 && winsock)
	{
		SetLastError(error);
		error = -1;
	}
	return error;
}

long __stdcall function_3cd576(const byte *parameters)
{
	return function_3cd370(&data_48481c, 0, parameters, 0, 0, 0);
}

long __stdcall function_3cd58d(word version, s_version *out)
{
	return function_3cd370(&data_48481c, 0, 0, 1, version, out);
}

long __stdcall function_3cd5a8(c_stack **slot, long winsock)
{
	long error = 0;
	while (try_lock(&data_484818))
		function_2d6426(0);

	c_stack *stack = *slot;
	if (stack == 0 || (winsock && stack->winsock_count == 0) || (!winsock && stack->start_count == 0))
		error = k_error_not_started;
	else
	{
		if (winsock)
		{
			if (--stack->winsock_count == 0)
				stack->function_3cf400();
		}
		else
			stack->start_count--;
		if (stack->winsock_count + stack->start_count == 0)
		{
			function_3cfc76(1, 1);
			function_3cf8fc(stack->disk);
			stack->function_3cf733();
			ExFreePool(stack);
			*slot = 0;
		}
	}
	data_484818 = 0;
	if (error != 0 && winsock)
	{
		SetLastError(error);
		error = -1;
	}
	return error;
}

long __stdcall function_3cd67b()
{
	return function_3cd5a8(&data_48481c, 0);
}

long __stdcall function_3cd688()
{
	return function_3cd5a8(&data_48481c, 1);
}

dword __stdcall function_3cd695(const s_buffer *buffers, dword count)
{
	dword size = 0;
	for (; count != 0; count--)
		size += (buffers++)->size;
	return size;
}

void __stdcall function_3cd6ae(const s_buffer *buffers, dword count, dword offset, char *destination, dword size)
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

dword __stdcall function_3cd718()
{
	return GetLastError();
}

long __stdcall function_3cd71d(dword handle, const s_fd_set *set)
{
	dword count = set->count & 0xffff;
	while (count != 0)
		if (set->sockets[--count] == handle)
			return 1;
	return 0;
}

s_socket *__stdcall function_3cd748(dword handle)
{
	s_socket *socket = (s_socket *)handle;
	dword error;
	if (socket != 0 && handle != 0xffffffff)
	{
		dword was = acquire_signature(&socket->signature);
		if (was == k_socket_free)
			return socket;
		error = was == k_socket_in_use ? 0x2734 : k_error_not_socket;
	}
	else
		error = k_error_not_socket;
	SetLastError(error);
	return 0;
}

long c_stack::function_3cd7a0(void *start)
{
	long status = function_3d0d3c(start);
	if (SUCCEEDED(status))
	{
		function_3dd052(0x2000000);
		LINK_INITIALIZE(&sockets);
		LINK_INITIALIZE(&closing_sockets);
		next_port = 0x400;
		status = 0;
	}
	return status;
}

void s_socket::function_3cd7e7(dword mask, dword bits)
{
	dword old;
	do
	{
		old = flags;
	}
	while (compare_exchange(&flags, (old & mask) | bits, old) != old);
}

void c_stack::function_3cd81b(s_socket *socket)
{
	socket->signature = k_socket_closed;
	if (socket->flags & _socket_pooled)
		function_3d0265(socket);
	else
		ExFreePool(socket);
	socket_count--;
}

void c_stack::function_3cd848(s_packet *packet)
{
	if (--packet->references == 0)
		function_3d03cf(packet);
	else
		packet->release = &c_stack::function_3d03cf;
}

void c_stack::function_3cd863(s_socket *socket)
{
	while (socket->received.Flink != &socket->received)
	{
		LIST_ENTRY *entry = socket->received.Flink;
		LINK_REMOVE(entry);
		function_3d0265(entry);
	}
	socket->received_size = 0;
}

long c_stack::function_3cd893(dword handle, long how)
{
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	long parts;
	switch (how)
	{
	case 0: parts = _socket_receive_closed; break;
	case 1: parts = _socket_send_closed; break;
	default: parts = _socket_receive_closed | _socket_send_closed; break;
	}
	long error, status;
	if (!(socket->flags & _socket_stream))
		status = function_3df28f(socket, parts);
	else
	{
		if (!(socket->flags & _socket_connected))
		{
			error = k_error_not_connected;
			goto done;
		}
		status = function_3de405(socket, parts, 1);
	}
	error = error_of(status);
done:
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}

long c_stack::function_3cd930(dword handle, long command, dword *argument)
{
	long error = 0;
	if (!started())
	{
		SetLastError(k_error_not_started);
		return -1;
	}
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	switch (command)
	{
	default:
		error = k_error_protocol_option;
		break;
	case 0x4004667f:
	{
		dword size;
		s_irql irql;
		irql.raise();
		if (!(socket->flags & _socket_stream))
		{
			if (socket->received.Flink == &socket->received)
				size = 0;
			else
			{
				size = ((s_received *)socket->received.Flink)->size;
				if (size == 0)
					size = 1;
			}
		}
		else
			size = socket->received_size;
		*argument = size;
		irql.lower();
		break;
	}
	case 0x8004667e:
		socket->change(0x40000, *argument ? 0x40000 : 0);
		break;
	}
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}

long c_stack::function_3cd9f9(s_socket *socket, long send_size, long receive_size)
{
	if (send_size > parameters.max_send_kilobytes * 1024)
		send_size = parameters.max_send_kilobytes * 1024;
	else if (send_size <= 0)
		send_size = 1;
	if (receive_size > parameters.max_receive_kilobytes * 1024)
		receive_size = parameters.max_receive_kilobytes * 1024;
	else if (receive_size <= 0)
		receive_size = 0;
	long status = 0;
	socket->send_size = send_size;
	if ((socket->flags & _socket_stream) && socket->state > 1 && receive_size < socket->receive_size)
		status = NET_ERROR(k_error_invalid);
	else
		socket->receive_size = receive_size;
	if (FAILED(status) && send_size == 0)
		return status;
	return status;
}

long c_stack::function_3cda55(dword handle, long level, long option, char *value, long *size)
{
	long error = start_error();
	if (report_error(error))
		return -1;
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	memset(value, 0, *size);
	long result;
	switch (level)
	{
	default:
		error = k_error_invalid;
		goto done;
	case 0xffff:
		switch (option)
		{
		case 0x20:
			if (socket->flags & (_socket_stream | _socket_raw))
				goto unsupported;
			result = (socket->flags >> 17) & 1;
			break;
		case 4:
			result = (socket->flags >> 19) & 1;
			break;
		case 2:
			if (!(socket->flags & _socket_stream))
				goto unsupported;
			result = socket->state == 1;
			goto store;
		case -5:
			result = (socket->flags >> 20) & 1;
			break;
		case ~0x80:
			if (!(socket->flags & _socket_stream))
				goto unsupported;
			result = socket->linger_on == 0;
			break;
		case 0x80:
			if (!(socket->flags & _socket_stream))
				goto unsupported;
			*(dword *)value = socket->linger;
			*size = 4;
			goto done;
		case 0x1008:
			result = (socket->flags & _socket_stream) ? 1 : 2;
			break;
		case 0x1006:
			result = socket->receive_timeout;
			break;
		case 0x1005:
			result = socket->send_timeout;
			break;
		case 0x1002:
			result = socket->receive_size;
			break;
		case 0x1001:
			result = socket->send_size;
			break;
		default:
			goto unsupported;
		}
		break;
	case 6:
		if (!(socket->flags & _socket_stream))
			goto unsupported;
		switch (option)
		{
		default:
unsupported:
			error = k_error_protocol_option;
			goto done;
		case 1:
			result = (socket->flags >> 21) & 1;
			break;
		}
		break;
	}
store:
	if (*size < sizeof(dword))
	{
		*value = (char)result;
		*size = 1;
	}
	else
	{
		*(long *)value = result;
		*size = 4;
	}
done:
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}

long c_stack::function_3cdbe1(s_socket *socket, s_port port)
{
	long attempts;
	long status;
	if (port.value != 0)
		attempts = 0;
	else
		attempts = parameters.max_sockets < 0xe8 ? parameters.max_sockets : 0xe8;
	s_irql irql;
	irql.raise();
	do
	{
		if (attempts-- > 0)
		{
			word free_port = next_port;
			port.value = _byteswap_ushort(free_port);
			next_port = free_port + 1;
			if (next_port > 0x4e7)
				next_port = 0x400;
		}
		s_socket *other;
		for (other = next_socket(0); other != 0; other = next_socket(other))
		{
			if ((other->flags & _socket_bound) && !(socket->flags & _socket_stream) == !(other->flags & _socket_stream) && other->port == port.value
				&& ((other->flags & 0x100000) || (socket->flags & 0x100000) || !(socket->flags & 0x80000)))
				break;
		}
		if (other == 0)
		{
			socket->port = port.value;
			socket->set(_socket_bound);
			status = 0;
			goto done;
		}
	}
	while (attempts > 0);
	status = NET_ERROR(0x2740);
done:
	irql.lower();
	return status;
}

long c_stack::function_3cdcfa(s_fd_set *set, s_select_entry *entries, long count, dword events)
{
	long set_count = set != 0 ? set->count & 0xffff : 0;
	for (long i = 0; i < set_count; i++)
	{
		dword handle = set->sockets[i];
		long n = count + i;
		entries[n].handle = handle;
		entries[n].set = set;
		entries[n].events = events;
		long j;
		for (j = 0; j < n; j++)
			if (entries[j].handle == handle)
				break;
		if (j == n)
		{
			entries[n].all_events = events;
			entries[n].socket = function_3cd748(handle);
			if (entries[n].socket == 0)
				return GetLastError();
		}
		else
		{
			entries[j].all_events |= events;
			entries[n].all_events = 0;
			entries[n].socket = entries[j].socket;
		}
	}
	return 0;
}

dword c_stack::function_3cddd8(s_socket *socket, dword mask, long wait)
{
	dword ready;
	s_irql irql;
	irql.raise();
	if (socket->flags & _socket_stream)
	{
		if (socket->status < 0 && (mask != 0x10000 || !(socket->flags & 0x100)))
		{
			irql.lower();
			return 0x10000;
		}
		long waiting = socket->function_3dd8e5() != 0;
		ready = socket->received_size ? 0x800 : 0;
		ready |= socket->state >= 7 ? 0x8800 : 0;
		if (wait < 0)
			ready |= waiting ? 0x2000 : 0;
		else
			ready |= waiting ? 0x2000 : 0;
		if (socket->flags & _socket_connected)
		{
			if (socket->sending_size < (dword)socket->send_size)
				ready |= 0x1000;
			if ((mask & 0x4000) && !(socket->flags & 0x100))
			{
				ready |= 0x4000;
				if (wait >= 0)
					socket->set(0x100);
			}
		}
	}
	else
		ready = (socket->sending_size < (dword)socket->send_size ? 0x1000 : 0) | (socket->received.Flink != &socket->received ? 0x800 : 0);
	ready &= mask;
	if (ready == 0 && wait != 0)
	{
		socket->change(0x1f800, mask);
		socket->event.Header.SignalState = 0;
	}
	irql.lower();
	return ready;
}

long c_stack::function_3cdedd(s_socket *socket, s_receive_request *request)
{
	s_receive_request *kept;
	if (socket->receive != 0)
		return NET_ERROR(k_error_would_block);
	if (request->event == 0)
		return NET_ERROR(k_error_would_block);
	if (request->event == &socket->event)
		kept = request;
	else
	{
		kept = (s_receive_request *)ExAllocatePoolWithTag(sizeof(s_receive_request), 'cTEN');
		if (kept == 0)
			return NET_ERROR(k_error_no_buffers);
		*kept = *request;
	}
	socket->receive = kept;
	kept->overlapped->bytes = 0;
	kept->overlapped->flags = 0;
	kept->overlapped->request = kept;
	kept->overlapped->status = k_status_pending;
	return k_status_pending;
}

long c_stack::function_3cdf52(s_socket *socket, s_send_request *request)
{
	long status;
	s_irql irql;
	irql.raise();
	if (socket->send != 0)
		status = NET_ERROR(k_error_would_block);
	else if (socket->sending_size < (dword)socket->send_size)
		status = 0;
	else
	{
		dword size = sizeof(s_send_request) + request->buffer_count * sizeof(s_buffer) + (request->address != 0 ? sizeof(s_address) : 0);
		s_send_request *kept = (s_send_request *)ExAllocatePoolWithTag(size, 'dTEN');
		if (kept == 0)
			status = NET_ERROR(k_error_no_buffers);
		else
		{
			socket->send = kept;
			*kept = *request;
			byte *end = (byte *)(kept + 1);
			if (request->address != 0)
			{
				kept->address = (s_address *)end;
				*kept->address = *request->address;
				end = (byte *)(kept->address + 1);
			}
			kept->buffers = (s_buffer *)end;
			memcpy(kept->buffers, request->buffers, request->buffer_count * sizeof(s_buffer));
			kept->overlapped->bytes = 0;
			kept->overlapped->flags = 0;
			kept->overlapped->request = kept;
			kept->overlapped->status = status = k_status_pending;
		}
	}
	irql.lower();
	return status;
}

dword __stdcall function_3ce01e(const byte *text)
{
	dword parts[4];
	dword count = 0;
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
				return 0xffffffff;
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
		return 0xffffffff;
done:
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

dword __stdcall function_3ce17b(dword x)
{
	return _byteswap_ulong(x);
}

word __stdcall function_3ce184(word x)
{
	return _byteswap_ushort(x);
}

long c_stack::function_3ce193(s_socket *socket, dword mask, long timeout)
{
	dword ready = function_3cddd8(socket, mask, 1);
	if (ready & 0x10000)
		goto failed;
	if (ready != 0)
		return 0;
	LARGE_INTEGER time;
	time.QuadPart = (int64)timeout * -10000;
	long status = KeWaitForSingleObject(&socket->event, (KWAIT_REASON)6, 1, 0, timeout != 0 ? &time : 0) != 0 ? NET_ERROR(0x274c) : 0;
	socket->clear(0x1f800);
	if (SUCCEEDED(status))
	{
failed:
		return socket->status;
	}
	return status;
}

void c_stack::function_3ce216(s_socket *socket, void *data, dword status)
{
	s_receive_request *request = (s_receive_request *)data;
	if (request != 0)
	{
		if ((void *)socket->send == request)
			socket->send = 0;
		else if (socket->receive == request)
			socket->receive = 0;
		request->overlapped->status = status;
		KeSetEvent(request->event, 1, 0);
		if (request->event != &socket->event)
		{
			ObfDereferenceObject(request->event);
			ExFreePool(request);
		}
	}
}

void c_stack::function_3ce268(dword address)
{
	if ((flags & 0x2000000) && !(flags & 0x20000000))
	{
		s_socket *socket = next_socket(0);
		while (socket != 0)
		{
			s_socket *following = next_socket(socket);
			if ((socket->flags & _socket_stream) && socket->state > 1 && socket->remote_address.value != 0
				&& (socket->remote_address.value == address || (address == 0 && socket->remote_address.host_or_none())))
				function_3dd914(socket, NET_ERROR(0x2746));
			socket = following;
		}
	}
}

void c_stack::function_3ce2e6(s_socket *socket)
{
	long status = NET_ERROR(0x2777);
	if (FAILED(socket->status))
		status = socket->status;
	function_3ce216(socket, socket->receive, status);
	function_3ce216(socket, socket->send, status);
	function_3cd863(socket);
	while (socket->sending.Flink != &socket->sending)
	{
		LIST_ENTRY *entry = socket->sending.Flink;
		LINK_REMOVE(entry);
		function_3cd848(PACKET_OF_LINK(entry));
	}
	socket->sending_size = 0;
	if (socket->field_4c != 0)
	{
		function_3d0a69(socket->field_4c);
		socket->field_4c = 0;
	}
}

long c_stack::function_3ce35a(dword handle, long level, long option, const char *value, long size)
{
	long error = start_error();
	if (report_error(error))
		return -1;
	s_socket *socket = function_3cd748(handle);
	if (socket == 0)
		return -1;
	long number = size < 4 ? *(const byte *)value : *(const long *)value;
	switch (level)
	{
	case 0xffff:
	{
		s_irql irql;
		irql.raise();
		switch (option)
		{
		case 0x80:
			if (!(socket->flags & _socket_stream))
			{
				irql.lower();
				error = k_error_protocol_option;
				goto bad;
			}
			socket->linger = *(const dword *)value;
			break;
		case 0x20:
			if (socket->flags & (_socket_stream | _socket_raw))
			{
				irql.lower();
				error = k_error_protocol_option;
				goto bad;
			}
			socket->change(0x20000, number ? 0x20000 : 0);
			goto good;
		case 4:
			if ((socket->flags & 0x80000) && number)
			{
				irql.lower();
				error = k_error_invalid;
				goto done;
			}
			socket->change(0x80000, number ? 0x80000 : 0);
			goto good;
		case -5:
			if ((socket->flags & 0x100000) && number)
			{
				irql.lower();
				error = k_error_invalid;
				goto bad;
			}
			socket->change(0x100000, number ? 0x100000 : 0);
			goto good;
		case ~0x80:
			if (!(socket->flags & _socket_stream))
			{
				irql.lower();
				error = k_error_protocol_option;
				goto bad;
			}
			socket->linger_on = number == 0;
			break;
		case 0x1001:
			error = function_3cd9f9(socket, number, socket->receive_size);
			if (FAILED(error))
			{
				irql.lower();
				error = k_error_invalid;
				goto done;
			}
			goto good;
		default:
			irql.lower();
			error = k_error_protocol_option;
			goto bad_default;
		case 0x4001:
			if (socket->flags & _socket_raw)
			{
				irql.lower();
				error = k_error_protocol_option;
				goto bad;
			}
			if (size == 4 && (void *)value == client)
				socket->set(0x2000000);
			break;
		case 0x1006:
			socket->receive_timeout = number;
			break;
		case 0x1005:
			socket->send_timeout = number;
			break;
		case 0x1002:
			error = function_3cd9f9(socket, socket->send_size, number);
			if (FAILED(error))
			{
				irql.lower();
				error = k_error_invalid;
				goto done;
			}
			break;
		}
good:
		irql.lower();
		break;
	}
	default:
		error = k_error_invalid;
		break;
	case 6:
		if (!(socket->flags & _socket_stream))
			goto bad_option;
		switch (option)
		{
		default:
bad_option:
			error = k_error_protocol_option;
			break;
		case 1:
			socket->change(0x200000, number ? 0x200000 : 0);
			break;
		}
		break;
bad_default: ;
bad: ;
	}
done:
	socket->signature = k_socket_free;
	if (report_error(error))
		return -1;
	return 0;
}
