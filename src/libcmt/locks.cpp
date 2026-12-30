// The numbered locks of the library (k_lock_.. in crt_lib.h). Each of them is a critical section of the kernel. Begin with _lock.
// _mtinitlocks makes some of them at the start of the program, the others are made at their first use.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>
#include <excpt.h>
#include "layout_checks.h"

struct s_numbered_lock { void *lock; int kind; };       // kind: k_lock_made_at_start, or another number: made at its first use
CHECK_SIZE(s_numbered_lock, 0x8);
enum { k_lock_made_at_start = 1, STATUS_NO_MEMORY = 0xc0000017 };

extern "C"
{
	extern s_numbered_lock g_locks[k_lock_count];
	extern unsigned char g_static_locks[][k_critical_section_size];
	extern int (__stdcall *g_create_lock)(void *critical_section, unsigned long spins);      // 0 until a lock is made, or tried to be made, for the first time
}

// Makes the critical sections of the locks that are always needed; their memory is g_static_locks. Returns 1, or 0 on failure.
// @retail 0x326a6c
extern "C" int __cdecl _mtinitlocks()
{
	int i;
	unsigned char (*next)[k_critical_section_size];
	for (i = 0, next = g_static_locks; i < k_lock_count; i++)
	{
		if (g_locks[i].kind == k_lock_made_at_start)
		{
			g_locks[i].lock = next++;
			if (!__crtInitCritSecAndSpinCount(g_locks[i].lock, k_spins))
			{
				g_locks[i].lock = 0;
				return 0;
			}
		}
	}
	return 1;
}

// Frees the memory of the critical sections that were made at their first use. The kernel is not told of it, and the locks made at
// the start stay.
// @retail 0x326ab5
extern "C" void __cdecl _mtdeletelocks()
{
	int i;
	for (i = 0; i < k_lock_count; i++)
	{
		if (g_locks[i].lock != 0 && g_locks[i].kind != k_lock_made_at_start)
		{
			free(g_locks[i].lock);
			g_locks[i].lock = 0;
		}
	}
}

// Releases a numbered lock (k_lock_..).
// @retail 0x326ade
extern "C" void __cdecl _unlock(int number)
{
	RtlLeaveCriticalSection(g_locks[number].lock);
}

// Makes the critical section of a numbered lock if the lock has none. Returns 1, or 0 on failure (errno ENOMEM).
// @retail 0x326af0
extern "C" int __cdecl _mtinitlocknum(int number)
{
	void *lock;
	if (g_locks[number].lock != 0)
		return 1;
	if ((lock = malloc(k_critical_section_size)) == 0)
	{
		*_errno() = ENOMEM;
		return 0;
	}
	_lock(k_lock_new_locks);
	__try
	{
		if (g_locks[number].lock == 0)
		{
			if (!__crtInitCritSecAndSpinCount(lock, k_spins))
			{
				free(lock);
				*_errno() = ENOMEM;
				return 0;
			}
			g_locks[number].lock = lock;
		}
		else
			free(lock);               // another thread has made the lock in the meantime
	}
	__finally
	{
		_unlock(k_lock_new_locks);
	}
	return 1;
}

// Takes a numbered lock (k_lock_..) and makes it first if necessary. If it cannot be made, the program ends (k_message_lock).
// @retail 0x326b90
extern "C" void __cdecl _lock(int number)
{
	if (g_locks[number].lock == 0)
		if (!_mtinitlocknum(number))
			_amsg_exit(k_message_lock);
	RtlEnterCriticalSection(g_locks[number].lock);
}

// Makes a critical section and returns 1. The kernel has no use for the spin count, so it is dropped.
// @retail 0x32863f
static int __stdcall initialize_critical_section(void *lock, unsigned long)
{
	RtlInitializeCriticalSection(lock);
	return 1;
}

// Makes a critical section with g_create_lock. Returns 1, or 0 on failure. An exception counts as a failure; if it is
// STATUS_NO_MEMORY, GetLastError gives ERROR_NOT_ENOUGH_MEMORY afterward.
// @retail 0x32864f
extern "C" int __cdecl __crtInitCritSecAndSpinCount(void *lock, unsigned long spin_count)
{
	unsigned long code;
	int result;
	if (g_create_lock == 0)
		g_create_lock = initialize_critical_section;
	__try
	{
		result = g_create_lock(lock, spin_count);
	}
	__except (code = _exception_code(), EXCEPTION_EXECUTE_HANDLER)      // takes every exception
	{
		if (code == STATUS_NO_MEMORY)
			SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		result = 0;
	}
	return result;
}
