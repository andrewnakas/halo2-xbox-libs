// Heap library: a lock for many readers or one writer. Waiting threads sleep on one semaphore for readers and one for
// writers, both made at the first conflict.
// @flags /O2 /GX
#include "other_lib.h"

extern "C"
{
	int __stdcall CloseHandle(void *);
	void *__stdcall CreateSemaphoreA(void *attributes, long count, long maximum, const char *name);
	int __stdcall ReleaseSemaphore(void *semaphore, long count, long *previous);
	dword __stdcall WaitForSingleObject(void *object, dword timeout);
}
void __stdcall function_2d6426(dword milliseconds);

long data_480fd0;                       // threads that make a semaphore now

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
		report_failure_32ae60("Maximum spins invalid in constructor for SHARELOCK", true);
	if (shared > 0 && shared <= 0x100)
		maximum_shared = shared;
	else
		report_failure_32ae60("Maximum share invalid in constructor for SHARELOCK", true);
}

bool c_sharelock::create_semaphore_32ff50(void **semaphore)
{
	while (*semaphore == 0)
	{
		if (atomic_increment(&data_480fd0) == 1 && *semaphore == 0)
		{
			*semaphore = CreateSemaphoreA(0, 0, 0x100, 0);
			atomic_decrement(&data_480fd0);
			return *semaphore != 0 ? true : false;
		}
		atomic_decrement(&data_480fd0);
		function_2d6426(1);
	}
	return true;
}

// one writer first; readers only when no writer waits
void c_sharelock::wake_all_32ffd0()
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
			report_failure_32ae60("Priority wakeup failed in WakeAllSleepers()", true);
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
				report_failure_32ae60("Normal wakeup failed in WakeAllSleepers()", true);
		}
		else if (readers < 0)
			atomic_add(&shared_waiting, readers);
		if (writers < 0)
			atomic_add(&exclusive_waiting, writers);
	}
}

c_sharelock::~c_sharelock()
{
	if (exclusive_semaphore != 0 && !CloseHandle(exclusive_semaphore))
		report_failure_32ae60("Close semaphore in destructor for SHARELOCK", true);
	if (shared_semaphore != 0 && !CloseHandle(shared_semaphore))
		report_failure_32ae60("Close semaphore in destructor for SHARELOCK", true);
}

// false when the time is over
inline bool c_sharelock::sleep(volatile long *waiting, void **semaphore, long timeout)
{
	if (*semaphore != 0 || create_semaphore_32ff50(semaphore))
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

bool c_sharelock::wait_exclusive_330160(long timeout)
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

bool c_sharelock::wait_shared_330260(long timeout)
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
