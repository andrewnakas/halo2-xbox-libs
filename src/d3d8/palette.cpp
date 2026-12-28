// Access to palettes. Like those in inlined.cpp, the executable has these functions only in line in the game's functions.
// @flags /O2 /Gz
#include "d3d8_lib.h"

#define k_lock_no_wait 0x20                     // the title knows that the chip is done with it

// The linker starts its walk through the calls at the last function of the last object. It has to reach the wait for a fence
// (d3d_wait_for_fence) before the
// other two functions of the push buffer's call cycle, as in retail: this function stands last.
extern "C" void __stdcall D3DPalette_Unlock(s_resource *palette)
{
}

// The colors of a palette, four bytes each, for writing. Waits until the chip no longer uses it, unless `flags` says that this is not needed.
extern "C" dword *__stdcall D3DPalette_Lock2(s_resource *palette, dword flags)
{
	if (!(flags & k_lock_no_wait))
	{
		s_device *device = g_current_device;
		if (device != 0)
		{
			if (palette->common & k_resource_uses)
				d3d_wait_for_fence(device->time, k_wait_for_all);
			else if (palette->lock != 0)
				d3d_wait_for_fence(palette->lock, k_wait_for_resource);
		}
	}
	return (dword *)(palette->data | k_cached_address);
}
