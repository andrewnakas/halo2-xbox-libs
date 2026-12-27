// Access to palettes. Like those in inlined.cpp, the executable has these functions only in line in the game's functions.
// @flags /O2 /Gz
#include "d3d8_lib.h"

#define LOCK_NO_WAIT 0x20                     // the title knows that the chip is done with it

// The linker starts its walk through the calls at the last function of the last object. It has to reach the wait for a fence
// (d3d_wait_for_fence) before the
// other two functions of the push buffer's call cycle, as in retail: this function stands last.
extern "C" void __stdcall D3DPalette_Unlock(s_resource *palette)
{
}

extern "C" dword *__stdcall D3DPalette_Lock2(s_resource *palette, dword flags)
{
	if (!(flags & LOCK_NO_WAIT))
	{
		s_device *device = g_current_device;
		if (device != 0)
		{
			if (palette->common & RESOURCE_USES)
				d3d_wait_for_fence(device->time, WAIT_FOR_ALL);
			else if (palette->lock != 0)
				d3d_wait_for_fence(palette->lock, WAIT_FOR_RESOURCE);
		}
	}
	return (dword *)(palette->data | CACHED_ADDRESS);
}
