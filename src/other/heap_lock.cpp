// Heap library: the lock of a whole heap (c_thread_safe), which also says whether the other locks have to be claimed at all. To
// have the whole heap for itself a thread calls claim_global, claims all other locks, and calls engage_global; release_global
// is the way back. c_heap::lock_all does that.
// @flags /O2 /GX
#include "other_lib.h"

// Without lock_needed the heap belongs to one thread, or its callers take care of it, and no lock is ever claimed.
// @symbol ??0c_thread_safe@@QAE@_N@Z 0x32ec10
c_thread_safe::c_thread_safe(bool lock_needed)
{
	active = lock_needed;
	claimed_by = k_nobody;
	engaged_by = k_nobody;
	recursion = 0;
}

// Claims the lock of the heap. False if there is nothing more to do: the heap has no locks, or this thread has it already,
// which is counted.
// @retail 0x32ec50
bool c_thread_safe::claim_global()
{
	if (active)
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

// From now on the thread passes the other locks of the heap without claiming them. If it has not claimed the lock before, that
// is reported.
// @retail 0x32ecb0
void c_thread_safe::engage_global()
{
	if (active)
	{
		long thread = GetCurrentThreadId();
		if (thread == claimed_by)
			engaged_by = thread;
		else
			report_failure("No claim before engage in EngageGlobalLock", true);
	}
}

// Gives the lock back. True if that was the last claim of the thread. With `force` another thread may do it; without, that is
// reported.
// @retail 0x32ece0
bool c_thread_safe::release_global(bool force)
{
	if (active)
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

// A lock that is still claimed is reported.
// @symbol ??1c_thread_safe@@QAE@XZ 0x32ed60
c_thread_safe::~c_thread_safe()
{
	if (claimed_by != k_nobody || engaged_by != k_nobody || recursion != 0)
		report_failure("Global lock busy in destructor for THREAD_SAFE", true);
}
