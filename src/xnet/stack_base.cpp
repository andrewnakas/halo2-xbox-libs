// The lowest part of the stack: the program's parameters, the ticks and timers, the stack's own heap, random numbers. Begin with
// base_start, which sets all of them up.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

void __stdcall tick_routine(KDPC *, void *stack, void *, void *);

enum
{
	k_heap_unit = 32,             // sizeof(s_heap_block)
	k_heap_header_size = 8,       // the part of s_heap_block that a used block keeps
	k_heap_start_tag = 0x6654,    // "Tf"
	k_heap_end_tag = 0x6754,      // "Tg"

	k_random_skipped = 256,       // bytes at the start of the RC4 stream, which tell too much about the key
	k_noise_size = 512,           // room for what collect_noise finds
};

// Returns the place in free_blocks of the list for free blocks of this size.
__forceinline dword block_list(word units)
{
	if (units <= k_heap_small_limit)
		return units - 1;
	return k_heap_list_count - 1;
}

// Every member of s_parameters: its value if the program gives 0, then the least and the greatest that it may have. The size is always kept as 0.
extern const s_parameters g_default_parameters;
extern const byte g_lowest_parameters[sizeof(s_parameters)];
extern const byte g_highest_parameters[sizeof(s_parameters)];

extern "C" long __stdcall GetDiskFreeSpaceExA(const char *path, void *available, void *total, void *free);    // src/xapilib/disk.cpp

// Sets up the lowest part: copies the program's parameters within their limits, starts the random numbers, makes the timer of
// the ticks (ticks_start starts it) and the heap. Returns 0, or a status if there is no memory for the heap.
// @retail 0x3d087b
long c_stack::base_start(s_start *start)
{
	set_flags(k_stack_base_started);
	parameters = g_default_parameters;
	if (start->parameters != 0 && (start->parameters->size == k_old_parameters_size || start->parameters->size == sizeof(s_parameters)))
	{
		// 0 stands for the default, everything else is kept within its limits
		const byte *highest = g_highest_parameters;
		const byte *lowest = g_lowest_parameters;
		const byte *standard = (const byte *)&g_default_parameters;
		const byte *in = (const byte *)start->parameters;
		byte *out = (byte *)&parameters;
		for (long i = start->parameters->size - 1; i >= 0; i--)
		{
			if (*in == 0)
				*out = *standard;
			else if (*in < *lowest)
				*out = *lowest;
			else if (*in > *highest)
				*out = *highest;
			else
				*out = *in;
			in++;
			lowest++;
			out++;
			standard++;
			highest++;
		}
	}
	// the random numbers, then the clock and its timer, which does not run yet
	random_start(start);
	LINK_INITIALIZE(&timers);
	KeInitializeDpc(&timer_dpc, tick_routine, this);
	KeInitializeTimerEx(&timer, NotificationTimer);
	time = k_first_time;
	last_tick_milliseconds = KeTickCount;
	set_flags(k_stack_timer_made);

	// the heap, with a list of free blocks for each size up to k_heap_small_limit units and one for all larger ones
	dword size = parameters.heap_pages * PAGE_SIZE;
	s_heap_block *block = (s_heap_block *)ExAllocatePoolWithTag(size, k_heap_tag);
	if (block == 0)
		return NET_ERROR(WSAENOBUFS);
	heap = (byte *)block;
	heap_end = (byte *)block + size;
	set_flags(k_stack_heap_made);
	for (long i = 0; i < k_heap_list_count; i++)
		LINK_INITIALIZE(&free_blocks[i]);

	// a used block at both ends, one free block between them
	block->previous_size = 0;
	block->used = 1;
	block->tag = k_heap_start_tag;
	block->unused = k_heap_unit;
	block->size = 1;
	block++;
	block->tag = 0;
	word units = (word)(size / k_heap_unit - 2);
	block->used = 0;
	block->previous_size = 1;
	block->size = units;
	LINK_INSERT_FIRST(&free_blocks[block_list(units)], &block->link);
	block = block + block->size;
	block->used = 1;
	block->tag = k_heap_end_tag;
	block->unused = k_heap_unit;
	block->previous_size = units;
	block->size = 1;
	return 0;
}

// Stops the timer and frees the heap.
// @retail 0x3d0701
void c_stack::base_stop()
{
	ticks_stop();
	if (flags & k_stack_heap_made)
	{
		if (heap != 0)
			ExFreePool(heap);
		heap = 0;
		heap_end = 0;
	}
	set_flags(k_stack_base_stopped);
}

// Frees the memory for the challenge of the server, if there is any.
// @retail 0x3d0a14
void c_stack::free_challenge()
{
	if (challenge != 0)
		LocalFree(challenge);
}

// Starts the ticks, one every 200 ms.
// @retail 0x3d06a3
void c_stack::ticks_start()
{
	LARGE_INTEGER due;
	due.QuadPart = MILLISECONDS_FROM_NOW(k_tick_milliseconds);
	KeSetTimerEx(&timer, due, k_tick_milliseconds, &timer_dpc);
}

// Stops the periodic ticks, cancels the timer and removes its queued callback if present.
// @retail 0x3d06c9
void c_stack::ticks_stop()
{
	if (!(flags & k_stack_ticks_stopped))
	{
		if (flags & k_stack_timer_made)
		{
			KeCancelTimer(&timer);
			KeRemoveQueueDpc(&timer_dpc);
		}
		set_flags(k_stack_ticks_stopped);
	}
}

// Passes a tick on to the stack. The kernel calls this (a deferred procedure call) each time its timer is due.
// @retail 0x3d086f
void __stdcall tick_routine(KDPC *, void *stack, void *, void *)
{
	((c_stack *)stack)->tick();
}

// Does the work of a tick, every 200 ms: calls the timers that are due, then the parts that have something to do in every tick.
// @retail 0x3d0645
void c_stack::tick()
{
	last_tick_milliseconds = KeTickCount;
	dword now = ++time;
	s_timer *timer;
	while ((timer = (s_timer *)timers.Flink) != (s_timer *)&timers)
	{
		if (now < timer->time)
			break;
		LINK_TAKE_OUT((LIST_ENTRY *)timer);
		timer->time = k_never;
		(this->*timer->callback)(timer);
	}
	chip_tick();
	channels_scan();
	ppp_tick();
}

// Sets a timer to a time of the stack's clock (c_stack::time, in ticks), or stops it with k_never. The list stays sorted by time.
// @retail 0x3cfefc
void c_stack::timer_set(s_timer *timer, dword time)
{
	if (timer->next != 0)
		LINK_TAKE_OUT((LIST_ENTRY *)timer);
	timer->time = time;
	if (time < k_never)
	{
		s_timer *first = (s_timer *)timers.Flink;
		if (first != (s_timer *)&timers && time > first->time)
		{
			s_timer *before = (s_timer *)timers.Blink;
			while (time < before->time)
				before = before->previous;
			LINK_INSERT_AFTER((LIST_ENTRY *)before, (LIST_ENTRY *)timer);
		}
		else
			LINK_INSERT_FIRST(&timers, (LIST_ENTRY *)timer);
	}
}

// Lets a timer go off after `delay` ticks, unless it is set to an earlier time already. Returns the time at which the delay ends,
// in either case.
// @retail 0x3cff61
dword c_stack::timer_set_before(s_timer *timer, dword delay)
{
	dword due = time + delay;
	if (due < timer->time)
		timer_set(timer, due);
	return due;
}

// Takes a block from the stack's own heap, which is cut into units of 32 bytes (s_heap_block). Of `tag`, a name for the memory,
// only the upper half is kept. Returns 0 if there is no room.
// @retail 0x3d0130
void *c_stack::heap_allocate(dword size, dword tag)
{
	void *result;
	s_heap_block *block;
	s_irql irql;
	dword asked = size;
	// in units from here on. Worded for the compiler: a variable of its own for the units gives other code
	size = (size + k_heap_header_size + k_heap_unit - 1) / k_heap_unit;
	irql.raise();
	// a free block that is large enough
	if (size <= k_heap_small_limit)
	{
		for (dword i = size - 1; i <= k_heap_list_count - 1; i++)    // the first list that has a block
			if (free_blocks[i].Flink != &free_blocks[i])
			{
				block = BLOCK_OF_LINK(free_blocks[i].Flink);
				goto found;
			}
	}
	else
	{
		for (LIST_ENTRY *entry = free_blocks[k_heap_list_count - 1].Flink; entry != &free_blocks[k_heap_list_count - 1]; entry = entry->Flink)
		{
			block = BLOCK_OF_LINK(entry);
			if ((word)size <= block->size)
				goto found;
		}
	}
	result = 0;
	goto done;
found:
	LINK_REMOVE(&block->link);
	if (block->size > size)       // what is left becomes a free block of its own
	{
		s_heap_block *rest = block + (word)size;
		dword left = block->size - size;
		block->size = (word)size;
		rest->size = (word)left;
		rest->previous_size = (word)size;
		rest->tag = block->tag;
		rest->used = 0;
		LINK_INSERT_FIRST(&free_blocks[block_list((word)left)], &rest->link);
		rest[rest->size].previous_size = (word)left;
	}
	block->used = 1;
	block->tag = (word)(tag >> 16);
	block->unused = (byte)(size * k_heap_unit - asked);
	result = &block->link;
done:
	irql.lower();
	return result;
}

// Takes a block as heap_allocate, and fills it with zeros. Returns 0 if there is no room.
// @retail 0x3d0233
void *c_stack::heap_allocate_zero(dword size, dword tag)
{
	void *result = heap_allocate(size, tag);
	if (result != 0)
		memset(result, 0, size);
	return result;
}

// Gives a block back and joins it with free neighbors; does nothing for 0.
// @retail 0x3d0265
void c_stack::heap_free(void *data)
{
	if (data == 0)
		return;
	s_heap_block *block = BLOCK_OF_LINK(data);
	s_irql irql;
	irql.raise();
	word units = block->size;
	s_heap_block *previous = block - block->previous_size;
	block->used = 0;
	if (!previous->used)
	{
		LINK_REMOVE(&previous->link);
		previous->size += units;
		block = previous;
	}
	s_heap_block *next = block + block->size;
	if (!next->used)
	{
		LINK_REMOVE(&next->link);
		block->size += next->size;
	}
	if (block->size != units)
		block[block->size].previous_size = block->size;
	LINK_INSERT_FIRST(&free_blocks[block_list(block->size)], &block->link);
	irql.lower();
}

// Adds bytes if there is room for all of them, else none.
// @retail 0x3dd023
void s_noise::add(const void *from, dword size)
{
	if (left >= size)
	{
		memcpy(data, from, size);
		data += size;
		left -= size;
	}
}

// Reads the kernel's performance counter.
// @retail 0x3dcfe2
void __stdcall read_performance_counter(LARGE_INTEGER *counter)
{
	counter->QuadPart = KeQueryPerformanceCounter();
}

// Collects bytes that differ from console to console and from start to start: clocks, use of memory and disk, settings, names of
// the disk. Returns how many.
// @retail 0x3dd082
dword __stdcall collect_noise(void *buffer, dword size)
{
	LARGE_INTEGER counter;
	counter.QuadPart = 0;
	s_noise noise;
	noise.data = (byte *)buffer;
	noise.left = size;
	dword value = KeTickCount;
	noise.add(&value, sizeof(value));
	LARGE_INTEGER system_time;
	KeQuerySystemTime(&system_time);
	noise.add(&system_time, sizeof(system_time));
	read_performance_counter(&counter);
	value = counter.LowPart ^ counter.HighPart;
	noise.add(&value, sizeof(value));
	MM_STATISTICS statistics;
	MmQueryStatistics(&statistics);
	value = statistics.AvailablePages;
	noise.add(&value, sizeof(word));    // the low half, as in the next one
	value = statistics.PoolPagesCommitted;
	noise.add(&value, sizeof(word));
	byte part = (byte)((word)statistics.VirtualMemoryBytesReserved >> 8);
	noise.add(&part, sizeof(part));
	ULARGE_INTEGER available, total, free;
	if (GetDiskFreeSpaceExA("T:", &available, &total, &free))
	{
		noise.add(&available, sizeof(available));
		noise.add(&free, sizeof(free));
	}
	dword type, settings_size;
	byte settings[k_console_settings_size];
	if (ExQueryNonVolatileSetting_2d6f9c(XC_MAX_ALL, &type, settings, sizeof(settings), &settings_size) >= 0)    // all of them
		noise.add(settings, settings_size);
	noise.add(HalDiskModelNumber.Buffer, HalDiskModelNumber.Length);
	noise.add(HalDiskSerialNumber.Buffer, HalDiskSerialNumber.Length);
	return size - noise.left;
}

// Starts the random numbers: a stream of the cipher RC4 whose key is a digest of the bytes that the last start has saved, of the
// clock and of new noise. The first 256 bytes of the stream are thrown away. `start->random` gets new bytes, which the caller
// saves for the next start.
// @retail 0x3d031b
void c_stack::random_start(s_start *start)
{
	byte noise[k_noise_size];
	byte digest[k_digest_size];
	dword size = collect_noise(noise, sizeof(noise));
	sha1_digest(start->random, sizeof(start->random), &start->counter, sizeof(start->counter), noise, size, digest, sizeof(digest));
	XcRC4Key_36d1ee(random_state, sizeof(digest), digest);
	XcRC4Crypt_36d1e8(random_state, k_random_skipped, noise);
	XcRC4Crypt_36d1e8(random_state, sizeof(start->random), start->random);
}

// Fills a buffer with random bytes: the next ones of the RC4 stream, combined with those that are in the buffer (exclusive or).
// @retail 0x3d038e
void c_stack::random_bytes(void *data, dword size)
{
	s_irql irql;
	irql.raise();
	XcRC4Crypt_36d1e8(random_state, size, data);
	irql.lower();
}

// Returns a 32-bit number filled by random_bytes.
// @retail 0x3d03bb
dword c_stack::random_dword()
{
	dword result;
	random_bytes(&result, sizeof(result));
	return result;
}

// Turns a difference of the performance counter into microseconds.
// @retail 0x3dcff4
dword __stdcall counter_to_microseconds(const int64 *difference)
{
	int64 frequency = KeQueryPerformanceFrequency();
	return (dword)(*difference * k_second_microseconds / frequency);
}
