// Direct3D runtime: access to palettes; retail holds these functions only in line in the game's functions.
// @flags /O2 /Gz
#include "d3d8_lib.h"

// The linker starts its walk through the calls at the last function of the last object. It has to reach the wait for a time (3fa970) before the
// other two functions of the push buffer's call cycle, as in retail: this function stands last.
extern "C" void __stdcall D3DPalette_Unlock(s_resource *palette)
{
}

extern "C" dword *__stdcall D3DPalette_Lock2(s_resource *palette, dword flags)
{
	if (!(flags & 0x20))
	{
		s_device *device = data_407488;
		if (device != 0)
		{
			if (palette->common & 0x780000)
				function_3fa970(device->time, 2);
			else if (palette->lock != 0)
				function_3fa970(palette->lock, 0x10);
		}
	}
	return (dword *)(palette->data | 0x80000000);
}
