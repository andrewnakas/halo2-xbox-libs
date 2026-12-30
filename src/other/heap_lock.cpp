// Heap library: the lock of a whole heap (c_thread_safe), which also says whether the other locks have to be claimed at all. To
// have the whole heap for itself a thread calls claim_global, claims all other locks but that of the page table that heaps share, and calls
// engage_global. On the way back it calls release_global first and then gives the other locks back. c_heap::lock_all and unlock_all do that.
// @flags /O2 /GX
#include "other_lib.h"

// Makes the lock of a heap; no thread has it yet. If `needed` is false the heap claims no locks, but for that of a page table
// that grows: the heap belongs to one thread, or its callers see to it that only one works on it at a time.
// @symbol ??0c_thread_safe@@QAE@_N@Z 0x32ec10
c_thread_safe::c_thread_safe(bool needed)
{
	locks_needed = needed;
	claimed_by = k_nobody;
	engaged_by = k_nobody;
	recursion = 0;
}

// Claims the lock of the heap and waits for it if necessary. True if the thread did not have it before: then it has to claim the
// other locks and call engage_global. False if there is nothing more to do: the heap has no locks, or this thread has the lock
// already, which is counted. As in the original the result of the waiting is not looked at: if it fails, which without a time
// limit only a broken semaphore can cause, the thread counts as the owner all the same, and two threads can work in the heap at
// once.
// @retail 0x32ec50
bool c_thread_safe::claim_global()
{
	if (locks_needed)
	{
		long thread = GetCurrentThreadId();
		if (thread != claimed_by)
		{
			lock.claim();
			claimed_by = thread;
			return true;
		}
		recursion++;
	}
	return false;
}

// Lets the thread pass the other locks of the heap without claiming them from now on. If it has not claimed the lock before,
// that is reported.
// @retail 0x32ecb0
void c_thread_safe::engage_global()
{
	if (locks_needed)
	{
		long thread = GetCurrentThreadId();
		if (thread == claimed_by)
			engaged_by = thread;
		else
			report_failure("No claim before engage in EngageGlobalLock", true);
	}
}

// Takes back one claim. True if that was the last one: then the lock is free, and the caller has to give the other locks back.
// With `force` a thread may take back the claim of another one; without, that is reported. So is a call if no thread has the lock. The
// only caller, c_heap::unlock_all, passes true for it.
// @retail 0x32ece0
bool c_thread_safe::release_global(bool force)
{
	if (locks_needed)
	{
		long thread = GetCurrentThreadId();
		if (thread == claimed_by || (force && claimed_by != k_nobody))
		{
			if (recursion <= 0)
			{
				claimed_by = k_nobody;
				engaged_by = k_nobody;
				lock.release();
				return true;
			}
			recursion--;
		}
		else
			report_failure("No claim before release in ReleaseGlobalLock", true);
	}
	return false;
}

// Reports a lock that is still claimed.
// @symbol ??1c_thread_safe@@QAE@XZ 0x32ed60
c_thread_safe::~c_thread_safe()
{
	if (claimed_by != k_nobody || engaged_by != k_nobody || recursion != 0)
		report_failure("Global lock busy in destructor for THREAD_SAFE", true);
}
