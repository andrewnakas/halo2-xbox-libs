// Heap library: the lock of a whole heap.
// @flags /O2 /GX
#include "other_lib.h"

c_thread_safe::c_thread_safe(bool lock_needed)
{
	active = lock_needed;
	claimed_by = -1;
	engaged_by = -1;
	recursion = 0;
}

bool c_thread_safe::claim_global_32ec50()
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

void c_thread_safe::engage_global_32ecb0()
{
	if (active)
	{
		long thread = GetCurrentThreadId();
		if (thread == claimed_by)
			engaged_by = thread;
		else
			report_failure_32ae60("No claim before engage in EngageGlobalLock", true);
	}
}

bool c_thread_safe::release_global_32ece0(bool force)
{
	if (active)
	{
		long thread = GetCurrentThreadId();
		if (thread == claimed_by || (force && claimed_by != -1))
		{
			if (recursion <= 0)
			{
				claimed_by = -1;
				engaged_by = -1;
				lock.release();
				return true;
			}
			recursion--;
		}
		else
			report_failure_32ae60("No claim before release in ReleaseGlobalLock", true);
	}
	return false;
}

c_thread_safe::~c_thread_safe()
{
	if (claimed_by != -1 || engaged_by != -1 || recursion != 0)
		report_failure_32ae60("Global lock busy in destructor for THREAD_SAFE", true);
}
