// A critical section, the lock of Win32, that is free from the start of the program: nobody has to call RtlInitializeCriticalSection for it.
//   RTL_CRITICAL_SECTION g_lock = FREE_CRITICAL_SECTION(g_lock);
// The first part is an event of the kernel, on which threads wait: its kind (1 = it lets one thread through at a time), its size in LONGs, and
// the empty list of those that wait. The number after it counts the threads that have or want the lock, from -1 on.
#pragma once

#define FREE_CRITICAL_SECTION(name) \
	{ \
		{ { 1, 0, sizeof(KEVENT) / sizeof(LONG), 0, 0, { &(name).Synchronization.Event.WaitListHead, &(name).Synchronization.Event.WaitListHead } } }, \
		-1, 0, 0 \
	}
