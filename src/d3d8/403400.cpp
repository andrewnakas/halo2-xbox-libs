// Direct3D: the texture stage states as a program of the colour combiners.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

dword __stdcall function_403360(dword place, dword flags, dword argument);

struct s_combiners           // what goes into the push buffer: four groups of eight values with their method in front
{
	dword color_inputs_method;
	dword color_inputs[8];
	dword color_outputs_method;
	dword color_outputs[8];
	dword alpha_inputs_method;
	dword alpha_inputs[8];
	dword alpha_outputs_method;
	dword alpha_outputs[8];
};

dword __stdcall function_403400(s_device *device, dword changed)
{
	if (device->pixel_shader != 0)
		return changed;
	dword old_flags = device->flags;
	device->flags &= 0xfffeffbf;
	dword first = 0;
	if (data_407498[118] != 0)
		first = 3;
	s_combiners combiners;
	dword *out = combiners.color_inputs;
	dword stage = first;
	dword flags = first | 0x10;
	const dword *states = data_404dd0[first];
	dword operation = states[12];
	do
	{
		dword argument0 = states[13];
		dword argument1 = states[14];
		dword argument2 = states[15];
		dword usual_output = states[20] == 5 ? 0xd00 : 0xc00;
		for (;;)
		{
			dword output = usual_output;
			dword input, more, part;
			switch (operation)
			{
			case 1:
				if (flags & 0x10)
				{
					dword alpha = flags & 0x20;
					input = alpha << 23 | 0x4200000;
					if (alpha == 0)
					{
						out[0] = input;
						out[9] = output;
						out[18] = input | 0x10000000;
						out[27] = output;
						out++;
						stage++;
						goto finish;
					}
				}
				else
				{
					input = 0;
					output = 0;
				}
				break;
			case 2:
				input = function_403360(0x30000, flags, argument1) | 0x200000;
				break;
			case 3:
				input = function_403360(0, flags, argument2) | 0x2000;
				break;
			case 6:
				output |= 0x20000;
				goto modulate;
			case 5:
				output |= 0x10000;
			case 4:
modulate:
				part = function_403360(0x30000, flags, argument1);
				input = part | function_403360(0x20000, flags, argument2);
				break;
			case 9:
				output |= 0x18000;
			case 8:
				output |= 0x8000;
			case 7:
				part = function_403360(0x30000, flags, argument1) | 0x202000;
				input = part | function_403360(0, flags, argument2);
				break;
			case 10:
				part = function_403360(0x30000, flags, argument1) | 0x204000;
				input = part | function_403360(0, flags, argument2);
				break;
			case 11:
				part = function_403360(0x30000, flags, argument1) | 0x200000;
				part |= function_403360(0x10010, flags, argument1);
				input = part | function_403360(0, flags, argument2);
				break;
			case 12:
			case 13:
			case 14:
			case 15:
				more = operation - 12;
				part = function_403360(0x30000, flags, argument1);
				part |= function_403360(0x20020, flags, more);
				part |= function_403360(0x10030, flags, more);
				input = part | function_403360(0, flags, argument2);
				break;
			case 16:
				part = function_403360(0x30000, flags, argument1) | 0x200000;
				part |= function_403360(0x10030, flags, 2);
				input = part | function_403360(0, flags, argument2);
				break;
			case 17:
				if (flags & 0x10)
				{
					part = function_403360(0x30000, flags, argument1);
					part |= function_403360(0x20000, flags, 2);
				}
				else
				{
					part = function_403360(0x30000, flags, argument1);
					part |= 0x200000;
				}
				input = part;
				break;
			case 18:
				part = function_403360(0x30000, flags, argument1) | 0x200000;
				part |= function_403360(0x10020, flags, argument1);
				input = part | function_403360(0, flags, argument2);
				break;
			case 19:
				more = 0x30000;
				goto subtract;
			case 20:
				part = function_403360(0x30000, flags, argument1) | 0x200000;
				part |= function_403360(0x10030, flags, argument1);
				input = part | function_403360(0, flags, argument2);
				break;
			case 21:
				more = 0x30010;
subtract:
				part = function_403360(more, flags, argument1);
				part |= function_403360(0x20000, flags, argument2);
				input = part | function_403360(0x10020, flags, argument1) | 0x20;
				break;
			case 25:
			case 26:
				input = function_403360(0x30000, flags, 1) | 0x200000;
				device->flags |= 0x10000;
				break;
			case 22:
				part = function_403360(0x30040, flags, argument1);
				input = part | function_403360(0x20040, flags, argument2);
				output = (usual_output | 0x820000) >> 4;
				out[18] = 0;
				out[27] = 0;
				flags |= 0x80;
				break;
			case 23:
				part = function_403360(0x30000, flags, argument0) | 0x200000;
				part |= function_403360(0x10000, flags, argument1);
				input = part | function_403360(0, flags, argument2);
				break;
			case 24:
				{
				dword sum = function_403360(0x30000, flags, argument0);
				sum |= function_403360(0x20000, flags, argument1);
				sum |= function_403360(0x10010, flags, argument0);
				input = sum | function_403360(0, flags, argument2);
				}
				break;
			default:
				__assume(0);
			}
			if ((input & 0xff000000) == 0xff000000)
			{
				if (flags & 0x10)
					input = 0x4200000;
				else
					input = 0xc200000;
				input |= flags & 0x20 ? 0x10000000 : 0;
			}
			dword group = flags & 0x48;
			*(dword *)((byte *)out + group) = input;
			*(dword *)((byte *)out + group + 0x24) = output;
			if (flags & 0x80)
				break;
			flags |= 0xe8;
			argument0 = states[17];
			argument1 = states[18];
			argument2 = states[19];
			operation = states[16];
		}
		out++;
		stage++;
		if (stage == 4)
			break;
		states = data_404dd0[stage];
		operation = states[12];
		flags = stage;
	}
	while (operation != 1);
finish:
	dword count = stage - first;
	dword i = 8 - count;
	do
	{
		out[0] = 0;
		out[9] = 0;
		out[18] = 0;
		out[27] = 0;
		out++;
	}
	while (--i != 0);
	combiners.color_inputs_method = 0x200ac0;
	combiners.color_outputs_method = 0x201e40;
	combiners.alpha_inputs_method = 0x200260;
	combiners.alpha_outputs_method = 0x200aa0;
	push_dword *start = begin_push(device);
	push_1(start, 0x41e60, count);
	memcpy((dword *)start + 2, &combiners, sizeof(combiners));
	push_dword *push = start + 38;
	if (((device->flags ^ old_flags) & 0x40) && data_407498[103] == 0)
	{
		push_1(push, 0x403b8, device->flags >> 6 & 1);
		push += 2;
	}
	device->put = push;
	if ((device->flags | old_flags) & 0x10000)
		changed |= 0x400f;
	return changed;
}
