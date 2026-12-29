// Heap library: arithmetic with powers of two (c_sizes), and the limits of the system, which the base class c_system_limits
// fills in while it counts its objects. The limits are constants here, and of the four only the page size is ever used.
// @flags /O2 /GX
#include "other_lib.h"

long g_heap_system_limits_users;     // objects that are alive
long g_heap_area_alignment;          // bytes: to how many the system aligns areas. Never read, as the next two; new_area aligns as it is asked
short g_heap_processor_count;
long g_heap_machine_memory;          // bytes
long g_heap_page_size;               // bytes

// Finds the exponent of a power of two. False, and nothing written, if `size` is none.
// @retail 0x32edd0
bool c_sizes::get_shift(long size, long *shift)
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

// Returns true for a power of two, and for 0.
// @retail 0x32ee00
bool c_sizes::is_power_of_two(long size)
{
	return size & (size - 1) ? false : true;
}

// Counts the object. The first one fills in the limits.
// @symbol ??0c_system_limits@@QAE@XZ 0x32ee20
c_system_limits::c_system_limits()
{
	if (atomic_increment(&g_heap_system_limits_users) == 1)
	{
		g_heap_area_alignment = 0x10000;
		g_heap_processor_count = 1;
		g_heap_machine_memory = 0x4000000;
		g_heap_page_size = k_kernel_page_size;
	}
}

// Takes one object off the count. The limits stay.
// @symbol ??1c_system_limits@@QAE@XZ 0x32ee60
c_system_limits::~c_system_limits()
{
	atomic_decrement(&g_heap_system_limits_users);
}
