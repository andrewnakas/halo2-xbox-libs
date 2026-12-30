// Two functions for the driver that have nothing to do with each other: d3d_run_patches repairs recorded push buffers that are run again
// (s_miniport::run_command calls it), and d3d_debug_print writes text for the debugger; film.cpp calls it too.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"
#include <stdarg.h>

extern "C" int __cdecl _vsnprintf(char *text, size_t size, const char *format, va_list values);     // src/libcmt/print.cpp
#define DbgPrint DbgPrint_36d1e2                // the jump to the kernel's function
extern "C" void __cdecl DbgPrint(const char *text);

#define k_patch_has_data 0x20000000
#define k_patch_waiting 0x40000000              // has been ordered and not been done yet
#define k_patch_kept 0x80000000                 // is used again
#define k_end_of_patch_data 0xffffffff          // in place of the bytes of the next block

// Repairs a chain of recorded push buffers before they run again: writes at the end of each the jump back to where it is called from, and into it the
// data that the title has changed. Takes the chain apart; those with k_patch_kept do not count as waiting anymore.
// @retail 0x403280
void __stdcall d3d_run_patches(s_patch *patch)
{
	long next;
	do
	{
		dword target = patch->target;
		*patch->return_jump = JUMP(target);
		if (target & k_patch_has_data)
		{
			dword *data = patch->data;
			byte *base = patch->base;
			dword bytes = *data;
			while (bytes != k_end_of_patch_data)
			{
				dword offset = data[1];
				data += 2;
				memcpy(base + offset, data, bytes);
				data = (dword *)((byte *)data + bytes);
				bytes = *data;
			}
		}
		next = patch->next;
		patch->next = -1;
		if (target & k_patch_kept)
			patch->target = target & ~k_patch_waiting;
		patch = FROM_SHORT_ADDRESS(s_patch, next);
	}
	while ((dword)(next + 1) > 1);      // neither 0 nor -1
}

// Prints a text for the debugger, with numbers and other texts put in as by printf. As in the original a text of 260 characters or more is cut to
// 260 and has no 0 at its end then, so that the debugger prints on until it finds one after the buffer; and a percent sign in the finished text is
// taken for a format once more.
// @retail 0x403320
void __cdecl d3d_debug_print(const char *format, ...)
{
	char text[260];
	va_list values;
	va_start(values, format);
	_vsnprintf(text, sizeof(text), format, values);
	DbgPrint(text);
}
