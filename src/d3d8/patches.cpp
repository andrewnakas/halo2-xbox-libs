// Repairing recorded push buffers that are run again, text for the debugger, and the inputs of the color combiners for combiners.cpp.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

extern "C" int __cdecl _vsnprintf(char *text, size_t size, const char *format, char *arguments);
void __cdecl function_36d1e2(const char *text);

struct s_patch
{
	dword target;             // the address in the push buffer to which the recorded commands return, and PATCH_ bits
	long next;                // another one, 0 or -1 = none
	dword *place;             // the end of the recorded commands
	dword *data;              // blocks: bytes, offset, contents; bytes 0xffffffff ends them
	byte *base;               // to which the offsets count
};

#define PATCH_HAS_DATA 0x20000000
#define PATCH_WAITING 0x40000000              // has been ordered and not been done yet
#define PATCH_KEPT 0x80000000                 // is used again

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
		if (target & PATCH_HAS_DATA)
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
		if (target & PATCH_KEPT)
			patch->target = target & ~PATCH_WAITING;
		patch = (s_patch *)next;
	}
	while ((dword)(next + 1) > 1);      // neither 0 nor -1
}

// Prints a text for the debugger, at most 259 characters.
// @retail 0x403320
void __cdecl d3d_debug_print(const char *format, ...)
{
	char text[260];
	_vsnprintf(text, sizeof(text), format, (char *)(&format + 1));
	function_36d1e2(text);
}

// `place` holds the number of the input in the high half and these three; `flags` is that of d3d_send_combiners
#define INPUT_COMPLEMENT 0x10
#define INPUT_ALPHA 0x20
#define INPUT_SIGNED 0x40

// what the chip can put into a combiner
#define REGISTER_CONSTANT 1                   // the texture factor
#define REGISTER_DIFFUSE 4
#define REGISTER_SPECULAR 5
#define REGISTER_TEXTURE 8                    // and the stage
#define REGISTER_CURRENT 12
#define REGISTER_TEMPORARY 13
#define NO_TEXTURE 0xffffffff

// Turns an argument of a texture stage into an input of the combiners, shifted to its place; `place` says which of the four
// inputs and how it is mapped.
// @retail 0x403360
dword __stdcall d3d_combiner_input(dword place, dword flags, dword argument)
{
	dword input;
	switch (argument & ARGUMENT_KIND)
	{
	case ARGUMENT_TEXTURE:
	{
		dword stage = flags & 3;
		if (g_stage_textures[stage] == 0)
			input = NO_TEXTURE;
		else
			input = stage + REGISTER_TEXTURE;
		break;
	}
	case ARGUMENT_FACTOR:
		input = REGISTER_CONSTANT;
		break;
	case ARGUMENT_SPECULAR:
		input = REGISTER_SPECULAR;
		*(volatile dword *)&g_device.flags |= DEVICE_STAGES_USE_SPECULAR;      // volatile only for the compiler
		break;
	case ARGUMENT_TEMPORARY:
		input = REGISTER_TEMPORARY;
		break;
	case ARGUMENT_CURRENT:
		input = REGISTER_CURRENT;
		if (!(flags & 0x10))      // the first stage has no result before it, it gets the diffuse color
			break;
	case ARGUMENT_DIFFUSE:
		input = REGISTER_DIFFUSE;
		break;
	default:
		__assume(0);
	}
	dword mapping = (place | flags | argument) >> 1 & 0x10;      // INPUT_ALPHA and ARGUMENT_ALPHA are the same bit: alpha instead of the color
	mapping |= ((place ^ argument) & INPUT_COMPLEMENT) << 1;     // 1 - x; twice is nothing
	mapping |= place & INPUT_SIGNED;                             // 2 * x - 1
	return (mapping | input) << (place >> 13 & 0x78);            // 8 bits for each input, D the lowest
}
