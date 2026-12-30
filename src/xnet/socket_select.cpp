// The call `select`, and waiting for the events of a single socket (socket_wait). Begin with call_select; both ask
// socket_get_events what a socket is ready for.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

enum { k_few_events = 3 };        // for this many events call_select has wait blocks of its own; for more it takes memory from the kernel

// `wait` of socket_get_events: whether the socket's KEVENT is to be set when one of the events comes, and whether the end of a connect
// (k_event_connected), which the program is told only once, counts as told now.
enum
{
	k_wait_with_others = -1,      // is to be set; not told yet: select asks once more at its end
	k_report = 0,                 // is not to be set; counts as told
	k_wait_alone = 1,             // is to be set; counts as told
};

// Returns how many sockets are in a set. Only the low half of the number is looked at.
__forceinline dword size_of_set(const s_fd_set *set)
{
	return set != 0 ? set->count & 0xffff : 0;
}

// Returns true if the socket is in the set.
// @retail 0x3cd71d
extern "C" long __stdcall __WSAFDIsSet(dword handle, const s_fd_set *set)
{
	dword count = set->count & 0xffff;    // as size_of_set
	while (count != 0)
		if (set->sockets[--count] == handle)
			return 1;
	return 0;
}

// Waits for the sockets in the list of `select`, unless one of them has an event already. `events` has room for a pointer for each entry.
// For more than k_few_events `blocks` gets new memory, which the caller has to free. `time`: the kernel's time to wait, or 0 for no limit.
// Returns 0, also when the time has run out, or an error of Windows Sockets.
__forceinline long wait_for_sockets(c_stack *stack, s_select_entry *entries, long count, KEVENT **events, KWAIT_BLOCK **blocks, LARGE_INTEGER *time)
{
	long event_count = 0;
	long i;
	for (i = 0; i < count; i++)
	{
		s_socket *socket = entries[i].socket;
		if (entries[i].all_events != 0)
		{
			if (stack->socket_get_events(socket, entries[i].all_events, k_wait_with_others) != 0)
				break;
			events[event_count++] = &socket->event;
		}
	}
	if (i == count)
	{
		if (event_count > k_few_events)
		{
			*blocks = (KWAIT_BLOCK *)allocate_zero(event_count * sizeof(KWAIT_BLOCK), k_select_tag);
			if (*blocks == 0)
				return WSAENOBUFS;
		}
		NTSTATUS status = KeWaitForMultipleObjects(event_count, (void **)events, WaitAny, UserRequest, UserMode, 0, time, *blocks);
		if ((status < 0 || status >= event_count) && status != STATUS_TIMEOUT)
			return WSAEFAULT;
	}
	return 0;
}

// Fills the sets of `select` again, which are empty now, with the sockets that have an event, each once in a set. `result` gets how many
// entries of the list had one.
__forceinline void collect_ready(c_stack *stack, s_select_entry *entries, long count, long &result)
{
	result = 0;
	for (long i = 0; i < count; i++)
	{
		if (stack->socket_get_events(entries[i].socket, entries[i].events, k_report) != 0)
		{
			dword j;
			for (j = 0; j < entries[i].set->count; j++)
				if (entries[i].set->sockets[j] == entries[i].handle)
					break;
			if (j == entries[i].set->count && entries[i].set->count < FD_SETSIZE)
			{
				entries[i].set->sockets[j] = entries[i].handle;
				entries[i].set->count++;
			}
			result++;
		}
	}
}

// Waits until a socket of the three sets has an event. `timeout`: seconds and microseconds; two zeros only look, a null pointer
// waits without a limit. The sets then hold only the sockets with events, each once. What the caller gives for `count` does not
// matter. Returns how many entries of the sets had an event (0 if the time has run out), or SOCKET_ERROR. A socket that stands twice
// in one set, or in two sets, counts twice.
// @retail 0x3ce714
long c_stack::call_select(long count, s_fd_set *read, s_fd_set *write, s_fd_set *except, const long *timeout)
{
	KWAIT_BLOCK few_blocks[k_few_events];
	long result = 0;
	KWAIT_BLOCK *blocks = few_blocks;
	if (!check_started(this))
		return SOCKET_ERROR;
	// the list has the sockets for reading first, then those for writing, then those for errors
	long read_count = size_of_set(read);
	long write_end = read_count + size_of_set(write);
	count = write_end + size_of_set(except);
	if (count == 0)
	{
		SetLastError(WSAEINVAL);
		return SOCKET_ERROR;
	}
	// a list of a single entry needs no memory from the kernel; a socket in two sets has two entries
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
		entries = (s_select_entry *)allocate_zero(count * sizeof(s_select_entry), k_select_tag);
		events = (KEVENT **)ExAllocatePoolWithTag(count * sizeof(KEVENT *), k_select_tag);
		if (entries == 0 || events == 0)
		{
			count = 0;
			error = WSAENOBUFS;
			goto done;
		}
	}
	error = select_add_set(read, entries, 0, k_event_readable | k_event_child | k_event_finished | k_event_failed);
	if (error != 0)
		goto done;
	error = select_add_set(write, entries, read_count, k_event_writable | k_event_connected);
	if (error != 0)
		goto done;
	error = select_add_set(except, entries, write_end, k_event_failed);
	if (error != 0)
		goto done;

	// the kernel's time: relative, in units of 100 ns
	LARGE_INTEGER time;
	LARGE_INTEGER *time_pointer;
	if (timeout != 0)
	{
		time_pointer = &time;
		time.QuadPart = ((int64)timeout[0] * -k_second_microseconds - timeout[1]) * 10;
	}
	else
		time_pointer = 0;
	// waits, unless an event is there already
	if (time_pointer == 0 || time.QuadPart != 0)
	{
		error = wait_for_sockets(this, entries, count, events, &blocks, time_pointer);
		if (error != 0)
			goto done;
	}
	// fills the sets again
	if (read != 0)
		read->count = 0;
	if (write != 0)
		write->count = 0;
	if (except != 0)
		except->count = 0;
	collect_ready(this, entries, count, result);
	error = 0;
done:
	// lets go of the sockets; those that were not acquired yet are 0
	{
		for (long i = 0; i < count; i++)
		{
			s_socket *socket = entries[i].socket;
			if (socket != 0 && entries[i].all_events != 0)
			{
				socket->clear(k_events);
				socket->signature = k_signature_free;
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
		return SOCKET_ERROR;
	return result;
}

// Adds the sockets of a set to the list of `select`, from place `count` on. A socket that is in several sets has an entry for
// each, with the events of that set. Only the first of these entries acquires it and collects the events of all of them in
// `all_events`: with this one `select` waits. Returns 0 or an error, if one is no socket or in use.
// @retail 0x3cdcfa
long c_stack::select_add_set(s_fd_set *set, s_select_entry *entries, long count, dword events)
{
	long set_count = size_of_set(set);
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
			entries[n].socket = acquire_socket(handle);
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

// Returns which of the events in `mask` hold now. If none does, `wait` (k_wait_... or k_report) says whether the socket's KEVENT is
// to be set when one comes. That a stream is connected (k_event_connected) is reported only once: k_report and k_wait_alone note it
// as reported (k_socket_connect_reported). A broken stream gives k_event_failed even if that is not in `mask`. There is one exception: if
// `mask` is k_event_failed alone and k_socket_connect_reported is set, the result is 0. A report of the failure does not set that flag.
// @retail 0x3cddd8
dword c_stack::socket_get_events(s_socket *socket, dword mask, long wait)
{
	dword ready;
	s_irql irql;
	irql.raise();
	if (socket->flags & k_socket_stream)
	{
		if (socket->status < 0 && (mask != k_event_failed || !(socket->flags & k_socket_connect_reported)))
		{
			irql.lower();
			return k_event_failed;
		}
		long waiting = socket->first_connected_child() != 0;
		ready = socket->received_size ? k_event_readable : 0;
		ready |= socket->state >= k_state_closing ? k_event_finished | k_event_readable : 0;
		// both arms are equal: only this keeps the order in which the bits are put together (docs/STEERED.md)
		if (wait < 0)
			ready |= waiting ? k_event_child : 0;
		else
			ready |= waiting ? k_event_child : 0;
		if (socket->flags & k_socket_connected)
		{
			if (socket->sending_size < (dword)socket->send_size)
				ready |= k_event_writable;
			if ((mask & k_event_connected) && !(socket->flags & k_socket_connect_reported))
			{
				ready |= k_event_connected;
				if (wait >= 0)
					socket->set(k_socket_connect_reported);
			}
		}
	}
	else
		ready = (socket->sending_size < (dword)socket->send_size ? k_event_writable : 0) | (socket->received.Flink != &socket->received ? k_event_readable : 0);
	ready &= mask;
	if (ready == 0 && wait != 0)
	{
		socket->change(k_events, mask);
		socket->event.Header.SignalState = 0;
	}
	irql.lower();
	return ready;
}

// Waits until one of the events in `mask` holds, at most `timeout` milliseconds (0 = no limit). Returns 0, WSAETIMEDOUT as a
// status, or the status with which the stream was broken.
// @retail 0x3ce193
long c_stack::socket_wait(s_socket *socket, dword mask, long timeout)
{
	dword ready = socket_get_events(socket, mask, k_wait_alone);
	if (ready & k_event_failed)
		goto done;
	if (ready != 0)
		return 0;
	long status;
	status = wait_for_event(&socket->event, timeout) != 0 ? NET_ERROR(WSAETIMEDOUT) : 0;
	socket->clear(k_events);
	if (SUCCEEDED(status))
		goto done;
	return status;
done:
	return socket->status;
}
