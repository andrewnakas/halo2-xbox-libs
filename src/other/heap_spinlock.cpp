// Heap library: the lock for one thread at a time. A claim that succeeds at once stands in the header (c_spinlock::claim); here
// is what happens if it does not: wait, where the thread sleeps on a semaphore, and wake, which the thread that gives the lock
// back calls.
// @flags /O2 /GX
#include "other_lib.h"

extern "C"
{
	int __stdcall CloseHandle(void *);
	void *__stdcall CreateSemaphoreA(void *attributes, long count, long maximum, const char *name);
	int __stdcall ReleaseSemaphore(void *semaphore, long count, long *previous);
	dword __stdcall WaitForSingleObject(void *object, dword timeout);
	void __stdcall Sleep(dword milliseconds);
}

long g_heap_spinlock_semaphore_makers;

// Makes a free lock. The semaphore comes when a thread has to wait.
// @symbol ??0c_spinlock@@QAE@JJ@Z 0x32ae90
c_spinlock::c_spinlock(long spins, long maximum)
{
	maximum_spins = spins;
	maximum_waiting = maximum;
	claimed = 0;
	semaphore = 0;
	waiting = 0;
}

// Makes the semaphore, if there is none. Only one thread at a time does so for all locks of this class; the others look again
// each millisecond. False if the kernel gives none.
// @retail 0x32aec0
bool c_spinlock::create_semaphore()
{
	while (semaphore == 0)
	{
		if (atomic_increment(&g_heap_spinlock_semaphore_makers) == 1 && semaphore == 0)
		{
			semaphore = CreateSemaphoreA(0, 0, maximum_waiting, 0);
			atomic_decrement(&g_heap_spinlock_semaphore_makers);
			return semaphore != 0 ? true : false;
		}
		atomic_decrement(&g_heap_spinlock_semaphore_makers);
		Sleep(1);
	}
	return true;
}

// Waits for the lock and claims it: tries, and sleeps between tries. False if a sleep takes `timeout` milliseconds or fails;
// then the thread stays counted in `waiting`, as in the original. If the kernel gives no semaphore it goes on trying.
// @retail 0x32af40
bool c_spinlock::wait(long timeout)
{
	do
	{
		if (semaphore != 0 || create_semaphore())
		{
			atomic_increment(&waiting);
			if (!try_claim())
			{
				// the thread that wakes this one takes it out of `waiting`
				if (WaitForSingleObject(semaphore, timeout) != 0)
					return false;
			}
			else
			{
				atomic_decrement(&waiting);
				return true;
			}
		}
	}
	while (!try_claim());
	return true;
}

// Wakes one of the threads that sleep. The library's own message calls it WakeAllSleepers. A failure is reported.
// @retail 0x32aff0
void c_spinlock::wake()
{
	long count = atomic_exchange(&waiting, 0);
	if (count > 0)
	{
		if (count > 1)
		{
			// the others go on sleeping
			atomic_add(&waiting, count - 1);
			count = 1;
		}
		if (!ReleaseSemaphore(semaphore, count, 0))
			report_failure("Wakeup failed in WakeAllSleepers()", true);
	}
	else if (count < 0)             // more threads were woken than slept; the next ones to sleep wake at once
		atomic_add(&waiting, count);
}

// Closes the semaphore, if there is one. A failure is reported.
// @symbol ??1c_spinlock@@QAE@XZ 0x32b070
c_spinlock::~c_spinlock()
{
	if (semaphore != 0 && !CloseHandle(semaphore))
		report_failure("Close semaphore in destructor for SPINLOCK", true);
}
