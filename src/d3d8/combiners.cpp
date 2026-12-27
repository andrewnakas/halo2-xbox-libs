// Turning the texture stage states into a program of the color combiners. Each stage becomes one combiner, which has a half for the color and one
// for alpha and makes A * B + C * D out of four inputs.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

dword __stdcall d3d_combiner_input(dword place, dword flags, dword argument);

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

// the place of an input, for d3d_combiner_input, and how it is read
#define A 0x30000
#define B 0x20000
#define C 0x10000
#define D 0
#define COMPLEMENT 0x10
#define ALPHA 0x20
#define SIGNED 0x40

// inputs that are numbers: nothing, read as 1 - x or 2 * x - 1
#define A_DIFFUSE 0x4000000
#define A_CURRENT 0xc000000
#define A_ALPHA 0x10000000
#define B_ONE 0x200000
#define C_ONE 0x2000
#define C_MINUS_ONE 0x4000
#define D_ONE 0x20

// outputs: where the sum goes, and what is done to it before
#define OUTPUT_CURRENT 0xc00
#define OUTPUT_TEMPORARY 0xd00
#define OUTPUT_MINUS_HALF 0x8000
#define OUTPUT_TWICE 0x10000
#define OUTPUT_FOUR_TIMES 0x20000
#define OUTPUT_DOT_PRODUCT 0x820000           // shifted right by 4: the output is that of A * B, a dot product, and goes to alpha as well

// `flags`: the number of the stage and
#define FIRST_STAGE 0x10
#define ALPHA_HALF 0x20
#define ALPHA_GROUP 0x48                      // the distance from the values for the color to those for alpha
#define LAST_HALF 0x80

// Turns the texture stage states into a program of the color combiners and sends it, if there is no pixel shader. Returns
// `changed` with the bits of what has to be sent because of that.
// @retail 0x403400
dword __stdcall d3d_send_combiners(s_device *device, dword changed)
{
	if (device->pixel_shader != 0)
		return changed;
	dword old_flags = device->flags;
	device->flags &= ~(DEVICE_BUMP_STAGES | DEVICE_STAGES_USE_SPECULAR);
	dword first = 0;
	if (g_render_states[RS_POINT_SPRITE] != 0)
		first = 3;      // a point sprite has only the last stage
	s_combiners combiners;
	dword *out = combiners.color_inputs;
	dword stage = first;
	dword flags = first | FIRST_STAGE;
	const dword *states = g_stage_states[first];
	dword operation = states[TS_COLOR_OPERATION];
	do
	{
		dword argument0 = states[TS_COLOR_ARGUMENT_0];
		dword argument1 = states[TS_COLOR_ARGUMENT_1];
		dword argument2 = states[TS_COLOR_ARGUMENT_2];
		dword usual_output = states[TS_RESULT] == ARGUMENT_TEMPORARY ? OUTPUT_TEMPORARY : OUTPUT_CURRENT;
		for (;;)
		{
			dword output = usual_output;
			dword input, more, part;
			switch (operation)
			{
			case OP_DISABLE:
				if (flags & FIRST_STAGE)
				{
					dword alpha = flags & ALPHA_HALF;
					input = alpha << 23 | A_DIFFUSE | B_ONE;
					if (alpha == 0)
					{
						out[0] = input;      // the groups are nine dwords apart
						out[9] = output;
						out[18] = input | A_ALPHA;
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
			case OP_ARGUMENT_1:
				input = d3d_combiner_input(A, flags, argument1) | B_ONE;
				break;
			case OP_ARGUMENT_2:
				input = d3d_combiner_input(D, flags, argument2) | C_ONE;
				break;
			case OP_MODULATE_4X:
				output |= OUTPUT_FOUR_TIMES;
				goto modulate;
			case OP_MODULATE_2X:
				output |= OUTPUT_TWICE;
			case OP_MODULATE:
modulate:
				part = d3d_combiner_input(A, flags, argument1);
				input = part | d3d_combiner_input(B, flags, argument2);
				break;
			case OP_ADD_SIGNED_2X:
				output |= OUTPUT_TWICE | OUTPUT_MINUS_HALF;
			case OP_ADD_SIGNED:
				output |= OUTPUT_MINUS_HALF;
			case OP_ADD:
				part = d3d_combiner_input(A, flags, argument1) | B_ONE | C_ONE;
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case OP_SUBTRACT:
				part = d3d_combiner_input(A, flags, argument1) | B_ONE | C_MINUS_ONE;
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case OP_ADD_SMOOTH:
				part = d3d_combiner_input(A, flags, argument1) | B_ONE;
				part |= d3d_combiner_input(C | COMPLEMENT, flags, argument1);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case OP_BLEND_DIFFUSE_ALPHA:
			case OP_BLEND_CURRENT_ALPHA:
			case OP_BLEND_TEXTURE_ALPHA:
			case OP_BLEND_FACTOR_ALPHA:
				more = operation - OP_BLEND_DIFFUSE_ALPHA;      // ARGUMENT_DIFFUSE, _CURRENT, _TEXTURE, _FACTOR
				part = d3d_combiner_input(A, flags, argument1);
				part |= d3d_combiner_input(B | ALPHA, flags, more);
				part |= d3d_combiner_input(C | ALPHA | COMPLEMENT, flags, more);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case OP_BLEND_TEXTURE_ALPHA_PREMULTIPLIED:
				part = d3d_combiner_input(A, flags, argument1) | B_ONE;
				part |= d3d_combiner_input(C | ALPHA | COMPLEMENT, flags, ARGUMENT_TEXTURE);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case OP_PREMODULATE:
				if (flags & FIRST_STAGE)
				{
					part = d3d_combiner_input(A, flags, argument1);
					part |= d3d_combiner_input(B, flags, ARGUMENT_TEXTURE);
				}
				else
				{
					part = d3d_combiner_input(A, flags, argument1);
					part |= B_ONE;
				}
				input = part;
				break;
			case OP_MODULATE_ALPHA_ADD_COLOR:
				part = d3d_combiner_input(A, flags, argument1) | B_ONE;
				part |= d3d_combiner_input(C | ALPHA, flags, argument1);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case OP_MODULATE_COLOR_ADD_ALPHA:
				more = A;
				goto add_alpha;
			case OP_MODULATE_INVERSE_ALPHA_ADD_COLOR:
				part = d3d_combiner_input(A, flags, argument1) | B_ONE;
				part |= d3d_combiner_input(C | ALPHA | COMPLEMENT, flags, argument1);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case OP_MODULATE_INVERSE_COLOR_ADD_ALPHA:
				more = A | COMPLEMENT;
add_alpha:
				part = d3d_combiner_input(more, flags, argument1);
				part |= d3d_combiner_input(B, flags, argument2);
				input = part | d3d_combiner_input(C | ALPHA, flags, argument1) | D_ONE;
				break;
			case OP_BUMP:
			case OP_BUMP_LUMINANCE:
				input = d3d_combiner_input(A, flags, ARGUMENT_CURRENT) | B_ONE;
				device->flags |= DEVICE_BUMP_STAGES;
				break;
			case OP_DOT_PRODUCT:
				part = d3d_combiner_input(A | SIGNED, flags, argument1);
				input = part | d3d_combiner_input(B | SIGNED, flags, argument2);
				output = (usual_output | OUTPUT_DOT_PRODUCT) >> 4;
				out[18] = 0;
				out[27] = 0;
				flags |= LAST_HALF;
				break;
			case OP_MULTIPLY_ADD:
				part = d3d_combiner_input(A, flags, argument0) | B_ONE;
				part |= d3d_combiner_input(C, flags, argument1);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case OP_INTERPOLATE:
				{
				dword sum = d3d_combiner_input(A, flags, argument0);
				sum |= d3d_combiner_input(B, flags, argument1);
				sum |= d3d_combiner_input(C | COMPLEMENT, flags, argument0);
				input = sum | d3d_combiner_input(D, flags, argument2);
				}
				break;
			default:
				__assume(0);
			}
			if ((input & 0xff000000) == 0xff000000)      // a texture that is not set: the color goes on as it came
			{
				if (flags & FIRST_STAGE)
					input = A_DIFFUSE | B_ONE;
				else
					input = A_CURRENT | B_ONE;
				input |= flags & ALPHA_HALF ? A_ALPHA : 0;
			}
			dword group = flags & ALPHA_GROUP;
			*(dword *)((byte *)out + group) = input;
			*(dword *)((byte *)out + group + 36) = output;
			if (flags & LAST_HALF)
				break;
			flags |= LAST_HALF | ALPHA_GROUP | ALPHA_HALF;
			argument0 = states[TS_ALPHA_ARGUMENT_0];
			argument1 = states[TS_ALPHA_ARGUMENT_1];
			argument2 = states[TS_ALPHA_ARGUMENT_2];
			operation = states[TS_ALPHA_OPERATION];
		}
		out++;
		stage++;
		if (stage == 4)
			break;
		states = g_stage_states[stage];
		operation = states[TS_COLOR_OPERATION];
		flags = stage;
	}
	while (operation != OP_DISABLE);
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
	combiners.color_inputs_method = METHOD(8, NV097_SET_COMBINER_COLOR_ICW);
	combiners.color_outputs_method = METHOD(8, NV097_SET_COMBINER_COLOR_OCW);
	combiners.alpha_inputs_method = METHOD(8, NV097_SET_COMBINER_ALPHA_ICW);
	combiners.alpha_outputs_method = METHOD(8, NV097_SET_COMBINER_ALPHA_OCW);
	push_dword *start = begin_push(device);
	push_1(start, METHOD(1, NV097_SET_COMBINER_CONTROL), count);
	memcpy((dword *)start + 2, &combiners, sizeof(combiners));
	push_dword *push = start + 38;
	if (((device->flags ^ old_flags) & DEVICE_STAGES_USE_SPECULAR) && g_render_states[RS_SPECULAR] == 0)
	{
		push_1(push, METHOD(1, NV097_SET_SPECULAR_ENABLE), device->flags >> 6 & 1);      // DEVICE_STAGES_USE_SPECULAR
		push += 2;
	}
	device->put = push;
	if ((device->flags | old_flags) & DEVICE_BUMP_STAGES)
		changed |= CHANGED_TEXTURES | CHANGED_TEXTURE_PROGRAMS;
	return changed;
}
