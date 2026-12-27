// Direct3D: repairing push buffers that are run again, debug text, the colour combiners that stand for the texture stage states.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

extern "C" int __cdecl _vsnprintf(char *text, size_t size, const char *format, char *arguments);
void __cdecl function_36d1e2(const char *text);

struct s_patch { dword target; long next; dword *place; dword *data; byte *base; };

void __stdcall function_403280(s_patch *patch)
{
	long next;
	do
	{
		dword target = patch->target;
		*patch->place = (target & 0xfffffff) + 1;
		if (target & 0x20000000)
		{
			dword *data = patch->data;
			byte *base = patch->base;
			dword bytes = *data;
			while (bytes != 0xffffffff)
			{
				byte *destination = base + data[1];
				data += 2;
				memcpy(destination, data, bytes);
				data = (dword *)((byte *)data + bytes);
				bytes = *data;
			}
		}
		next = patch->next;
		patch->next = -1;
		if (target & 0x80000000)
			patch->target = target & ~0x40000000;
		patch = (s_patch *)next;
	}
	while ((dword)(next + 1) > 1);
}

void __cdecl function_403320(const char *format, ...)
{
	char text[260];
	_vsnprintf(text, sizeof(text), format, (char *)(&format + 1));
	function_36d1e2(text);
}

// one argument of a texture stage as an input of the colour combiners
dword __stdcall function_403360(dword place, dword flags, dword argument)
{
	dword input;
	switch (argument & 0xf)
	{
	case 2:
	{
		dword stage = flags & 3;
		if (data_405f68[stage] == 0)
			input = 0xffffffff;
		else
			input = stage + 8;
		break;
	}
	case 3:
		input = 1;
		break;
	case 4:
	{
		dword changed = data_404fe0.flags | 0x40;
		input = 5;
		data_404fe0.flags = changed;
		break;
	}
	case 5:
		input = 13;
		break;
	case 1:
		input = 12;
		if (!(flags & 0x10))
			break;
	case 0:
		input = 4;
		break;
	default:
		__assume(0);
	}
	dword both = (place | flags | argument) >> 1 & 0x10;
	both |= ((place ^ argument) & 0x10) << 1;
	both |= place & 0x40;
	return (both | input) << ((place >> 16 & 0xf) * 8);
}
