// Sending the state that was only marked (k_changed_ bits in g_changes) until the next draw: points, texture programs and filters, fog, lights,
// matrices, addresses of the vertex streams. Begin near the end: with d3d_send_changes, which calls the function for each marked kind of state, and
// d3d_send_changes_and_streams, which every draw from vertex streams calls (D3DDevice_Begin, whose vertices come one by one, needs only the first).
// The functions d3d_push_.. write at the place that they get and return the next free one; those that send one kind of state take room and store
// `put` themselves.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"

void __stdcall d3d_normalize(float *vector);                                           // math.cpp
float __stdcall d3d_inverse_square_root(float value);                                  // math.cpp
void __stdcall d3d_transform_vector(float *result, const float *vector, float w, const float *matrix);    // math.cpp
dword __stdcall d3d_invert_matrix(float *result, const float *matrix, dword exact);    // math.cpp
void __stdcall d3d_specular_factors(float power, float *offset, float *slope);         // math.cpp
#define k_largest_point 0x1ff       // eighths of a pixel, the 9 bits that the chip has for it

// Sends the size of points, and with _rs_point_scale how it falls with the distance: by the title's three factors a, b and c.
// @retail 0x3ff920
void __stdcall d3d_send_points(s_device *device)
{
	push_dword *start = begin_push(device);
	push_dword *push = start;
	float least = as_float(g_render_states[_rs_point_size_least]);
	float most = as_float(g_render_states[_rs_point_size_most]);
	float size = as_float(g_render_states[_rs_point_size]);
	dword scaled = g_render_states[_rs_point_scale];
	if (scaled == 0)
	{
		// one size for all points, within the limits
		size = size * device->scale;
		if (size < least)
			size = least;
		if (size > most)
			size = most;
		if (size > 64.0f)
			size = 64.0f;
	}
	else
	{
		// three scaled factors, the difference of the limits three times, minus the lower limit divided by it, the lower limit
		float a = as_float(g_render_states[_rs_point_scale_a]);
		float b = as_float(g_render_states[_rs_point_scale_b]);
		float c = as_float(g_render_states[_rs_point_scale_c]);
		most -= least;      // from here on the difference
		float height = (float)device->viewport_height;
		float factor = most / (height * size);
		factor *= factor;
		start[0] = METHOD(8, NV097_SET_POINT_PARAMS);
		((float *)start)[1] = a * factor;
		((float *)start)[2] = b * factor;
		((float *)start)[3] = c * factor;
		dword bits = *(volatile dword *)&most;      // volatile only for the compiler: one load for all three
		start[4] = bits;
		start[5] = bits;
		start[6] = bits;
		((float *)start)[7] = -(least / most);
		((float *)start)[8] = least;
		push = start + 9;
	}
	push_2(push, METHOD(2, NV097_SET_POINT_PARAMS_ENABLE), scaled, g_render_states[_rs_point_sprite]);
	dword value = d3d_float_to_int(size * 8.0f + 0.5f);      // eighths of a pixel
	if (value > k_largest_point)
		value = k_largest_point;
	push_1(push + 3, METHOD(1, NV097_SET_POINT_SIZE), value);
	device->put = push + 5;
}

// Chooses the program of a texture stage without a pixel shader. A stage without a texture has none. After a stage with a bump operation it is the
// program for that; else the kind of the texture decides.
__forceinline void choose_program(s_device *device, dword stage, dword &program)
{
	dword control = device->texture_kinds[stage];

	program = k_program_2d;
	if (control & k_kind_none)
		program = k_program_none;
	else if (stage != 0 && g_stage_states[stage - 1][_ts_color_operation] == _op_bump)
		program = k_program_bump;
	else if (stage != 0 && g_stage_states[stage - 1][_ts_color_operation] == _op_bump_luminance)
		program = k_program_bump_luminance;
	else if (control & k_kind_cube)
		program = k_program_cube;
	else if ((control & k_kind_depth) || (control & k_header_dimensions) == k_dimensions_3)
		program = k_program_3d;
}

// Chooses the program of a texture stage with a pixel shader: the shader's own, made to fit the kind of texture that is set.
__forceinline void choose_fitting_program(s_device *device, dword programs, dword stage, dword &program)
{
	dword control = device->texture_kinds[stage];

	program = programs >> stage * k_program_bits & k_program_mask;
	if ((control & k_kind_none) && program != k_program_pass_through && program != k_program_clip_plane &&
		program != k_program_dot_depth && program != k_program_dot_product)
		program = k_program_none;
	else if (program >= k_program_2d && program <= k_program_cube)
	{
		if (control & k_kind_cube)
			program = k_program_cube;
		else if (!(control & k_kind_depth) && (control & k_header_dimensions) != k_dimensions_3)
			program = k_program_2d;
		else
			program = k_program_3d;
	}
	else if (program == k_program_dot_3d || program == k_program_dot_cube)
		program = control & k_kind_cube ? k_program_dot_cube : k_program_dot_3d;
}

// Sends which program each texture stage runs: made from the textures that are set, or those of the pixel shader, fitted to the
// textures if the shader asks for it.
// @retail 0x3ffa80
void __stdcall d3d_send_texture_programs(s_device *device)
{
	dword programs;
	if (device->pixel_shader == 0)
	{
		dword all, program;
		choose_program(device, 3, program);
		all = program;
		choose_program(device, 2, program);
		all = all << k_program_bits | program;
		choose_program(device, 1, program);
		all = all << k_program_bits | program;
		choose_program(device, 0, program);
		all = all << k_program_bits | program;
		programs = all;
	}
	else
	{
		programs = device->texture_programs;
		if (device->fits_programs != 0)
		{
			dword all, program;
			choose_fitting_program(device, programs, 3, program);
			all = program;
			choose_fitting_program(device, programs, 2, program);
			all = all << k_program_bits | program;
			choose_fitting_program(device, programs, 1, program);
			all = all << k_program_bits | program;
			choose_fitting_program(device, programs, 0, program);
			all = all << k_program_bits | program;
			programs = all;
		}
	}
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_SHADER_STAGE_PROGRAM), programs);
	device->put = push + 2;
}

// The filter for smaller pictures as NV097_SET_TEXTURE_FILTER wants it, a number from bit 16 on: by the filter within a level (k_filter_point,
// k_filter_linear), and then by the one between levels (none, k_filter_point, k_filter_linear).
extern const dword g_minification_filters[2][3];

// values of NV097_SET_TEXTURE_CONTROL0 and NV097_SET_TEXTURE_FILTER
#define k_texture_enabled 0x40000000
#define k_texture_last_level 0x3ffc0            // the limit of the level of detail: none
#define k_kernel_quincunx 0x2000
#define k_kernel_gaussian 0x4000
#define k_minify_convolution 0x70000
#define k_magnify_convolution 4                 // where 1 is k_filter_point and 2 k_filter_linear
#define k_signed_green_blue 0xc0000000

// Sends address modes, filters and level of detail of each stage that is marked in the low four bits of `changed`.
// @retail 0x3ffe00
void __stdcall d3d_send_texture_states(s_device *device, dword changed)
{
	for (dword i = 0; i < k_stage_count; i++, changed >>= 1)
	{
		if (changed & 1)
		{
			// address modes, and the control word: first level, what happens to pixels without alpha or with the color key, whether the stage is on
			const dword *states = g_stage_states[i];
			dword address = (states[_ts_address_w] << 8 | states[_ts_address_v]) << 8
				| g_render_states[_rs_wrap_0 + (states[_ts_coordinates] & k_coordinates_set)] | states[_ts_address_u];
			dword control = states[_ts_first_level] << 26 | states[_ts_alpha_kill] | states[_ts_color_key_mode] | k_texture_last_level;
			if (device->textures[i] != 0)
				control |= k_texture_enabled;
			// The chip gets minification combined with the mip filter. Anisotropic filtering in either direction makes both filters linear,
			// with the anisotropy - 1 in the control word, or point if the anisotropy is 0. A higher filter in either direction takes
			// precedence and uses convolution in both.
			dword minify = states[_ts_minify];
			dword magnify = states[_ts_magnify];
			dword kernel = k_kernel_quincunx;
			if (minify >= k_filter_anisotropic || magnify >= k_filter_anisotropic)
			{
				if (minify <= k_filter_anisotropic && magnify <= k_filter_anisotropic)
				{
					dword anisotropy = states[_ts_anisotropy];
					if (anisotropy == 0)
					{
						minify = k_filter_point;
						magnify = k_filter_point;
					}
					else
					{
						anisotropy--;
						minify = k_filter_linear;
						magnify = k_filter_linear;
					}
					control |= anisotropy << 4;
				}
				else
				{
					if (minify == k_filter_gaussian || magnify == k_filter_gaussian)
						kernel = k_kernel_gaussian;
					kernel |= k_minify_convolution;
					minify = k_filter_linear;
					magnify = k_magnify_convolution;
				}
			}
			device->texture_controls[i] = control | k_texture_enabled;
			// 13 bits, 8 of them after the point
			int detail = d3d_float_to_int((as_float(states[_ts_detail_bias]) + *(float *)&device->detail_bias) * 256.0f + 0.5f);
			if (detail < -4096)
				detail = -4096;
			else if (detail > 4095)
				detail = 4095;
			dword signs = states[_ts_color_operation] >= _op_bump ? k_signed_green_blue : states[_ts_color_signs];      // the two values of a bump map
			dword filter = g_minification_filters[minify - 1][states[_ts_mip_filter]] | detail & 0x1fff | magnify << 24 | signs | kernel;
			push_dword *push = begin_push(device);
			push_2(push, METHOD(2, NV097_SET_TEXTURE_ADDRESS) + STAGE_METHODS(i), address, control);
			push_1(push + 3, METHOD(1, NV097_SET_TEXTURE_FILTER) + STAGE_METHODS(i), filter);
			device->put = push + 5;
		}
	}
}

// The two values of the last combiner, which makes A * B + (1 - A) * C + D. The first, NV097_SET_COMBINER_SPECULAR_FOG_CW0, has the inputs for the
// color: with fog A = alpha of the fog, B = the pixel's color, C = the fog's color; without it only D = the pixel's color. The pixel's color is input
// 12, or 14 for its sum with the specular color; in B it is 16 bits higher than in D. The second, .._CW1, takes the pixel's alpha
#define k_steepest_fog 8192.0f          // for a fog that begins and ends at the same place
#define k_last_combiner_fog 0x13000300
#define k_last_combiner_alpha 0x1c80

// Sends the fog: mode, bias and scale, and the last combiner that mixes it in if there is no pixel shader with one of its own.
// @retail 0x400000
void __stdcall d3d_send_fog(s_device *device)
{
	d3d_load_pass_through_program(device);
	if (g_render_states[_rs_fog] != 0)
	{
		dword mode = g_render_states[_rs_fog_mode];
		float start = as_float(g_render_states[_rs_fog_start]);
		float end = as_float(g_render_states[_rs_fog_end]);
		float density = as_float(g_render_states[_rs_fog_density]);
		// bias and scale by the formula of the title
		dword source = (g_render_states[_rs_fog_by_range] == 0) + 1;      // 0 = the alpha of the specular color, 1 = distance, 2 = depth
		dword formula;
		float bias, scale;
		if (mode == k_fog_from_vertex)      // Vertex fog takes its factor directly from the specular alpha.
		{
			bias = 1.0f;
			scale = 1.0f;
			formula = NV097_SET_FOG_MODE_V_LINEAR;
			source = 0;
		}
		else if (mode == k_fog_linear)
		{
			float slope = end != start ? 1.0f / (end - start) : k_steepest_fog;
			formula = NV097_SET_FOG_MODE_V_LINEAR;
			bias = end * slope + 1.0f;
			scale = -slope;
		}
		else
		{
			if (mode == k_fog_exp)      // Exponential fog uses density in place of the start and end distances.
			{
				bias = 1.5f;
				formula = NV097_SET_FOG_MODE_V_EXP;
				scale = density * -0.090168074f;      // - 1 / (2 * ln 256)
			}
			else
			{
				bias = 1.5f;
				formula = NV097_SET_FOG_MODE_V_EXP2;
				scale = density * -0.212330028f;      // - 1 / (2 * sqrt(ln 256))
			}
		}
		push_dword *push = begin_push(device);      // Send the formula and its parameters together.
		push_2(push, METHOD(2, NV097_SET_FOG_GEN_MODE), source, 1);
		push_1(push + 3, METHOD(1, NV097_SET_FOG_MODE), formula);
		push[5] = METHOD(3, NV097_SET_FOG_PARAMS);
		((float *)push)[6] = bias;
		((float *)push)[7] = scale;
		push[8] = 0;
		if (device->pixel_shader != 0 && device->final_combiner != 0)      // Keep the shader's own blend if it supplies one.
			device->put = push + 9;
		else
		{
			push_2(push + 9, METHOD(2, NV097_SET_COMBINER_SPECULAR_FOG_CW0), g_render_states[_rs_specular] != 0
				? k_last_combiner_fog | 0xe0000 : k_last_combiner_fog | 0xc0000, k_last_combiner_alpha);
			device->put = push + 12;
		}
	}
	else
	{
		push_dword *push = begin_push(device);      // Restore the ordinary blend unless the shader supplies it.
		push_1(push, METHOD(1, NV097_SET_FOG_ENABLE), 0);
		if (device->pixel_shader != 0 && device->final_combiner != 0)
			device->put = push + 2;
		else
		{
			push_2(push + 2, METHOD(2, NV097_SET_COMBINER_SPECULAR_FOG_CW0), (g_render_states[_rs_specular] != 0) * 2 + 12, k_last_combiner_alpha);
			device->put = push + 5;
		}
	}
}

// Returns which colors of the material come from the vertex, two bits for each color. Colors that the vertices do not have are
// left out.
// @retail 0x4005c0
dword __stdcall d3d_color_sources()
{
	dword sources = 0;
	if (g_render_states[_rs_color_vertex] != 0)
	{
		sources = g_render_states[_rs_back_specular_source];
		sources = sources << 2 | g_render_states[_rs_back_diffuse_source];
		sources = sources << 2 | g_render_states[_rs_back_ambient_source];
		sources = sources << 2 | g_render_states[_rs_back_emissive_source];
		sources = sources << 2 | g_render_states[_rs_specular_source];
		sources = sources << 2 | g_render_states[_rs_diffuse_source];
		sources = sources << 2 | g_render_states[_rs_ambient_source];
		sources = sources << 2 | g_render_states[_rs_emissive_source];
		const s_shader *shader = g_current_device->vertex_shader;
		if (!(shader->flags & k_shader_diffuse))
			sources &= ~0x55;      // 1 = the diffuse, 2 = the specular color of the vertex
		if (!(shader->flags & k_shader_specular))
			sources &= ~0xaa;
		if (!(shader->flags & k_shader_back_diffuse))
			sources &= ~0x5500;
		if (!(shader->flags & k_shader_back_specular))
			sources &= ~0xaa00;
	}
	return sources;
}

struct s_light                // the fields through phi are the public D3DLIGHT8
{
	dword kind;               // k_light_
	float diffuse[4], specular[4], ambient[4];
	float position[3], direction[3];
	float range, falloff;
	float attenuation[3];
	float theta, phi;
	dword unused_68;
	float back_direction[3];  // against the direction of the light
	float spot_falloff[3];
	float cone_scale, cone_offset;
};
CHECK_SIZE(s_light, 0x8c);

#define k_light_methods 128     // from the method for one light to that for the next one of the same kind
#define k_light_spot 2          // the public D3DLIGHTTYPE numbers; 1 = a point
#define k_light_directional 3

// which colors come from the vertex, for one side: see d3d_color_sources
#define k_sources_emissive 3
#define k_sources_ambient 0xc
#define k_sources_diffuse 0x30
#define k_sources_specular 0xc0

// Writes the colors of a light, multiplied with those of the material where these do not come from the vertex; with two-sided
// lighting for both sides. Returns the next free place.
// @retail 0x400660
push_dword *__stdcall d3d_push_light_colors(push_dword *push, const s_light *light, dword sources, dword index)
{
	dword sides = g_render_states[_rs_two_sided];
	s_device *device = g_current_device;
	const s_material *material = &device->materials[0];
	push[0] = (index + (METHOD(9, NV097_SET_LIGHT_AMBIENT_COLOR) >> 7)) << 7;      // 128 bytes for each light, 64 for its back colors
	for (;;)      // the front, then the back if it is lit too
	{
		if (!(sources & k_sources_ambient))
		{
			((float *)push)[1] = material->ambient[0] * light->ambient[0];
			((float *)push)[2] = material->ambient[1] * light->ambient[1];
			((float *)push)[3] = material->ambient[2] * light->ambient[2];
		}
		else
		{
			((float *)push)[1] = light->ambient[0];
			((float *)push)[2] = light->ambient[1];
			((float *)push)[3] = light->ambient[2];
		}
		if (!(sources & k_sources_diffuse))
		{
			((float *)push)[4] = material->diffuse[0] * light->diffuse[0];
			((float *)push)[5] = material->diffuse[1] * light->diffuse[1];
			((float *)push)[6] = material->diffuse[2] * light->diffuse[2];
		}
		else
		{
			((float *)push)[4] = light->diffuse[0];
			((float *)push)[5] = light->diffuse[1];
			((float *)push)[6] = light->diffuse[2];
		}
		if (!(sources & k_sources_specular))
		{
			((float *)push)[7] = material->specular[0] * light->specular[0];
			((float *)push)[8] = material->specular[1] * light->specular[1];
			((float *)push)[9] = material->specular[2] * light->specular[2];
		}
		else
		{
			((float *)push)[7] = light->specular[0];
			((float *)push)[8] = light->specular[1];
			((float *)push)[9] = light->specular[2];
		}
		push += 10;
		if (sides-- == 0)
			break;
		push[0] = (index + (METHOD(9, NV097_SET_BACK_LIGHT_AMBIENT_COLOR) >> 6)) << 6;
		sources >>= 8;
		material = &device->materials[1];
	}
	return push;
}

// Writes the numbers that stand for the material's specular power, for each side. Returns the next free place.
// @retail 0x400900
push_dword *__stdcall d3d_push_specular(push_dword *push)
{
	s_device *device = g_current_device;
	dword sides = g_render_states[_rs_two_sided];
	float offset, slope, half_offset, half_slope;
	float power = device->materials[0].power;
	// three numbers for the power, then for half of it: the third is the constant below the line in the fraction of d3d_specular_factors
	push[0] = METHOD(6, NV097_SET_SPECULAR_PARAMS);
	d3d_specular_factors(power, &offset, &slope);
	d3d_specular_factors(power * 0.5f, &half_offset, &half_slope);
	((float *)push)[1] = offset;
	((float *)push)[2] = slope;
	((float *)push)[3] = offset + 1.0f - slope;
	((float *)push)[4] = half_offset;
	((float *)push)[5] = half_slope;
	((float *)push)[6] = half_offset + 1.0f - half_slope;
	push += 7;
	while (sides != 0)      // once at most
	{
		sides--;
		power = device->materials[1].power;
		push[0] = METHOD(6, NV097_SET_SPECULAR_PARAMS_BACK);
		d3d_specular_factors(power, &offset, &slope);
		d3d_specular_factors(power * 0.5f, &half_offset, &half_slope);
		((float *)push)[1] = offset;
		((float *)push)[2] = slope;
		((float *)push)[3] = offset + 1.0f - slope;
		push += 7;      // here and not at the end, only for the compiler
		((float *)push)[-3] = half_offset;
		((float *)push)[-2] = half_slope;
		((float *)push)[-1] = half_offset + 1.0f - half_slope;
	}
	return push;
}

// Writes the ambient light, the glow of the material and its diffuse alpha for the front. With two-sided lighting it does the same
// for the back. Returns the next free place.
// @retail 0x400750
push_dword *__stdcall d3d_push_ambient(push_dword *push, dword sources)
{
	dword sides = g_render_states[_rs_two_sided];
	const s_material *material = &g_current_device->materials[0];
	dword color = g_render_states[_rs_ambient];
	dword base_header = METHOD(3, NV097_SET_SCENE_AMBIENT_COLOR), factor_header = METHOD(3, NV097_SET_MATERIAL_EMISSION);
	dword alpha_header = METHOD(1, NV097_SET_MATERIAL_ALPHA);
	for (;;)      // the front, then the back if it is lit too
	{
		float red = (float)(color >> 16 & 0xff);
		float green = (float)(color >> 8 & 0xff);
		float blue = (float)(color & 0xff);
		red *= 0.003921569f;      // 1 / 255
		green *= 0.003921569f;
		blue *= 0.003921569f;
		float factor_red, factor_green, factor_blue;
		// The chip adds a constant color to the vertex color times a factor. If the vertex supplies ambient color the factor is the light.
		// Otherwise the factor is 1 if the vertex supplies the glow, 0 if neither.
		if (sources & k_sources_ambient)
		{
			factor_red = red;
			factor_green = green;
			factor_blue = blue;
			red = material->emissive[0];
			green = material->emissive[1];
			blue = material->emissive[2];
		}
		else if (sources & k_sources_emissive)
		{
			red = red * material->ambient[0];
			green = green * material->ambient[1];
			blue = blue * material->ambient[2];
			factor_red = 1.0f;
			factor_green = 1.0f;
			factor_blue = 1.0f;
		}
		else
		{
			red = red * material->ambient[0];
			green = green * material->ambient[1];
			blue = blue * material->ambient[2];
			red += material->emissive[0];
			green += material->emissive[1];
			blue += material->emissive[2];
			factor_red = 0.0f;
			factor_green = 0.0f;
			factor_blue = 0.0f;
		}
		push[0] = base_header;
		((float *)push)[1] = red;
		((float *)push)[2] = green;
		((float *)push)[3] = blue;
		push[4] = factor_header;
		((float *)push)[5] = factor_red;
		((float *)push)[6] = factor_green;
		((float *)push)[7] = factor_blue;
		push[8] = alpha_header;
		((float *)push)[9] = material->diffuse[3];
		push += 10;
		if (sides-- == 0)
			break;
		sources >>= 8;
		material = &g_current_device->materials[1];
		color = g_render_states[_rs_back_ambient];
		base_header = METHOD(3, NV097_SET_BACK_SCENE_AMBIENT_COLOR);
		factor_header = METHOD(3, NV097_SET_BACK_MATERIAL_EMISSION);
		alpha_header = METHOD(1, NV097_SET_BACK_MATERIAL_ALPHA);
	}
	return push;
}

// NV097_SET_LIGHT_CONTROL
#define k_light_control_separate_specular 1
#define k_light_control_local_eye 0x10000
#define k_light_control_alpha 0x20000           // the specular color keeps its own alpha

// Stores what was written until now as `put`, and returns room for the next light.
__forceinline push_dword *next_push(s_device *device, push_dword *push)
{
	device->put = push;
	return begin_push(device);
}

__forceinline void push_float(push_dword *push, dword header, float a) { push[0] = header; ((float *)push)[1] = a; }

// Writes three floats. `volatile` here and below is only for the compiler: it keeps the order of loads and stores.
__forceinline void push_3_floats(push_dword *push,
	const float *v) { ((volatile float *)push)[0] = v[0]; ((volatile float *)push)[1] = v[1]; ((volatile float *)push)[2] = v[2]; }

// Writes the switches of lighting and the material, and moves `push` on.
__forceinline void push_lighting(push_dword *&push, s_device *device)
{
	dword specular = g_render_states[_rs_specular] != 0 || (device->flags & k_device_stages_use_specular) ? 1 : 0;
	// uses_fixed_pipeline, but written out: with a call of it the compiler does the tests in another order
	if (!(device->vertex_shader->flags & (k_shader_transformed | k_shader_program)) && g_render_states[_rs_lighting] != 0
		&& (device->constant_mode & ~k_constants_no_viewport) != k_constants_all)
	{
		dword control = k_light_control_separate_specular;
		if (specular != 0)
		{
			if (g_render_states[_rs_local_viewer] != 0 && device->light_kinds != 0)
				control = k_light_control_separate_specular | k_light_control_local_eye;
			push = d3d_push_specular(push);
		}
		push_1(push, METHOD(1, NV097_SET_LIGHT_CONTROL), control);
		push_1(push + 2, METHOD(1, NV097_SET_LIGHTING_ENABLE), 1);
		push_1(push + 4, METHOD(1, NV097_SET_SPECULAR_ENABLE), 1);
		dword sources = d3d_color_sources();
		device->color_sources = sources;
		push_1(push + 6, METHOD(1, NV097_SET_COLOR_MATERIAL), sources);
		push = d3d_push_ambient(push + 8, sources);
	}
	else
	{
		push_1(push, METHOD(1, NV097_SET_LIGHTING_ENABLE), 0);
		push_1(push + 2, METHOD(1, NV097_SET_SPECULAR_ENABLE), specular);
		push_1(push + 4, METHOD(1, NV097_SET_LIGHT_CONTROL), k_light_control_separate_specular | k_light_control_alpha);
		push += 6;
	}
}

// Writes the cone of the spotlight `i`: how it falls toward the edge, and its axis. Moves `push` on. `direction` is a
// variable of the caller's for the axis, only for its place on the stack.
__forceinline void push_cone(push_dword *&push, s_device *device, const s_light *light, dword i, float *direction)
{
	d3d_transform_vector(direction, light->back_direction, 0.0f, device->matrices[k_matrix_view]);
	float scale = d3d_inverse_square_root(direction[2] * direction[2] + direction[1] * direction[1] + direction[0] * direction[0])
		* light->cone_scale;
	push[0] = METHOD(7, NV097_SET_LIGHT_SPOT_FALLOFF) + i * k_light_methods;
	push[1] = *(const dword *)&light->spot_falloff[0];
	push[2] = *(const dword *)&light->spot_falloff[1];
	push[3] = *(const dword *)&light->spot_falloff[2];
	{
		const volatile float *v = direction;
		((volatile float *)push)[4] = v[0] * scale;
		((volatile float *)push)[5] = v[1] * scale;
		((volatile float *)push)[6] = direction[2] * scale;
	}
	push[7] = *(const dword *)&light->cone_offset;
	push += 8;
}

// Writes where the light `i` is, how far it reaches, and how it falls with the distance. Moves `push` on.
__forceinline void push_position(push_dword *&push, s_device *device, const s_light *light, dword i)
{
	float position[3];
	push_float(push, METHOD(1, NV097_SET_LIGHT_LOCAL_RANGE) + i * k_light_methods, light->range);
	d3d_transform_vector(position, light->position, 1.0f, device->matrices[k_matrix_view]);
	push[2] = METHOD(6, NV097_SET_LIGHT_LOCAL_POSITION) + i * k_light_methods;
	{
		const volatile float *v = position;
		((volatile float *)push)[3] = v[0];
		((volatile float *)push)[4] = v[1];
		((volatile float *)push)[5] = v[2];
	}
	push[6] = *(const dword *)&light->attenuation[0];
	push[7] = *(const dword *)&light->attenuation[1];
	push[8] = *(const dword *)&light->attenuation[2];
	push += 9;
}

// Sends the lighting switches and material if marked, then each marked light. With k_changed_light_colors it also sends the colors
// of the other lights. A directional light has a direction and the direction halfway to the viewer, every other one a position,
// a range and how it falls with the distance, and a spotlight also its cone.
// @retail 0x400a20
void __stdcall d3d_send_lights(s_device *device, dword changed)
{
	push_dword *push = begin_push(device);
	if (changed & k_changed_lighting)
		push_lighting(push, device);
	if (changed & (k_changed_lights | k_changed_light_colors))      // the lights
	{
		dword sources = device->color_sources;
		push_1(push, METHOD(1, NV097_SET_LIGHT_ENABLE_MASK), device->light_kinds);
		push += 2;
		for (dword i = 0; i < k_light_count; i++)
		{
			const s_light *light = device->lights[i];
			float direction[3];
			if (light == 0)
				continue;
			if (!(changed & CHANGED_LIGHT(i)))      // not this one, but maybe the material
			{
				if (changed & k_changed_light_colors)
					push = d3d_push_light_colors(next_push(device, push), light, sources, i);
				continue;
			}
			// a marked light, all of it; positions and directions are turned to those that the viewer sees
			push = d3d_push_light_colors(next_push(device, push), light, sources, i);
			if (light->kind == k_light_directional)
			{
				float half[3];
				d3d_transform_vector(direction, light->back_direction, 0.0f, device->matrices[k_matrix_view]);
				d3d_normalize(direction);
				half[0] = direction[0];
				half[1] = direction[1];
				half[2] = direction[2] - 1.0f;      // halfway to the viewer, who looks along z
				d3d_normalize(half);
				push[0] = METHOD(1, NV097_SET_LIGHT_LOCAL_RANGE) + i * k_light_methods;
				((volatile float *)push)[1] = 1e30f;      // no range
				push[2] = METHOD(6, NV097_SET_LIGHT_INFINITE_HALF_VECTOR) + i * k_light_methods;
				push_3_floats(push + 3, half);
				{
					const volatile float *v = direction;
					((volatile float *)push)[6] = v[0];
					((volatile float *)push)[7] = v[1];
					((volatile float *)push)[8] = v[2];
				}
				push += 9;
			}
			else
			{
				push_position(push, device, light, i);
				if (light->kind == k_light_spot)
					push_cone(push, device, light, i, direction);
			}
		}
	}
	device->put = push;
}

struct __declspec(align(16)) s_matrix_values { float m[16]; };

// Writes a command with a matrix of 16 values. Returns the place after it.
__forceinline push_dword *push_matrix(push_dword *push, dword header, const float *matrix)
{
	d3d_push_matrix(push, header, (const dword (*)[4])matrix);
	return push + k_matrix_command;
}

// Writes a command with three rows of the inverse of a matrix, for the normals. Returns the place after it. If the chip normalizes the normals, the
// inverse is right only up to a positive factor. If the matrix has no inverse, `inverse` stays as it was, see d3d_send_matrices.
__forceinline push_dword *push_inverse(push_dword *push, dword header, const float *matrix, float *inverse)
{
	d3d_invert_matrix(inverse, matrix, g_render_states[_rs_normalize] == 0);
	push[0] = header;
	memcpy((dword *)push + 1, inverse, 48);      // three rows
	return push + 13;
}

// Sends the matrix from model to eye and the one from model to screen. With vertex blending there are four from model to eye, and for the way to the
// screen the one from eye to screen that all share. If lighting or a texture stage needs normals, each matrix from model to eye is followed by three
// rows of its inverse (push_inverse). Does nothing if the title sends its matrices itself (k_changed_own_matrices) or if the fixed pipeline is not
// used. As in the original a matrix that has no inverse is not noticed: the chip then gets for the normals what the memory of the inverse holds, that
// of the matrix before or anything at all.
// @retail 0x400d90
void __stdcall d3d_send_matrices(dword changed, s_device *device)
{
	// one struct for all, only for their places on the stack: the first matrix from model to eye, an inverse, the other ones from model to eye, and the
	// one from model to screen
	struct { s_matrix_values model_eye, inverse, blend_eye, model_screen; } m;
	if ((changed & k_changed_own_matrices) || !uses_fixed_pipeline(device))
		return;
	// the first matrix, with its inverse if normals are needed
	push_dword *push = begin_push(device);
	d3d_multiply_matrices(m.model_eye.m, device->matrices[k_matrix_world], device->matrices[k_matrix_view]);
	push = push_matrix(push, METHOD(16, NV097_SET_MODEL_VIEW_MATRIX), m.model_eye.m);
	if (device->normal_stages != 0 || g_render_states[_rs_lighting] != 0)
		push = push_inverse(push, METHOD(12, NV097_SET_INVERSE_MODEL_VIEW_MATRIX), m.model_eye.m, m.inverse.m);
	// the way to the screen, and with blending the other three
	if (g_render_states[_rs_vertex_blend] == 0)
	{
		d3d_multiply_matrices(m.model_screen.m, m.model_eye.m, device->projection_viewport);
		push = push_matrix(push, METHOD(16, NV097_SET_COMPOSITE_MATRIX), m.model_screen.m);
	}
	else
	{
		device->put = push_matrix(push, METHOD(16, NV097_SET_COMPOSITE_MATRIX), device->projection_viewport);
		push_dword *start = begin_push(device);
		push = start;
		for (dword i = 1; i < 4; i++)
		{
			d3d_multiply_matrices(m.blend_eye.m, device->matrices[k_matrix_world + i], device->matrices[k_matrix_view]);
			push = push_matrix(push, METHOD(16, NV097_SET_MODEL_VIEW_MATRIX) + i * k_matrix_methods, m.blend_eye.m);
			if (device->normal_stages != 0 || g_render_states[_rs_lighting] != 0)
				push = push_inverse(push, METHOD(12, NV097_SET_INVERSE_MODEL_VIEW_MATRIX) + i * k_matrix_methods, m.blend_eye.m, m.inverse.m);
		}
	}
	device->put = push;
}

void __stdcall d3d_send_texture_programs(s_device *device);
dword __stdcall d3d_send_combiners(s_device *device, dword changed);    // combiners.cpp
void __stdcall d3d_send_texture_matrices(s_device *device);             // texture_matrices.cpp
void __stdcall d3d_send_lights(s_device *device, dword changed);
void __stdcall d3d_send_matrices(dword changed, s_device *device);

// Sends all states that are marked as changed, but for the vertex streams. Their marks stay for d3d_send_changes_and_streams, and so do the two bits
// that say that the title gives streams or matrices itself. The combiners come before programs and textures, because they can mark these, too.
// @retail 0x400fa0
void __stdcall d3d_send_changes()
{
	dword changed = g_changes;
	s_device *device = g_current_device;
	if (changed & k_changed_points)
		d3d_send_points(device);
	if (changed & k_changed_combiners)
		changed = d3d_send_combiners(device, changed);
	if (changed & k_changed_texture_programs)
		d3d_send_texture_programs(device);
	if (changed & k_changed_textures)
		d3d_send_texture_states(device, changed);
	if (changed & k_changed_fog)
		d3d_send_fog(device);
	if (changed & k_changed_texture_matrices)
		d3d_send_texture_matrices(device);
	if (changed & (k_changed_lights | k_changed_lighting))
		d3d_send_lights(device, changed);
	if (changed & k_changed_matrices)
		d3d_send_matrices(changed, device);
	g_changes = changed & (k_changed_shader | k_changed_direct_streams | k_changed_own_matrices);
}

// Writes the address of each input that has a stream, moved on by `base` vertices, and moves `push` on.
__forceinline void push_stream_addresses(push_dword *&push, const s_shader *shader, const byte *elements, dword base)
{
	for (dword i = 0; i < k_vertex_input_count; i++)
	{
		dword element = elements[i];
		if (shader->slots[element].format != k_slot_nothing)
		{
			const s_stream_source *stream = &g_stream_sources[shader->slots[element].stream];
			if (stream->buffer != 0)
			{
				push_1(push, METHOD(1, NV097_SET_VERTEX_DATA_ARRAY_OFFSET) + i * 4,
					stream->stride * base + stream->buffer->data + shader->slots[element].offset + stream->offset);
				push += 2;
			}
		}
	}
}

// Sends all marked changes and then, if they have changed or another base index is used, the addresses of the vertex streams. `base` is added to all
// indices by moving these addresses. Streams that the title has given directly were sent already; `base` does not count for them.
// @retail 0x401030
void __stdcall d3d_send_changes_and_streams(s_device *device, dword base)
{
	dword changed = g_changes;
	g_changes = changed & ~(k_changed_stream_formats | k_changed_streams);
	if (changed & ~(k_changed_shader | k_changed_direct_streams | k_changed_own_matrices))
		d3d_send_changes();
	if (changed & k_changed_direct_streams)
		return;
	if (!(changed & k_changed_streams) && device->sent_base == base)
		return;
	const s_shader *shader = device->vertex_shader;
	device->sent_base = base;
	const byte *elements = &g_vertex_elements[shader->flags & k_shader_program];      // 0 or 16
	push_dword *start = begin_push(device);
	push_dword *push = start;
	// strides and formats of all 16 inputs
	if (changed & k_changed_stream_formats)
	{
		start[0] = METHOD(k_vertex_input_count, NV097_SET_VERTEX_DATA_ARRAY_FORMAT);
		push = start + 1;
		for (dword i = 0; i < k_vertex_input_count; i++)
		{
			dword element = elements[i];
			*push++ = (g_stream_sources[shader->slots[element].stream].stride << 8) + shader->slots[element].format;
		}
	}
	// the address of each input that has a stream; if `base` is not 0 it moves on by that many vertices
	if (base == 0)
		push_stream_addresses(push, shader, elements, 0);
	else
		push_stream_addresses(push, shader, elements, base);
	device->put = push;
}
