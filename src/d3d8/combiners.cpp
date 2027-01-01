// Turning the texture stage states into a program of the color combiners. d3d_send_combiners uses one combiner per stage it processes.
// Each has color and alpha inputs. Most operations form A * B + C * D. d3d_combiner_input makes the byte for each input.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"

// what the chip can put into a combiner
#define k_register_constant 1                   // the texture factor
#define k_register_diffuse 4
#define k_register_specular 5
#define k_register_texture 8                    // and the stage
#define k_register_current 12
#define k_register_temporary 13
#define k_no_texture 0xffffffff

// Turns an argument of a texture stage into an input of the combiners, a byte that is shifted to its place. `place` and `flags` are explained at
// k_input_a in d3d8_lib.h. If the argument is a texture and none is set, the highest byte of the result is k_missing_texture, which
// d3d_send_combiners looks for.
// @retail 0x403360
dword __stdcall d3d_combiner_input(dword place, dword flags, dword argument)
{
	dword input;
	switch (argument & k_argument_kind)
	{
	case _argument_texture:
	{
		dword stage = flags & k_stage_number;
		if (g_device.textures[stage] == 0)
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
		// falls through to the next case
	case _argument_diffuse:
		input = k_register_diffuse;
		break;
	default:
		NOT_REACHED;
	}
	// alpha instead of the color: k_input_alpha, k_alpha_half and k_argument_alpha are the same bit
	dword mapping = (place | flags | argument) >> 1 & 0x10;
	mapping |= ((place ^ argument) & k_input_complement) << 1;     // 1 - x; twice is nothing
	mapping |= place & k_input_signed;                             // 2 * x - 1
	return (mapping | input) << (place >> 13 & 0x78);            // the number of the input, bits 16 and 17 of `place`, times 8: D is the lowest byte
}

#define k_combiner_count 8                      // available on the chip, one used per stage processed

struct s_combiners           // what goes into the push buffer: four commands with a value for each combiner
{
	dword color_inputs_header;
	dword color_inputs[k_combiner_count];
	dword color_outputs_header;
	dword color_outputs[k_combiner_count];
	dword alpha_inputs_header;
	dword alpha_inputs[k_combiner_count];
	dword alpha_outputs_header;
	dword alpha_outputs[k_combiner_count];
};
CHECK_SIZE(s_combiners, 0x90);

#define k_group_dwords (1 + k_combiner_count)   // a group in s_combiners: the header of the command and its values

// finished inputs. A can be the diffuse color or the result so far, with k_a_alpha its alpha. The others are constants: an input that is 0, read as 1
// - x, is 1, and read as 2 * x - 1 it is -1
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

// more bits of `flags`, besides those that d3d_combiner_input looks at
#define k_alpha_group (2 * k_group_dwords * sizeof(dword))      // the distance in bytes from the values for the color to those for alpha: 0x48
#define k_last_half 0x80                        // the stage is complete after this half

// Turns the texture stage states into a program of the color combiners and sends it. If the new program or the one before has a bump operation, the
// textures and their programs have to be sent again too: returns `changed` with the bits for these. With a pixel shader it does nothing and returns
// `changed` as it is.
//
// The outer loop goes from stage to stage until one has no color operation. The inner loop runs twice for each: for the color, then for alpha. Its
// switch turns the operation into the four inputs of the combiner and says where the result goes; behind it both are stored. A dot product needs
// only one pass, because the chip puts its result into alpha as well; so does a first stage without an operation, which passes the diffuse color on.
// At `finish` the combiners that are not used are cleared and everything goes into the push buffer.
// @retail 0x403400
dword __stdcall d3d_send_combiners(s_device *device, dword changed)
{
	if (device->pixel_shader != 0)
		return changed;
	// Rebuild the stage flags as the inputs are chosen. Keep the old flags to see what else needs updating.
	dword old_flags = device->flags;
	device->flags &= ~(k_device_bump_stages | k_device_stages_use_specular);
	dword first = 0;
	if (g_render_states[_rs_point_sprite] != 0)
		first = k_stage_count - 1;      // a point sprite has only the last stage
	s_combiners combiners;
	// the color input of the current combiner. Its output and its two values for alpha stand in the next groups, each k_group_dwords further on
	dword *color_input = combiners.color_inputs;
	dword stage = first;
	dword flags = first | k_first_stage;
	const dword *states = g_stage_states[first];
	dword operation = states[_ts_color_operation];
	// Stop at the first disabled color stage. Even a disabled first stage has to pass the diffuse color on.
	do
	{
		dword argument0 = states[_ts_color_argument_0];
		dword argument1 = states[_ts_color_argument_1];
		dword argument2 = states[_ts_color_argument_2];
		dword usual_output = states[_ts_result] == _argument_temporary ? k_output_temporary : k_output_current;
		// Build the color half first. Skip the alpha pass when the color operation supplies both.
		for (;;)
		{
			dword output = usual_output;
			dword input, blend_argument, place, part;
			switch (operation)
			{
			case _op_disable:
				if (flags & k_first_stage)
				{
					dword alpha = flags & k_alpha_half;
					input = alpha << 23 | k_a_diffuse | k_b_one;      // in the half for alpha that sets k_a_alpha
					if (alpha == 0)
					{
						color_input[0] = input;
						color_input[k_group_dwords] = output;
						color_input[2 * k_group_dwords] = input | k_a_alpha;
						color_input[3 * k_group_dwords] = output;
						color_input++;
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
				input = d3d_combiner_input(k_input_a, flags, argument1) | k_b_one;
				break;
			case _op_argument_2:
				input = d3d_combiner_input(k_input_d, flags, argument2) | k_c_one;
				break;
			case _op_modulate_4x:
				output |= k_output_four_times;
				goto modulate;
			case _op_modulate_2x:
				output |= k_output_twice;
				// falls through to the next case
			case _op_modulate:
modulate:
				// The fourfold scale joins the other two here to form the same product.
				part = d3d_combiner_input(k_input_a, flags, argument1);
				input = part | d3d_combiner_input(k_input_b, flags, argument2);
				break;
			case _op_add_signed_2x:
				output |= k_output_twice | k_output_minus_half;
				// falls through to the next case
			case _op_add_signed:
				output |= k_output_minus_half;
				// falls through to the next case
			case _op_add:
				part = d3d_combiner_input(k_input_a, flags, argument1) | k_b_one | k_c_one;
				input = part | d3d_combiner_input(k_input_d, flags, argument2);
				break;
			case _op_subtract:
				part = d3d_combiner_input(k_input_a, flags, argument1) | k_b_one | k_c_minus_one;
				input = part | d3d_combiner_input(k_input_d, flags, argument2);
				break;
			case _op_add_smooth:
				part = d3d_combiner_input(k_input_a, flags, argument1) | k_b_one;
				part |= d3d_combiner_input(k_input_c | k_input_complement, flags, argument1);
				input = part | d3d_combiner_input(k_input_d, flags, argument2);
				break;
			// Weight the two arguments by one alpha and its complement.
			case _op_blend_diffuse_alpha:
			case _op_blend_current_alpha:
			case _op_blend_texture_alpha:
			case _op_blend_factor_alpha:
				blend_argument = operation - _op_blend_diffuse_alpha;      // the operations are in the order of _argument_diffuse and the three after it
				part = d3d_combiner_input(k_input_a, flags, argument1);
				part |= d3d_combiner_input(k_input_b | k_input_alpha, flags, blend_argument);
				part |= d3d_combiner_input(k_input_c | k_input_alpha | k_input_complement, flags, blend_argument);
				input = part | d3d_combiner_input(k_input_d, flags, argument2);
				break;
			case _op_blend_texture_alpha_premultiplied:
				part = d3d_combiner_input(k_input_a, flags, argument1) | k_b_one;
				part |= d3d_combiner_input(k_input_c | k_input_alpha | k_input_complement, flags, _argument_texture);
				input = part | d3d_combiner_input(k_input_d, flags, argument2);
				break;
			case _op_premodulate:
				if (flags & k_first_stage)
				{
					part = d3d_combiner_input(k_input_a, flags, argument1);
					part |= d3d_combiner_input(k_input_b, flags, _argument_texture);
				}
				else
				{
					part = d3d_combiner_input(k_input_a, flags, argument1);
					part |= k_b_one;
				}
				input = part;
				break;
			case _op_modulate_alpha_add_color:
				part = d3d_combiner_input(k_input_a, flags, argument1) | k_b_one;
				part |= d3d_combiner_input(k_input_c | k_input_alpha, flags, argument1);
				input = part | d3d_combiner_input(k_input_d, flags, argument2);
				break;
			case _op_modulate_color_add_alpha:
				place = k_input_a;
				goto add_alpha;
			case _op_modulate_inverse_alpha_add_color:
				part = d3d_combiner_input(k_input_a, flags, argument1) | k_b_one;
				part |= d3d_combiner_input(k_input_c | k_input_alpha | k_input_complement, flags, argument1);
				input = part | d3d_combiner_input(k_input_d, flags, argument2);
				break;
			case _op_modulate_inverse_color_add_alpha:
				place = k_input_a | k_input_complement;
add_alpha:
				// Plain and inverted color both use the first argument's alpha for the addition.
				part = d3d_combiner_input(place, flags, argument1);
				part |= d3d_combiner_input(k_input_b, flags, argument2);
				input = part | d3d_combiner_input(k_input_c | k_input_alpha, flags, argument1) | k_d_one;
				break;
			case _op_bump:
			case _op_bump_luminance:
				input = d3d_combiner_input(k_input_a, flags, _argument_current) | k_b_one;
				device->flags |= k_device_bump_stages;
				break;
			case _op_dot_product:
				// The dot product also supplies alpha, so clear the separate alpha operation.
				part = d3d_combiner_input(k_input_a | k_input_signed, flags, argument1);
				input = part | d3d_combiner_input(k_input_b | k_input_signed, flags, argument2);
				output = (usual_output | k_output_dot_product) >> 4;
				color_input[2 * k_group_dwords] = 0;
				color_input[3 * k_group_dwords] = 0;
				flags |= k_last_half;
				break;
			case _op_multiply_add:
				part = d3d_combiner_input(k_input_a, flags, argument0) | k_b_one;
				part |= d3d_combiner_input(k_input_c, flags, argument1);
				input = part | d3d_combiner_input(k_input_d, flags, argument2);
				break;
			case _op_interpolate:
				{
				dword first_three = d3d_combiner_input(k_input_a, flags, argument0);      // not `part`, only for the compiler
				first_three |= d3d_combiner_input(k_input_b, flags, argument1);
				first_three |= d3d_combiner_input(k_input_c | k_input_complement, flags, argument0);
				input = first_three | d3d_combiner_input(k_input_d, flags, argument2);
				}
				break;
			default:
				NOT_REACHED;
			}
			// a texture that is not set: the diffuse color, or the result so far, goes on instead; `output` still counts
			if ((input & k_missing_texture) == k_missing_texture)
			{
				if (flags & k_first_stage)
					input = k_a_diffuse | k_b_one;
				else
					input = k_a_current | k_b_one;
				input |= flags & k_alpha_half ? k_a_alpha : 0;
			}
			// store it; after the color the same for alpha
			dword group = flags & k_alpha_group;
			*(dword *)((byte *)color_input + group) = input;
			*(dword *)((byte *)color_input + group + k_group_dwords * 4) = output;
			if (flags & k_last_half)
				break;
			flags |= k_last_half | k_alpha_group | k_alpha_half;
			argument0 = states[_ts_alpha_argument_0];
			argument1 = states[_ts_alpha_argument_1];
			argument2 = states[_ts_alpha_argument_2];
			operation = states[_ts_alpha_operation];
		}
		color_input++;
		stage++;
		if (stage == k_stage_count)
			break;
		states = g_stage_states[stage];
		operation = states[_ts_color_operation];
		flags = stage;
	}
	while (operation != _op_disable);
finish:
	// The diffuse pass and the last active stage both leave color_input at the first slot to clear.
	dword count = stage - first;
	dword i = k_combiner_count - count;
	do
	{
		color_input[0] = 0;
		color_input[k_group_dwords] = 0;
		color_input[2 * k_group_dwords] = 0;
		color_input[3 * k_group_dwords] = 0;
		color_input++;
	}
	while (--i != 0);
	// Send the active count followed by all four groups, including the cleared slots.
	combiners.color_inputs_header = METHOD(k_combiner_count, NV097_SET_COMBINER_COLOR_ICW);
	combiners.color_outputs_header = METHOD(k_combiner_count, NV097_SET_COMBINER_COLOR_OCW);
	combiners.alpha_inputs_header = METHOD(k_combiner_count, NV097_SET_COMBINER_ALPHA_ICW);
	combiners.alpha_outputs_header = METHOD(k_combiner_count, NV097_SET_COMBINER_ALPHA_OCW);
	push_dword *start = begin_push(device);
	push_1(start, METHOD(1, NV097_SET_COMBINER_CONTROL), count);
	memcpy((dword *)start + 2, &combiners, sizeof(combiners));
	push_dword *push = start + 2 + sizeof(combiners) / 4;
	// follow changes in the stages' use of specular color unless the title has enabled it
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
