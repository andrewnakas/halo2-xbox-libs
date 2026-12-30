// Heap library: the lock for many readers or one writer. The functions that claim it are in the header (c_sharelock::claim_shared,
// claim_exclusive). If they do not get the lock at once they call wait_shared or wait_exclusive, which are here: the thread sleeps on a
// semaphore, one for readers and one for writers. The thread that releases the lock calls wake.
// @flags /O2 /GX
#include "other_lib.h"

long g_heap_sharelock_semaphore_makers;

// Makes a lock that no thread has. Reports a failure if `spins` is not above 0, or if `shared` is not from 1 to k_maximum_threads.
// `spins` is only kept, nothing uses it.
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
	if (shared > 0 && shared <= k_maximum_threads)
		maximum_shared = shared;
	else
		report_failure("Maximum share invalid in constructor for SHARELOCK", true);
}

// Makes one of the two semaphores, if there is none. Only one thread at a time does so for all locks of this class; the others
// look again each millisecond. False if the kernel gives none.
// @retail 0x32ff50
bool c_sharelock::create_semaphore(void **semaphore)
{
	while (*semaphore == 0)
	{
		if (atomic_increment(&g_heap_sharelock_semaphore_makers) == 1 && *semaphore == 0)
		{
			*semaphore = CreateSemaphoreA(0, 0, k_maximum_threads, 0);
			atomic_decrement(&g_heap_sharelock_semaphore_makers);
			return *semaphore != 0 ? true : false;
		}
		atomic_decrement(&g_heap_sharelock_semaphore_makers);
		Sleep(1);
	}
	return true;
}

// Wakes one thread that sleeps until it can write, or, if there is none, one that sleeps until it can read. A failure is
// reported.
// @retail 0x32ffd0
void c_sharelock::wake()
{
	long writers = atomic_exchange(&exclusive_waiting, 0);
	if (writers > 0)
	{
		if (writers > 1)
		{
			// the others go on sleeping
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
		else if (readers < 0)           // more threads were woken than slept; the next ones to sleep wake at once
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

// Sleeps until another thread calls wake, unless the lock is free now or the kernel gives no semaphore. True: try again. False if
// the sleep takes `timeout` milliseconds or fails; then the thread stays counted in `waiting`, see wait_exclusive.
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

// Waits until the caller has the lock alone. The caller is counted in `exclusive` and `total` already; both counts are taken back
// while it sleeps. False if a sleep takes `timeout` milliseconds or fails, or at once if it would have to sleep and `timeout` is
// 0. Then the caller does not have the lock and is out of both counts. As in the original a writer that gives up, because its
// sleep has failed or taken too long, stays counted in exclusive_waiting, so that the next release wakes a writer that does not
// sleep, and a reader that does sleep is not woken; but every caller here waits without a time limit.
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

// Waits until the caller can read: no writer is counted, and no more than maximum_shared threads. The caller is counted in
// `total` already; that is taken back while it sleeps. False if a sleep takes `timeout` milliseconds or fails, or at once if it would
// have to sleep and `timeout` is 0. Then the caller does not have the lock and is out of `total`, but it can still be counted in
// shared_waiting, see `sleep`.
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
