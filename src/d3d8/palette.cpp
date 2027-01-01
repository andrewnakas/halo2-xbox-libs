// Access to palettes. Like those in inlined.cpp, the executable has these functions only in line in the game's functions.
// /d2inlT64 is an undocumented option: up to which size the linker puts functions in place of their calls. That of the last source counts for the
// whole link. Without it D3DDevice_End would go in line in d3d_draw_picture.
// @flags /O2 /Gz /d2inlT64
#include "d3d8_lib.h"

// Does nothing: the title has written into the memory itself.
extern "C" void __stdcall D3DPalette_Unlock(s_resource *palette)
{
}

// Returns the colors of a palette, four bytes each, for writing. Waits until the chip no longer uses it, unless k_lock_no_wait is set.
//
// Must stay the last function of the last file: the linker starts its walk through the calls here, and so it reaches d3d_wait_for_fence before the
// other two functions of the push buffer that call each other. That decides how these three get their arguments.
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
	return FROM_SHORT_ADDRESS(dword, palette->data | k_cached_address);
}
