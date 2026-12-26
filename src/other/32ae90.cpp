// Heap library: a spin lock whose waiting threads sleep on a semaphore made at the first conflict.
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

long data_480fb8;                       // threads that make a semaphore now

c_spinlock::c_spinlock(long spins, long maximum)
{
	maximum_spins = spins;
	maximum_waiting = maximum;
	active = 0;
	semaphore = 0;
	waiting = 0;
}

bool c_spinlock::create_semaphore_32aec0()
{
	while (semaphore == 0)
	{
		if (atomic_increment(&data_480fb8) == 1 && semaphore == 0)
		{
			semaphore = CreateSemaphoreA(0, 0, maximum_waiting, 0);
			atomic_decrement(&data_480fb8);
			return semaphore != 0 ? true : false;
		}
		atomic_decrement(&data_480fb8);
		function_2d6426(1);
	}
	return true;
}

bool c_spinlock::wait_32af40(long timeout)
{
	do
	{
		if (semaphore != 0 || create_semaphore_32aec0())
		{
			atomic_increment(&waiting);
			if (!try_claim())
			{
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

void c_spinlock::wake_all_32aff0()
{
	long count = atomic_exchange(&waiting, 0);
	if (count > 0)
	{
		if (count > 1)
		{
			atomic_add(&waiting, count - 1);
			count = 1;
		}
		if (!ReleaseSemaphore(semaphore, count, 0))
			report_failure_32ae60("Wakeup failed in WakeAllSleepers()", true);
	}
	else if (count < 0)
		atomic_add(&waiting, count);
}

c_spinlock::~c_spinlock()
{
	if (semaphore != 0 && !CloseHandle(semaphore))
		report_failure_32ae60("Close semaphore in destructor for SPINLOCK", true);
}
