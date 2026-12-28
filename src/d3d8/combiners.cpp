// Turning the texture stage states into a program of the color combiners. Each stage becomes one combiner, which has a half for the color and one
// for alpha and makes A * B + C * D out of four inputs.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"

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
CHECK_SIZE(s_combiners, 0x90);

// the place of an input, for d3d_combiner_input, and how it is read
#define A 0x30000
#define B 0x20000
#define C 0x10000
#define D 0
#define k_complement 0x10
#define ALPHA 0x20
#define k_signed 0x40

// inputs that are numbers: nothing, read as 1 - x or 2 * x - 1
#define k_a_diffuse 0x4000000
#define k_a_current 0xc000000
#define k_a_alpha 0x10000000
#define k_b_one 0x200000
#define k_c_one 0x2000
#define k_c_minus_one 0x4000
#define k_d_one 0x20

// outputs: where the sum goes, and what is done to it before
#define k_output_current 0xc00
#define k_output_temporary 0xd00
#define k_output_minus_half 0x8000
#define k_output_twice 0x10000
#define k_output_four_times 0x20000
#define k_output_dot_product 0x820000           // shifted right by 4: the output is that of A * B, a dot product, and goes to alpha as well

// `flags`: the number of the stage and
#define k_first_stage 0x10
#define k_alpha_half 0x20
#define k_alpha_group 0x48                      // the distance from the values for the color to those for alpha
#define k_last_half 0x80

// Turns the texture stage states into a program of the color combiners and sends it, if there is no pixel shader. Returns
// `changed` with the bits of what has to be sent because of that; with a pixel shader it does nothing and returns `changed` as it is.
// @retail 0x403400
dword __stdcall d3d_send_combiners(s_device *device, dword changed)
{
	if (device->pixel_shader != 0)
		return changed;
	dword old_flags = device->flags;
	device->flags &= ~(k_device_bump_stages | k_device_stages_use_specular);
	dword first = 0;
	if (g_render_states[_rs_point_sprite] != 0)
		first = 3;      // a point sprite has only the last stage
	s_combiners combiners;
	dword *out = combiners.color_inputs;
	dword stage = first;
	dword flags = first | k_first_stage;
	const dword *states = g_stage_states[first];
	dword operation = states[_ts_color_operation];
	do
	{
		dword argument0 = states[_ts_color_argument_0];
		dword argument1 = states[_ts_color_argument_1];
		dword argument2 = states[_ts_color_argument_2];
		dword usual_output = states[_ts_result] == _argument_temporary ? k_output_temporary : k_output_current;
		for (;;)
		{
			dword output = usual_output;
			dword input, more, part;
			switch (operation)
			{
			case _op_disable:
				if (flags & k_first_stage)
				{
					dword alpha = flags & k_alpha_half;
					input = alpha << 23 | k_a_diffuse | k_b_one;
					if (alpha == 0)
					{
						out[0] = input;      // the groups are nine dwords apart
						out[9] = output;
						out[18] = input | k_a_alpha;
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
			case _op_argument_1:
				input = d3d_combiner_input(A, flags, argument1) | k_b_one;
				break;
			case _op_argument_2:
				input = d3d_combiner_input(D, flags, argument2) | k_c_one;
				break;
			case _op_modulate_4x:
				output |= k_output_four_times;
				goto modulate;
			case _op_modulate_2x:
				output |= k_output_twice;
			case _op_modulate:
modulate:
				part = d3d_combiner_input(A, flags, argument1);
				input = part | d3d_combiner_input(B, flags, argument2);
				break;
			case _op_add_signed_2x:
				output |= k_output_twice | k_output_minus_half;
			case _op_add_signed:
				output |= k_output_minus_half;
			case _op_add:
				part = d3d_combiner_input(A, flags, argument1) | k_b_one | k_c_one;
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case _op_subtract:
				part = d3d_combiner_input(A, flags, argument1) | k_b_one | k_c_minus_one;
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case _op_add_smooth:
				part = d3d_combiner_input(A, flags, argument1) | k_b_one;
				part |= d3d_combiner_input(C | k_complement, flags, argument1);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case _op_blend_diffuse_alpha:
			case _op_blend_current_alpha:
			case _op_blend_texture_alpha:
			case _op_blend_factor_alpha:
				more = operation - _op_blend_diffuse_alpha;      // _argument_diffuse, _argument_current, _argument_texture, _argument_factor
				part = d3d_combiner_input(A, flags, argument1);
				part |= d3d_combiner_input(B | ALPHA, flags, more);
				part |= d3d_combiner_input(C | ALPHA | k_complement, flags, more);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case _op_blend_texture_alpha_premultiplied:
				part = d3d_combiner_input(A, flags, argument1) | k_b_one;
				part |= d3d_combiner_input(C | ALPHA | k_complement, flags, _argument_texture);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case _op_premodulate:
				if (flags & k_first_stage)
				{
					part = d3d_combiner_input(A, flags, argument1);
					part |= d3d_combiner_input(B, flags, _argument_texture);
				}
				else
				{
					part = d3d_combiner_input(A, flags, argument1);
					part |= k_b_one;
				}
				input = part;
				break;
			case _op_modulate_alpha_add_color:
				part = d3d_combiner_input(A, flags, argument1) | k_b_one;
				part |= d3d_combiner_input(C | ALPHA, flags, argument1);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case _op_modulate_color_add_alpha:
				more = A;
				goto add_alpha;
			case _op_modulate_inverse_alpha_add_color:
				part = d3d_combiner_input(A, flags, argument1) | k_b_one;
				part |= d3d_combiner_input(C | ALPHA | k_complement, flags, argument1);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case _op_modulate_inverse_color_add_alpha:
				more = A | k_complement;
add_alpha:
				part = d3d_combiner_input(more, flags, argument1);
				part |= d3d_combiner_input(B, flags, argument2);
				input = part | d3d_combiner_input(C | ALPHA, flags, argument1) | k_d_one;
				break;
			case _op_bump:
			case _op_bump_luminance:
				input = d3d_combiner_input(A, flags, _argument_current) | k_b_one;
				device->flags |= k_device_bump_stages;
				break;
			case _op_dot_product:
				part = d3d_combiner_input(A | k_signed, flags, argument1);
				input = part | d3d_combiner_input(B | k_signed, flags, argument2);
				output = (usual_output | k_output_dot_product) >> 4;
				out[18] = 0;
				out[27] = 0;
				flags |= k_last_half;
				break;
			case _op_multiply_add:
				part = d3d_combiner_input(A, flags, argument0) | k_b_one;
				part |= d3d_combiner_input(C, flags, argument1);
				input = part | d3d_combiner_input(D, flags, argument2);
				break;
			case _op_interpolate:
				{
				dword sum = d3d_combiner_input(A, flags, argument0);
				sum |= d3d_combiner_input(B, flags, argument1);
				sum |= d3d_combiner_input(C | k_complement, flags, argument0);
				input = sum | d3d_combiner_input(D, flags, argument2);
				}
				break;
			default:
				__assume(0);
			}
			if ((input & 0xff000000) == 0xff000000)      // a texture that is not set: the color goes on as it came
			{
				if (flags & k_first_stage)
					input = k_a_diffuse | k_b_one;
				else
					input = k_a_current | k_b_one;
				input |= flags & k_alpha_half ? k_a_alpha : 0;
			}
			dword group = flags & k_alpha_group;
			*(dword *)((byte *)out + group) = input;
			*(dword *)((byte *)out + group + 36) = output;
			if (flags & k_last_half)
				break;
			flags |= k_last_half | k_alpha_group | k_alpha_half;
			argument0 = states[_ts_alpha_argument_0];
			argument1 = states[_ts_alpha_argument_1];
			argument2 = states[_ts_alpha_argument_2];
			operation = states[_ts_alpha_operation];
		}
		out++;
		stage++;
		if (stage == 4)
			break;
		states = g_stage_states[stage];
		operation = states[_ts_color_operation];
		flags = stage;
	}
	while (operation != _op_disable);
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
	if (((device->flags ^ old_flags) & k_device_stages_use_specular) && g_render_states[_rs_specular] == 0)
	{
		push_1(push, METHOD(1, NV097_SET_SPECULAR_ENABLE), device->flags >> 6 & 1);      // k_device_stages_use_specular
		push += 2;
	}
	device->put = push;
	if ((device->flags | old_flags) & k_device_bump_stages)
		changed |= k_changed_textures | k_changed_texture_programs;
	return changed;
}
