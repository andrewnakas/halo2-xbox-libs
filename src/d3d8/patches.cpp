// Three functions that have nothing to do with each other: d3d_run_patches repairs recorded push buffers that are run again (s_miniport::run_command
// calls it), d3d_debug_print writes text for the debugger, and d3d_combiner_input makes the inputs of the color combiners for combiners.cpp.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"

extern "C" int __cdecl _vsnprintf(char *text, size_t size, const char *format, char *arguments);
#define DbgPrint function_36d1e2                // the jump to the kernel's function
void __cdecl DbgPrint(const char *text);

#define k_patch_has_data 0x20000000
#define k_patch_waiting 0x40000000              // has been ordered and not been done yet
#define k_patch_kept 0x80000000                 // is used again
#define k_end_of_patch_data 0xffffffff          // in place of the bytes of the next block

// Repairs a chain of recorded push buffers before they run again: writes at the end of each the jump back to where it is called from, and into it the
// data that the title has changed. Takes the chain apart; those with k_patch_kept do not count as waiting any more.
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
		patch = (s_patch *)next;
	}
	while ((dword)(next + 1) > 1);      // neither 0 nor -1
}

// Prints a text for the debugger, with numbers and other texts put in as by printf. As in the original, a text of 260 characters or more is cut to
// 260 and has no 0 at its end then: the debugger prints on until it finds one behind the buffer.
// @retail 0x403320
void __cdecl d3d_debug_print(const char *format, ...)
{
	char text[260];
	_vsnprintf(text, sizeof(text), format, (char *)(&format + 1));
	DbgPrint(text);
}

// what the chip can put into a combiner
#define k_register_constant 1                   // the texture factor
#define k_register_diffuse 4
#define k_register_specular 5
#define k_register_texture 8                    // and the stage
#define k_register_current 12
#define k_register_temporary 13
#define k_no_texture 0xffffffff

// Turns an argument of a texture stage into an input of the combiners, a byte that is shifted to its place. `place` and `flags` are explained at
// k_input_a in d3d8_lib.h. If the argument is a texture and none is set, the highest byte of the result is 0xff, which d3d_send_combiners looks for.
// @retail 0x403360
dword __stdcall d3d_combiner_input(dword place, dword flags, dword argument)
{
	dword input;
	switch (argument & k_argument_kind)
	{
	case _argument_texture:
	{
		dword stage = flags & 3;
		if (g_stage_textures[stage] == 0)
			input = k_no_texture;
		else
			input = stage + k_register_texture;
		break;
	}
	case _argument_factor:
		input = k_register_constant;
		break;
	case _argument_specular:
		input = k_register_specular;
		*(volatile dword *)&g_device.flags |= k_device_stages_use_specular;      // volatile only for the compiler
		break;
	case _argument_temporary:
		input = k_register_temporary;
		break;
	case _argument_current:
		input = k_register_current;
		if (!(flags & k_first_stage))      // the first stage has no result before it, it gets the diffuse color
			break;
	case _argument_diffuse:
		input = k_register_diffuse;
		break;
	default:
		__assume(0);
	}
	// alpha instead of the color: k_input_alpha, k_alpha_half and k_argument_alpha are the same bit
	dword mapping = (place | flags | argument) >> 1 & 0x10;
	mapping |= ((place ^ argument) & k_input_complement) << 1;     // 1 - x; twice is nothing
	mapping |= place & k_input_signed;                             // 2 * x - 1
	return (mapping | input) << (place >> 13 & 0x78);            // 8 bits for each input, D the lowest
}
