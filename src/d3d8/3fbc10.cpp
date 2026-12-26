// Direct3D: setting up and shutting down the device.
// @flags /O2 /Gz /d2inlT40
#include "d3d8_lib.h"

// @asm 0x3fcf00
__declspec(naked) int __stdcall function_3fcf00(float value)
{
	__asm
	{
		cvttss2si eax, [esp + 4]
		ret 4
	}
}
