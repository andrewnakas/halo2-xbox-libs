// Heap library: powers of two, and the count of living objects whose first one looks up the limits of the system.
// @flags /O2 /GX
#include "other_lib.h"

long g_480fbc;
long g_480fc0;
short g_480fc4;
long g_480fc8;
long g_480fcc;

bool c_sizes::get_shift_32edd0(long size, long *shift)
{
	if (size > 0)
	{
		long count = 0;
		for (; !(size & 1); size >>= 1)
			count++;
		if (size == 1)
		{
			*shift = count;
			return true;
		}
	}
	return false;
}

bool c_sizes::is_power_of_two_32ee00(long size)
{
	return size & (size - 1) ? false : true;
}

c_environment::c_environment()
{
	if (atomic_increment(&g_480fbc) == 1)
	{
		g_480fc0 = 0x10000;
		g_480fc4 = 1;
		g_480fc8 = 0x4000000;
		g_480fcc = 0x1000;
	}
}

c_environment::~c_environment()
{
	atomic_decrement(&g_480fbc);
}
