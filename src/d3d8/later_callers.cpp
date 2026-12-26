// Direct3D: not part of retail. The linker walks the calls from the last function of the last file; these two make it reach the functions of the
// push buffer's call cycle in the order that retail's far larger program gave.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

void __stdcall function_3f9f00(s_surface *target, s_surface *texture, float scale);

void __stdcall later_caller_2(s_surface *surface)
{
	function_3f9f00(surface, surface, 1.0f);
}

void __stdcall later_caller()
{
	function_3fa970(1, 2);
}
