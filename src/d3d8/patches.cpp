// Three functions that have nothing to do with each other: d3d_run_patches repairs recorded push buffers that are run again (s_miniport::run_command
// calls it), d3d_debug_print writes text for the debugger, and d3d_combiner_input makes the inputs of the color combiners for combiners.cpp.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"

extern "C" int __cdecl _vsnprintf(char *text, size_t size, const char *format, char *arguments);
void __cdecl function_36d1e2(const char *text);      // the kernel's DbgPrint

struct s_patch
{
	dword target;             // the address in the push buffer to which the recorded commands return, and k_patch_ bits
	long next;                // another one, 0 or -1 = none
	dword *place;             // the end of the recorded commands
	dword *data;              // blocks: bytes, offset, contents; bytes 0xffffffff ends them
	byte *base;               // to which the offsets count
};
CHECK_SIZE(s_patch, 0x14);

#define k_patch_has_data 0x20000000
#define k_patch_waiting 0x40000000              // has been ordered and not been done yet
#define k_patch_kept 0x80000000                 // is used again

// Repairs recorded push buffers that are run from the push buffer: writes the jump back to its caller, and data that the title
// has changed.
// @retail 0x403280
void __stdcall d3d_run_patches(s_patch *patch)
{
	long next;
	do
	{
		dword target = patch->target;
		*patch->place = JUMP(target);
		if (target & k_patch_has_data)
		{
			dword *data = patch->data;
			byte *base = patch->base;
			dword bytes = *data;
			while (bytes != 0xffffffff)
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

// Prints a text for the debugger, at most 259 characters: a longer one is cut, and has no 0 at its end then, as in the original.
// @retail 0x403320
void __cdecl d3d_debug_print(const char *format, ...)
{
	char text[260];
	_vsnprintf(text, sizeof(text), format, (char *)(&format + 1));
	function_36d1e2(text);
}

// `place` holds the number of the input in the high half and these three; `flags` is that of d3d_send_combiners
#define k_input_complement 0x10
#define k_input_alpha 0x20
#define k_input_signed 0x40

// what the chip can put into a combiner
#define k_register_constant 1                   // the texture factor
#define k_register_diffuse 4
#define k_register_specular 5
#define k_register_texture 8                    // and the stage
#define k_register_current 12
#define k_register_temporary 13
#define k_no_texture 0xffffffff

// Turns an argument of a texture stage into an input of the combiners, shifted to its place; `place` says which of the four
// inputs and how it is mapped.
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
		if (!(flags & 0x10))      // the first stage has no result before it, it gets the diffuse color
			break;
	case _argument_diffuse:
		input = k_register_diffuse;
		break;
	default:
		__assume(0);
	}
	dword mapping = (place | flags | argument) >> 1 & 0x10;      // k_input_alpha and k_argument_alpha are the same bit: alpha instead of the color
	mapping |= ((place ^ argument) & k_input_complement) << 1;     // 1 - x; twice is nothing
	mapping |= place & k_input_signed;                             // 2 * x - 1
	return (mapping | input) << (place >> 13 & 0x78);            // 8 bits for each input, D the lowest
}
