// Heap library: the lock for many readers or one writer. A claim that succeeds at once stands in the header
// (c_sharelock::claim_shared, claim_exclusive); here is what happens if it does not: wait_shared and wait_exclusive, where the
// thread sleeps on a semaphore, one for readers and one for writers, and wake, which the thread that gives the lock back calls.
// @flags /O2 /GX
#include "other_lib.h"

extern "C"
{
	int __stdcall CloseHandle(void *);
	void *__stdcall CreateSemaphoreA(void *attributes, long count, long maximum, const char *name);
	int __stdcall ReleaseSemaphore(void *semaphore, long count, long *previous);
	dword __stdcall WaitForSingleObject(void *object, dword timeout);
}
void __stdcall Sleep(dword milliseconds);

long g_heap_sharelock_semaphore_makers;

// Free. Limits that make no sense are reported; there may be 0x100 readers at most.
// @symbol ??0c_sharelock@@QAE@JJ@Z 0x32fea0
c_sharelock::c_sharelock(long spins, long shared)
{
	exclusive = 0;
	total = 0;
	shared_waiting = 0;
	shared_semaphore = 0;
	exclusive_semaphore = 0;
	exclusive_waiting = 0;
	if (spins > 0)
		maximum_spins = spins;
	else
		report_failure("Maximum spins invalid in constructor for SHARELOCK", true);
	if (shared > 0 && shared <= k_usual_waiting)
		maximum_shared = shared;
	else
		report_failure("Maximum share invalid in constructor for SHARELOCK", true);
}

// Makes a semaphore, if there is none. One thread at a time does so, for all locks; the others look again each millisecond.
// False if the kernel has none.
// @retail 0x32ff50
bool c_sharelock::create_semaphore(void **semaphore)
{
	while (*semaphore == 0)
	{
		if (atomic_increment(&g_heap_sharelock_semaphore_makers) == 1 && *semaphore == 0)
		{
			*semaphore = CreateSemaphoreA(0, 0, k_usual_waiting, 0);
			atomic_decrement(&g_heap_sharelock_semaphore_makers);
			return *semaphore != 0 ? true : false;
		}
		atomic_decrement(&g_heap_sharelock_semaphore_makers);
		Sleep(1);
	}
	return true;
}

// Wakes one thread that waits for writing, or, if there is none, one that waits for reading. A failure is reported.
// @retail 0x32ffd0
void c_sharelock::wake()
{
	long writers = atomic_exchange(&exclusive_waiting, 0);
	if (writers > 0)
	{
		if (writers > 1)
		{
			atomic_add(&exclusive_waiting, writers - 1);
			writers = 1;
		}
		if (!ReleaseSemaphore(exclusive_semaphore, writers, 0))
			report_failure("Priority wakeup failed in WakeAllSleepers()", true);
	}
	else
	{
		long readers = atomic_exchange(&shared_waiting, 0);
		if (readers > 0)
		{
			if (readers > 1)
			{
				atomic_add(&shared_waiting, readers - 1);
				readers = 1;
			}
			if (!ReleaseSemaphore(shared_semaphore, readers, 0))
				report_failure("Normal wakeup failed in WakeAllSleepers()", true);
		}
		else if (readers < 0)
			atomic_add(&shared_waiting, readers);
		if (writers < 0)
			atomic_add(&exclusive_waiting, writers);
	}
}

// Closes both semaphores, if there are any. A failure is reported.
// @symbol ??1c_sharelock@@QAE@XZ 0x3300d0
c_sharelock::~c_sharelock()
{
	if (exclusive_semaphore != 0 && !CloseHandle(exclusive_semaphore))
		report_failure("Close semaphore in destructor for SHARELOCK", true);
	if (shared_semaphore != 0 && !CloseHandle(shared_semaphore))
		report_failure("Close semaphore in destructor for SHARELOCK", true);
}

// Sleeps until wake, unless the lock has become free. False if that takes `timeout` milliseconds; then the thread stays counted
// in `waiting`, as in the original.
inline bool c_sharelock::sleep(volatile long *waiting, void **semaphore, long timeout)
{
	if (*semaphore != 0 || create_semaphore(semaphore))
	{
		atomic_increment(waiting);
		if (total > 0)
		{
			if (WaitForSingleObject(*semaphore, timeout) != 0)
				return false;
		}
		else
			atomic_decrement(waiting);
	}
	return true;
}

// Waits until the caller, who is counted in both numbers, has the lock alone. Its counts are taken back before each sleep.
// False if a sleep takes `timeout` milliseconds, or at once if that is 0; then the lock is not claimed.
// @retail 0x330160
bool c_sharelock::wait_exclusive(long timeout)
{
	while (total != 1)
	{
		atomic_decrement(&total);
		if (timeout == 0)
		{
			atomic_decrement(&exclusive);
			return false;
		}
		atomic_decrement(&exclusive);
		if (!sleep(&exclusive_waiting, &exclusive_semaphore, timeout))
			return false;
		atomic_increment(&exclusive);
		atomic_increment(&total);
	}
	return true;
}

// Waits until nobody writes or wants to, and there are no more than maximum_shared readers. The caller is counted in `total`,
// which is taken back before each sleep. False as in wait_exclusive.
// @retail 0x330260
bool c_sharelock::wait_shared(long timeout)
{
	while (exclusive > 0 || total > maximum_shared)
	{
		atomic_decrement(&total);
		if (timeout == 0)
			return false;
		if (!sleep(&shared_waiting, &shared_semaphore, timeout))
			return false;
		atomic_increment(&total);
	}
	return true;
}
