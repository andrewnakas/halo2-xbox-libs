// Start and stop of the whole stack. Begin with start_stack and stop_stack. Each part starts the one below it; the lowest is in
// stack_base.cpp.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

// The stack starts as zeros: the constructor sets nothing.
__forceinline void *c_stack::operator new(unsigned int size)
{
	return allocate_zero(size, 'DTEN');
}

__forceinline c_stack::c_stack() {}

struct s_version                  // 0x190 bytes: what WSAStartup tells about the library (WSADATA)
{
	word version;
	word highest_version;
	char description[257];        // 0x4
	char status[129];             // 0x105
	word max_sockets;             // 0x186
	word max_datagram;            // 0x188
	char *vendor;                 // 0x18c
};
CHECK_SIZE(s_version, 0x190);

// waits until nobody else starts or stops the stack
__forceinline void lock_stack()
{
	while (try_lock(&g_stack_lock))
		Sleep(0);
}

// Lets others start and stop the stack, and gives the result of the call: `error` as it is for the network; for the sockets the
// thread gets the error, and the result is SOCKET_ERROR.
__forceinline long unlock_stack(long &error, long sockets)
{
	g_stack_lock = 0;
	if (error != 0 && sockets)
	{
		SetLastError(error);
		error = SOCKET_ERROR;
	}
	return error;
}

// Makes the stack if nobody uses it yet, and counts one more user: of the sockets, or else of the network. A new stack begins to
// look for an address with the settings on the disk, unless k_parameters_no_settings forbids that. Returns 0 or an error, see
// unlock_stack; if something fails, all that was started is stopped again.
// @retail 0x3cd370
long __stdcall start_stack(c_stack **stack_pointer, void *unused, const s_parameters *parameters, long sockets, word version, s_version *out)
{
	lock_stack();

	long error = 0;
	c_stack *stack = *stack_pointer;
	if (stack == 0)
	{
		stack = new c_stack;
		*stack_pointer = stack;
		if (stack == 0)
		{
			error = RtlNtStatusToDosError(NET_ERROR(WSAENOBUFS));
			goto done;
		}
		s_start start;
		s_settings settings;
		start.parameters = parameters;
		start.field_4 = unused;
		read_performance_counter(&start.counter);
		stack->disk = open_settings_disk();
		load_settings(&settings);
		memcpy(start.random, settings.random, sizeof(start.random));
		long status = stack->start(&start);
		if (FAILED(status))
			error = RtlNtStatusToDosError(status);
		if (error == 0)
		{
			memcpy(settings.random, start.random, sizeof(start.random));
			save_settings(&settings);
			if (parameters == 0 || !(parameters->flags & k_parameters_no_settings))
				error = stack->configure(&settings, 0);
		}
		if (error != 0)
		{
			close_settings_disk(stack->disk);
			stack->stop();
			*stack_pointer = 0;   // its memory is not freed; so it is in retail
			goto done;
		}
		stack->run();
	}
	if (sockets)
	{
		stack->socket_user_count++;
		out->version = version;
		out->highest_version = 0x202;    // 2.2
		out->vendor = 0;
		out->max_sockets = 0;
		out->max_datagram = 0;
		out->description[0] = 0;
		out->status[0] = 0;
	}
	else
		stack->network_user_count++;
done:
	return unlock_stack(error, sockets);
}

// Counts one user less: of the sockets, or else of the network. The last user of the sockets closes all of them; the last user of
// all saves the connection, stops all parts and frees the stack. Returns 0, or an error if there is no such user, see
// unlock_stack.
// @retail 0x3cd5a8
long __stdcall stop_stack(c_stack **stack_pointer, long sockets)
{
	long error = 0;
	lock_stack();

	c_stack *stack = *stack_pointer;
	if (stack == 0 || (sockets && stack->socket_user_count == 0) || (!sockets && stack->network_user_count == 0))
		error = WSANOTINITIALISED;
	else
	{
		if (sockets)
		{
			if (--stack->socket_user_count == 0)
				stack->sockets_close_all();
		}
		else
			stack->network_user_count--;
		if (stack->socket_user_count + stack->network_user_count == 0)
		{
			save_connection(1, 1);
			close_settings_disk(stack->disk);
			stack->stop();
			ExFreePool(stack);
			*stack_pointer = 0;
		}
	}
	return unlock_stack(error, sockets);
}

// Starts the network for a program, and the stack if nobody uses it yet; `parameters` may be 0 for the defaults. Returns 0 or an
// error.
// @retail 0x3cd576
long __stdcall network_start(const s_parameters *parameters)
{
	return start_stack(&g_network_stack, 0, parameters, 0, 0, 0);
}

// Ends what network_start has begun; the last user stops the stack. Returns 0 or an error.
// @retail 0x3cd67b
long __stdcall network_stop()
{
	return stop_stack(&g_network_stack, 0);
}

// Starts the sockets for a program, and the stack if nobody uses it yet. Returns 0 or SOCKET_ERROR.
// @retail 0x3cd58d
long __stdcall WSAStartup(word version, s_version *out)
{
	return start_stack(&g_network_stack, 0, 0, 1, version, out);
}

// Ends what WSAStartup has begun; the last user stops the stack. Returns 0 or SOCKET_ERROR.
// @retail 0x3cd688
long __stdcall WSACleanup()
{
	return stop_stack(&g_network_stack, 1);
}

// Starts all parts of the stack, the lowest first: each start function begins with that of the part below it. Returns a status,
// see NET_ERROR; after a failure stop() takes back what was done.
// @retail 0x3cd7a0
long c_stack::start(s_start *start)
{
	long status = security_start(start);
	if (SUCCEEDED(status))
	{
		set_flags(k_stack_sockets_started);
		LINK_INITIALIZE(&sockets);
		LINK_INITIALIZE(&closing_sockets);
		next_port = k_first_free_port;
		status = 0;
	}
	return status;
}

// Closes all sockets and stops all parts of the stack.
// @retail 0x3cf733
void c_stack::stop()
{
	s_irql irql;
	irql.raise();
	if (flags & k_stack_sockets_started)
	{
		disconnect();
		sockets_close_all();
	}
	set_flags(k_stack_sockets_stopped);
	security_stop();
	irql.lower();
	free_challenge();
}

// Tells the other sides that this console goes away, gives these packets up to half a second to leave (chip_flush), then forgets
// the address and stops the output.
// @retail 0x3d3236
void c_stack::disconnect()
{
	if ((flags & k_stack_security_started) && !(flags & k_stack_disconnected))
	{
		channels_close(0);
		ppp_end_session(0, 0, 0);
		output_run();
		chip_flush();
		address_reset();
		set_flags(k_stack_disconnected);
	}
	output_halt();
}

// Lets the ticks begin and the packets in, once everything is started.
// @retail 0x3d600e
void c_stack::run()
{
	ticks_start();
	if (driver != 0)
		driver->run(&adapter);
	else
		set_flags(k_stack_receiving);
}

// Sets bits of the stack's flags in one step.
// @retail 0x3dd052
void c_stack::set_flags(dword bits)
{
	dword old;
	do
	{
		old = flags;
	}
	while (compare_exchange(&flags, old | bits, old) != old);
}

// Keeps the ticks and all other work of the stack away: raises the interrupt level to dispatch level, or, if `raise` is 0, lowers
// it to PASSIVE_LEVEL. The level before is not kept, so the caller has to come with PASSIVE_LEVEL; s_irql keeps it.
// @retail 0x3d0d22
void c_stack::hold(long raise)
{
	if (raise)
		KeRaiseIrqlToDpcLevel();
	else
		KfLowerIrql(PASSIVE_LEVEL);
}
