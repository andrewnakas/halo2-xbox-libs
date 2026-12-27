// Sending the state that was only marked (CHANGED_ bits in g_changes) until the next draw: points, texture programs and filters, fog, lights,
// matrices, addresses of the vertex streams. Begin with d3d_send_changes, near the end. The functions d3d_push_.. write at the place that they
// get and return the next free one; those named d3d_send_.. take room and store `put` themselves.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

push_dword *__stdcall d3d_push_program(push_dword *push, const dword *program, dword count);
void __stdcall d3d_normalize(float *vector);
float __stdcall d3d_inverse_square_root(float value);
void __stdcall d3d_transform_vector(float *result, const float *vector, float w, const float *matrix);
dword __stdcall d3d_invert_matrix(float *result, const float *matrix, dword normalize);
void __stdcall d3d_specular_factors(float power, float *a, float *b);     // two numbers of the chip's formula for this power

// Sends the size of points, and how it falls with the distance.
// @retail 0x3ff920
void __stdcall d3d_send_points(s_device *device)
{
	push_dword *start = begin_push(device);
	push_dword *push = start;
	float least = as_float(g_render_states[RS_POINT_SIZE_LEAST]);
	float most = as_float(g_render_states[RS_POINT_SIZE_MOST]);
	float size = as_float(g_render_states[RS_POINT_SIZE]);
	dword scaled = g_render_states[RS_POINT_SCALE];
	if (scaled == 0)
	{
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
		float a = as_float(g_render_states[RS_POINT_SCALE_A]);
		float b = as_float(g_render_states[RS_POINT_SCALE_B]);
		float c = as_float(g_render_states[RS_POINT_SCALE_C]);
		most -= least;      // from here on the difference
		float factor = (float)device->viewport_height;
		factor = most / (factor * size);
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
	push_2(push, METHOD(2, NV097_SET_POINT_PARAMS_ENABLE), scaled, g_render_states[RS_POINT_SPRITE]);
	dword value = d3d_float_to_int(size * 8.0f + 0.5f);      // eighths of a pixel, 9 bits
	if (value > 0x1ff)
		value = 0x1ff;
	push_1(push + 3, METHOD(1, NV097_SET_POINT_SIZE), value);
	device->put = push + 5;
}

// the program of a texture stage without a pixel shader; bump mapping is asked for by the stage before. A macro, not an inline function, only
// for the compiler
#define STAGE_PROGRAM(program, control, stage) \
	control = device->texture_kinds[stage]; \
	program = PROGRAM_2D; \
	if (control & KIND_NONE) \
		program = PROGRAM_NONE; \
	else if (g_stage_states[stage - 1][TS_COLOR_OPERATION] == OP_BUMP) \
		program = PROGRAM_BUMP; \
	else if (g_stage_states[stage - 1][TS_COLOR_OPERATION] == OP_BUMP_LUMINANCE) \
		program = PROGRAM_BUMP_LUMINANCE; \
	else if (control & KIND_CUBE) \
		program = PROGRAM_CUBE; \
	else if ((control & KIND_DEPTH) || (control & HEADER_DIMENSIONS) == DIMENSIONS_3) \
		program = PROGRAM_3D;

// a pixel shader's program made to fit the kind of texture that is set
#define FITTING_PROGRAM(program, control, stage) \
	control = device->texture_kinds[stage]; \
	program = programs >> (stage) * 5 & 0x1f; \
	if ((control & KIND_NONE) && program != PROGRAM_PASS_THROUGH && program != PROGRAM_CLIP_PLANE && \
		program != PROGRAM_DOT_DEPTH && program != PROGRAM_DOT_PRODUCT) \
		program = PROGRAM_NONE; \
	else if (program >= PROGRAM_2D && program <= PROGRAM_CUBE) \
	{ \
		if (control & KIND_CUBE) \
			program = PROGRAM_CUBE; \
		else if (!(control & KIND_DEPTH) && (control & HEADER_DIMENSIONS) != DIMENSIONS_3) \
			program = PROGRAM_2D; \
		else \
			program = PROGRAM_3D; \
	} \
	else if (program == PROGRAM_DOT_3D || program == PROGRAM_DOT_CUBE) \
		program = control & KIND_CUBE ? PROGRAM_DOT_CUBE : PROGRAM_DOT_3D;

// Sends which program each texture stage runs: made from the textures that are set, or those of the pixel shader, fitted to the
// textures if the shader asks for it.
// @retail 0x3ffa80
void __stdcall d3d_send_texture_programs(s_device *device)
{
	dword programs;
	if (device->pixel_shader == 0)
	{
		dword all, program, control;
		STAGE_PROGRAM(program, control, 3)
		all = program;
		STAGE_PROGRAM(program, control, 2)
		all = all << 5 | program;
		STAGE_PROGRAM(program, control, 1)
		all = all << 5 | program;
		control = device->texture_kinds[0];
		program = PROGRAM_2D;
		if (control & KIND_NONE)
			program = PROGRAM_NONE;
		else if (control & KIND_CUBE)
			program = PROGRAM_CUBE;
		else if ((control & KIND_DEPTH) || (control & HEADER_DIMENSIONS) == DIMENSIONS_3)
			program = PROGRAM_3D;
		all = all << 5 | program;
		programs = all;
	}
	else
	{
		programs = device->texture_programs;
		if (device->fits_programs != 0)
		{
			dword all, program, control;
			FITTING_PROGRAM(program, control, 3)
			all = program;
			FITTING_PROGRAM(program, control, 2)
			all = all << 5 | program;
			FITTING_PROGRAM(program, control, 1)
			all = all << 5 | program;
			FITTING_PROGRAM(program, control, 0)
			all = all << 5 | program;
			programs = all;
		}
	}
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_SHADER_STAGE_PROGRAM), programs);
	device->put = push + 2;
}

extern const dword g_minification_filters[];      // by the filter between levels, and 3 times that within one

// values of NV097_SET_TEXTURE_CONTROL0 and NV097_SET_TEXTURE_FILTER
#define TEXTURE_ENABLED 0x40000000
#define TEXTURE_LAST_LEVEL 0x3ffc0            // the limit of the level of detail: none
#define KERNEL_QUINCUNX 0x2000
#define KERNEL_GAUSSIAN 0x4000
#define MINIFY_CONVOLUTION 0x70000
#define SIGNED_GREEN_BLUE 0xc0000000

// Sends address modes, filters and level of detail of each stage that is marked in the low four bits of `changed`.
// @retail 0x3ffe00
void __stdcall d3d_send_texture_states(s_device *device, dword changed)
{
	for (dword i = 0; i < 4; i++, changed >>= 1)
	{
		if (changed & 1)
		{
			const dword *states = g_stage_states[i];
			dword address = (states[TS_ADDRESS_W] << 8 | states[TS_ADDRESS_V]) << 8
				| g_render_states[RS_WRAP_0 + (states[TS_COORDINATES] & 0xffff)] | states[TS_ADDRESS_U];
			dword control = states[TS_FIRST_LEVEL] << 26 | states[TS_ALPHA_KILL] | states[TS_COLOR_KEY_MODE] | TEXTURE_LAST_LEVEL;
			if (device->textures[i] != 0)
				control |= TEXTURE_ENABLED;
			dword minify = states[TS_MINIFY];
			dword magnify = states[TS_MAGNIFY];
			dword kernel = KERNEL_QUINCUNX;
			if (minify >= FILTER_ANISOTROPIC || magnify >= FILTER_ANISOTROPIC)
			{
				if (minify <= FILTER_ANISOTROPIC && magnify <= FILTER_ANISOTROPIC)
				{
					dword anisotropy = states[TS_ANISOTROPY];
					if (anisotropy == 0)
					{
						minify = FILTER_POINT;
						magnify = FILTER_POINT;
					}
					else
					{
						anisotropy--;
						minify = FILTER_LINEAR;
						magnify = FILTER_LINEAR;
					}
					control |= anisotropy << 4;
				}
				else
				{
					if (minify == FILTER_GAUSSIAN || magnify == FILTER_GAUSSIAN)
						kernel = KERNEL_GAUSSIAN;
					kernel |= MINIFY_CONVOLUTION;
					minify = FILTER_LINEAR;
					magnify = 4;
				}
			}
			device->texture_controls[i] = control | TEXTURE_ENABLED;
			// 13 bits, 8 of them behind the point
			int detail = d3d_float_to_int((as_float(states[TS_DETAIL_BIAS]) + *(float *)&device->detail_bias) * 256.0f + 0.5f);
			if (detail < -4096)
				detail = -4096;
			else if (detail > 4095)
				detail = 4095;
			dword signs = states[TS_COLOR_OPERATION] >= OP_BUMP ? SIGNED_GREEN_BLUE : states[TS_COLOR_SIGNS];      // the two values of a bump map
			dword filter = g_minification_filters[states[TS_MIP_FILTER] + minify * 3] | detail & 0x1fff | magnify << 24 | signs | kernel;
			push_dword *push = begin_push(device);
			push_2(push, METHOD(2, NV097_SET_TEXTURE_ADDRESS) + i * 64, address, control);
			push_1(push + 3, METHOD(1, NV097_SET_TEXTURE_FILTER) + i * 64, filter);
			device->put = push + 5;
		}
	}
}

#define FOG_FROM_VERTEX 0                      // RS_FOG_MODE, the public D3DFOGMODE numbers; what is left is EXP2
#define FOG_EXP 1
#define FOG_LINEAR 3

// the last combiner, which makes A * B + (1 - A) * C + D: with fog A = alpha of the fog, B = the pixel's color, C = the fog's color; without it
// D = the pixel's color. That is input 12, or 14 for the sum with the specular color. The second value takes the pixel's alpha
#define LAST_COMBINER_FOG 0x13000300
#define LAST_COMBINER_ALPHA 0x1c80

// Sends the fog: mode, bias and scale, and the last combiner that mixes it in if there is no pixel shader with one of its own.
// @retail 0x400000
void __stdcall d3d_send_fog(s_device *device)
{
	d3d_load_pass_through_program(device);
	if (g_render_states[RS_FOG] != 0)
	{
		dword mode = g_render_states[RS_FOG_MODE];
		float start = as_float(g_render_states[RS_FOG_START]);
		float end = as_float(g_render_states[RS_FOG_END]);
		float density = as_float(g_render_states[RS_FOG_DENSITY]);
		dword source = (g_render_states[RS_FOG_BY_RANGE] == 0) + 1;      // 0 = the alpha of the specular color, 1 = distance, 2 = depth
		dword formula;
		float bias, scale;
		if (mode == FOG_FROM_VERTEX)
		{
			bias = 1.0f;
			scale = 1.0f;
			formula = NV097_SET_FOG_MODE_V_LINEAR;
			source = 0;
		}
		else if (mode == FOG_LINEAR)
		{
			float slope = end != start ? 1.0f / (end - start) : 8192.0f;
			formula = NV097_SET_FOG_MODE_V_LINEAR;
			bias = end * slope + 1.0f;
			scale = -slope;
		}
		else
		{
			if (mode == FOG_EXP)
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
		push_dword *push = begin_push(device);
		push_2(push, METHOD(2, NV097_SET_FOG_GEN_MODE), source, 1);
		push_1(push + 3, METHOD(1, NV097_SET_FOG_MODE), formula);
		push[5] = METHOD(3, NV097_SET_FOG_PARAMS);
		((float *)push)[6] = bias;
		((float *)push)[7] = scale;
		push[8] = 0;
		if (device->pixel_shader != 0 && device->final_combiner != 0)
			device->put = push + 9;
		else
		{
			push_2(push + 9, METHOD(2, NV097_SET_COMBINER_SPECULAR_FOG_CW0), g_render_states[RS_SPECULAR] != 0
				? LAST_COMBINER_FOG | 0xe0000 : LAST_COMBINER_FOG | 0xc0000, LAST_COMBINER_ALPHA);
			device->put = push + 12;
		}
	}
	else
	{
		push_dword *push = begin_push(device);
		push_1(push, METHOD(1, NV097_SET_FOG_ENABLE), 0);
		if (device->pixel_shader != 0 && device->final_combiner != 0)
			device->put = push + 2;
		else
		{
			push_2(push + 2, METHOD(2, NV097_SET_COMBINER_SPECULAR_FOG_CW0), (g_render_states[RS_SPECULAR] != 0) * 2 + 12, LAST_COMBINER_ALPHA);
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
	if (g_render_states[RS_COLOR_VERTEX] != 0)
	{
		sources = g_render_states[RS_BACK_SPECULAR_SOURCE];
		sources = sources << 2 | g_render_states[RS_BACK_DIFFUSE_SOURCE];
		sources = sources << 2 | g_render_states[RS_BACK_AMBIENT_SOURCE];
		sources = sources << 2 | g_render_states[RS_BACK_EMISSIVE_SOURCE];
		sources = sources << 2 | g_render_states[RS_SPECULAR_SOURCE];
		sources = sources << 2 | g_render_states[RS_DIFFUSE_SOURCE];
		sources = sources << 2 | g_render_states[RS_AMBIENT_SOURCE];
		sources = sources << 2 | g_render_states[RS_EMISSIVE_SOURCE];
		const s_shader *shader = g_current_device->vertex_shader;
		if (!(shader->flags & SHADER_DIFFUSE))
			sources &= ~0x55;      // 1 = the diffuse, 2 = the specular color of the vertex
		if (!(shader->flags & SHADER_SPECULAR))
			sources &= ~0xaa;
		if (!(shader->flags & SHADER_BACK_DIFFUSE))
			sources &= ~0x5500;
		if (!(shader->flags & SHADER_BACK_SPECULAR))
			sources &= ~0xaa00;
	}
	return sources;
}

struct s_material { float diffuse[4], ambient[4], specular[4], emissive[4]; float power; };

struct s_light                // the first part is the public D3DLIGHT8 ..
{
	dword kind;               // LIGHT_
	float diffuse[4], specular[4], ambient[4];
	float position[3], direction[3];
	float range, falloff;
	float attenuation[3];
	float theta, phi;
	dword field_68;           // .. the rest is calculated when the title sets the light
	float back_direction[3];  // against the direction of the light
	float spot_falloff[3];
	float cone_scale, cone_offset;
};

#define LIGHT_SPOT 2          // the public D3DLIGHTTYPE numbers; 1 = a point
#define LIGHT_DIRECTIONAL 3

// which colors come from the vertex, for one side: see d3d_color_sources
#define SOURCES_EMISSIVE 3
#define SOURCES_AMBIENT 0xc
#define SOURCES_DIFFUSE 0x30
#define SOURCES_SPECULAR 0xc0

// front and back: `materials` of the device
__forceinline s_material *materials_of(s_device *device) { return (s_material *)((byte *)device + 0xf00); }

// Writes the colors of a light, multiplied with those of the material where these do not come from the vertex; with two-sided
// lighting for both sides. Returns the next free place.
// @retail 0x400660
push_dword *__stdcall d3d_push_light_colors(push_dword *push, const s_light *light, dword sources, dword index)
{
	dword sides = g_render_states[RS_TWO_SIDED];
	s_device *device = g_current_device;
	const s_material *material = materials_of(device);
	push[0] = (index + (METHOD(9, NV097_SET_LIGHT_AMBIENT_COLOR) >> 7)) << 7;      // 128 bytes for each light
	for (;;)
	{
		if (!(sources & SOURCES_AMBIENT))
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
		if (!(sources & SOURCES_DIFFUSE))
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
		if (!(sources & SOURCES_SPECULAR))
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
		material = materials_of(device) + 1;
	}
	return push;
}

// Writes the numbers that stand for the material's specular power, for each side. Returns the next free place.
// @retail 0x400900
push_dword *__stdcall d3d_push_specular(push_dword *push)
{
	s_device *device = g_current_device;
	dword sides = g_render_states[RS_TWO_SIDED];
	float a, b, c, d;
	float power = materials_of(device)[0].power;
	push[0] = METHOD(6, NV097_SET_SPECULAR_PARAMS);
	d3d_specular_factors(power, &a, &b);
	d3d_specular_factors(power * 0.5f, &c, &d);
	((float *)push)[1] = a;
	((float *)push)[2] = b;
	((float *)push)[3] = a + 1.0f - b;
	((float *)push)[4] = c;
	((float *)push)[5] = d;
	((float *)push)[6] = c + 1.0f - d;
	push += 7;
	while (sides != 0)      // once at most
	{
		sides--;
		power = materials_of(device)[1].power;
		push[0] = METHOD(6, NV097_SET_SPECULAR_PARAMS_BACK);
		d3d_specular_factors(power, &a, &b);
		d3d_specular_factors(power * 0.5f, &c, &d);
		((float *)push)[1] = a;
		((float *)push)[2] = b;
		((float *)push)[3] = a + 1.0f - b;
		push += 7;      // here and not at the end, only for the compiler
		((float *)push)[-3] = c;
		((float *)push)[-2] = d;
		((float *)push)[-1] = c + 1.0f - d;
	}
	return push;
}

// Writes the light that comes from everywhere, the glow of the material and its alpha, for each side. Returns the next free
// place.
// @retail 0x400750
push_dword *__stdcall d3d_push_ambient(push_dword *push, dword sources)
{
	dword sides = g_render_states[RS_TWO_SIDED];
	const s_material *material = materials_of(g_current_device);
	dword color = g_render_states[RS_AMBIENT];
	dword base_method = METHOD(3, NV097_SET_SCENE_AMBIENT_COLOR), factor_method = METHOD(3, NV097_SET_MATERIAL_EMISSION);
	dword alpha_method = METHOD(1, NV097_SET_MATERIAL_ALPHA);
	for (;;)
	{
		float red = (float)(color >> 16 & 0xff);
		float green = (float)(color >> 8 & 0xff);
		float blue = (float)(color & 0xff);
		red *= 0.003921569f;      // 1 / 255
		green *= 0.003921569f;
		blue *= 0.003921569f;
		float factor_red, factor_green, factor_blue;
		if (sources & SOURCES_AMBIENT)
		{
			factor_red = red;
			factor_green = green;
			factor_blue = blue;
			red = material->emissive[0];
			green = material->emissive[1];
			blue = material->emissive[2];
		}
		else if (sources & SOURCES_EMISSIVE)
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
		push[0] = base_method;
		((float *)push)[1] = red;
		((float *)push)[2] = green;
		((float *)push)[3] = blue;
		push[4] = factor_method;
		((float *)push)[5] = factor_red;
		((float *)push)[6] = factor_green;
		((float *)push)[7] = factor_blue;
		push[8] = alpha_method;
		((float *)push)[9] = material->diffuse[3];
		push += 10;
		if (sides-- == 0)
			break;
		sources >>= 8;
		material = materials_of(g_current_device) + 1;
		color = g_render_states[RS_BACK_AMBIENT];
		base_method = METHOD(3, NV097_SET_BACK_SCENE_AMBIENT_COLOR);
		factor_method = METHOD(3, NV097_SET_BACK_MATERIAL_EMISSION);
		alpha_method = METHOD(1, NV097_SET_BACK_MATERIAL_ALPHA);
	}
	return push;
}

// NV097_SET_LIGHT_CONTROL
#define LIGHT_CONTROL_SEPARATE_SPECULAR 1
#define LIGHT_CONTROL_LOCAL_EYE 0x10000
#define LIGHT_CONTROL_ALPHA 0x20000           // the specular color keeps its own alpha

// room for the next light; what was written until now counts from here on
__forceinline push_dword *next_push(s_device *device, push_dword *push)
{
	device->put = push;
	push_dword *start = push;
	if (push >= device->limit)
		start = d3d_make_space(g_segment_size >> 1, g_segment_size);
	return start;
}

__forceinline void push_float(push_dword *push, dword method, float a) { push[0] = method; ((float *)push)[1] = a; }

// volatile here and below only for the compiler: it keeps the order of loads and stores
__forceinline void push_vector(push_dword *push,
	const float *v) { ((volatile float *)push)[0] = v[0]; ((volatile float *)push)[1] = v[1]; ((volatile float *)push)[2] = v[2]; }

// Sends lighting: the switches and the material, then each light that is marked, or only its colors if just the material has
// changed.
// @retail 0x400a20
void __stdcall d3d_send_lights(s_device *device, dword changed)
{
	push_dword *start = begin_push(device);
	push_dword *push = start;
	if (changed & CHANGED_LIGHTING)
	{
		dword specular = g_render_states[RS_SPECULAR] != 0 || (device->flags & DEVICE_STAGES_USE_SPECULAR) ? 1 : 0;
		if (!(device->vertex_shader->flags & (SHADER_TRANSFORMED | SHADER_PROGRAM)) && g_render_states[RS_LIGHTING] != 0
			&& (device->constant_mode & ~CONSTANTS_NO_VIEWPORT) != CONSTANTS_ALL)
		{
			dword control = LIGHT_CONTROL_SEPARATE_SPECULAR;
			if (specular != 0)
			{
				if (g_render_states[RS_LOCAL_VIEWER] != 0 && device->light_kinds != 0)
					control = LIGHT_CONTROL_SEPARATE_SPECULAR | LIGHT_CONTROL_LOCAL_EYE;
				push = d3d_push_specular(start);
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
			push_1(start, METHOD(1, NV097_SET_LIGHTING_ENABLE), 0);
			push_1(start + 2, METHOD(1, NV097_SET_SPECULAR_ENABLE), specular);
			push_1(start + 4, METHOD(1, NV097_SET_LIGHT_CONTROL), LIGHT_CONTROL_SEPARATE_SPECULAR | LIGHT_CONTROL_ALPHA);
			push = start + 6;
		}
	}
	if (changed & (CHANGED_LIGHTS | CHANGED_LIGHT_COLORS))
	{
		dword sources = device->color_sources;
		push_1(push, METHOD(1, NV097_SET_LIGHT_ENABLE_MASK), device->light_kinds);
		push += 2;
		for (dword i = 0; i < 8; i++)
		{
			const s_light *light = device->lights[i];
			float direction[3];
			if (light == 0)
				continue;
			if (!(changed & CHANGED_LIGHT(i)))
			{
				if (changed & CHANGED_LIGHT_COLORS)
					push = d3d_push_light_colors(next_push(device, push), light, sources, i);
				continue;
			}
			push = d3d_push_light_colors(next_push(device, push), light, sources, i);
			if (light->kind == LIGHT_DIRECTIONAL)
			{
				float half[3];
				d3d_transform_vector(direction, light->back_direction, 0.0f, device->matrices[MATRIX_VIEW]);
				d3d_normalize(direction);
				half[0] = direction[0];
				half[1] = direction[1];
				half[2] = direction[2] - 1.0f;      // halfway to the viewer, who looks along z
				d3d_normalize(half);
				push[0] = METHOD(1, NV097_SET_LIGHT_LOCAL_RANGE) + i * 128;
				((volatile float *)push)[1] = 1e30f;      // no range
				push[2] = METHOD(6, NV097_SET_LIGHT_INFINITE_HALF_VECTOR) + i * 128;
				push_vector(push + 3, half);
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
				float position[3];
				push_float(push, METHOD(1, NV097_SET_LIGHT_LOCAL_RANGE) + i * 128, light->range);
				d3d_transform_vector(position, light->position, 1.0f, device->matrices[MATRIX_VIEW]);
				push[2] = METHOD(6, NV097_SET_LIGHT_LOCAL_POSITION) + i * 128;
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
				if (light->kind == LIGHT_SPOT)
				{
					d3d_transform_vector(direction, light->back_direction, 0.0f, device->matrices[MATRIX_VIEW]);
					float scale = d3d_inverse_square_root(direction[2] * direction[2] + direction[1] * direction[1] + direction[0] * direction[0])
						* light->cone_scale;
					push[0] = METHOD(7, NV097_SET_LIGHT_SPOT_FALLOFF) + i * 128;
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
			}
		}
	}
	device->put = push;
}

struct __declspec(align(16)) s_matrix { float m[16]; };

__forceinline push_dword *push_matrix(push_dword *push, dword method, const float *matrix)
{
	d3d_push_matrix(push, method, (const dword (*)[4])matrix);
	return push + 17;
}

// the inverse of a matrix for the normals
__forceinline push_dword *push_inverse(push_dword *push, dword method, const float *matrix, float *inverse)
{
	d3d_invert_matrix(inverse, matrix, g_render_states[RS_NORMALIZE] == 0);
	push[0] = method;
	memcpy((dword *)push + 1, inverse, 48);      // three rows
	return push + 13;
}

// Sends the matrices from model to eye and from model to screen, and the inverse for the normals if somebody needs them; with
// vertex blending one for each matrix. Vertex programs use none of that.
// @retail 0x400d90
void __stdcall d3d_send_matrices(dword changed, s_device *device)
{
	struct { s_matrix model, inverse, world, all; } m;      // one struct for all, only for their places on the stack
	if ((changed & CHANGED_OWN_MATRICES) || (device->vertex_shader->flags & (SHADER_TRANSFORMED | SHADER_PROGRAM))
		|| (device->constant_mode & ~CONSTANTS_NO_VIEWPORT) == CONSTANTS_ALL)
		return;
	push_dword *push = begin_push(device);
	d3d_multiply_matrices(m.model.m, device->matrices[MATRIX_WORLD], device->matrices[MATRIX_VIEW]);
	push = push_matrix(push, METHOD(16, NV097_SET_MODEL_VIEW_MATRIX), m.model.m);
	if (device->normal_stages != 0 || g_render_states[RS_LIGHTING] != 0)
		push = push_inverse(push, METHOD(12, NV097_SET_INVERSE_MODEL_VIEW_MATRIX), m.model.m, m.inverse.m);
	if (g_render_states[RS_VERTEX_BLEND] == 0)
	{
		d3d_multiply_matrices(m.all.m, m.model.m, device->projection_viewport);
		push = push_matrix(push, METHOD(16, NV097_SET_COMPOSITE_MATRIX), m.all.m);
	}
	else
	{
		device->put = push_matrix(push, METHOD(16, NV097_SET_COMPOSITE_MATRIX), device->projection_viewport);
		push_dword *start = begin_push(device);
		push = start;
		for (dword i = 1; i < 4; i++)
		{
			d3d_multiply_matrices(m.world.m, device->matrices[MATRIX_WORLD + i], device->matrices[MATRIX_VIEW]);
			push = push_matrix(push, METHOD(16, NV097_SET_MODEL_VIEW_MATRIX) + i * 64, m.world.m);
			if (device->normal_stages != 0 || g_render_states[RS_LIGHTING] != 0)
				push = push_inverse(push, METHOD(12, NV097_SET_INVERSE_MODEL_VIEW_MATRIX) + i * 64, m.world.m, m.inverse.m);
		}
	}
	device->put = push;
}

void __stdcall d3d_send_texture_programs(s_device *device);
dword __stdcall d3d_send_combiners(s_device *device, dword changed);
void __stdcall d3d_send_texture_matrices(s_device *device);
void __stdcall d3d_send_lights(s_device *device, dword changed);
void __stdcall d3d_send_matrices(dword changed, s_device *device);

// Sends everything that is marked as changed since the last draw.
// @retail 0x400fa0
void __stdcall d3d_send_changes()
{
	dword changed = g_changes;
	s_device *device = g_current_device;
	if (changed & CHANGED_POINTS)
		d3d_send_points(device);
	if (changed & CHANGED_COMBINERS)
		changed = d3d_send_combiners(device, changed);
	if (changed & CHANGED_TEXTURE_PROGRAMS)
		d3d_send_texture_programs(device);
	if (changed & CHANGED_TEXTURES)
		d3d_send_texture_states(device, changed);
	if (changed & CHANGED_FOG)
		d3d_send_fog(device);
	if (changed & CHANGED_TEXTURE_MATRICES)
		d3d_send_texture_matrices(device);
	if (changed & (CHANGED_LIGHTS | CHANGED_LIGHTING))
		d3d_send_lights(device, changed);
	if (changed & CHANGED_MATRICES)
		d3d_send_matrices(changed, device);
	g_changes = changed & (CHANGED_SHADER | CHANGED_DIRECT_STREAMS | CHANGED_OWN_MATRICES);
}

extern const byte g_vertex_elements[];     // the vertex's element for each input of the chip: 16 for the fixed pipeline, 16 for programs

// Sends all marked changes and then, if they have changed or another base index is used, the addresses of the vertex streams.
// @retail 0x401030
void __stdcall d3d_send_changes_and_streams(s_device *device, dword base)
{
	dword changed = g_changes;
	g_changes = changed & ~(CHANGED_STREAM_FORMATS | CHANGED_STREAMS);
	if (changed & ~(CHANGED_SHADER | CHANGED_DIRECT_STREAMS | CHANGED_OWN_MATRICES))
		d3d_send_changes();
	if (changed & CHANGED_DIRECT_STREAMS)
		return;
	if (!(changed & CHANGED_STREAMS) && device->sent_base == base)
		return;
	const s_shader *shader = device->vertex_shader;
	device->sent_base = base;
	const byte *elements = &g_vertex_elements[shader->flags & SHADER_PROGRAM];      // 0 or 16
	push_dword *start = begin_push(device);
	push_dword *push = start;
	if (changed & CHANGED_STREAM_FORMATS)
	{
		start[0] = METHOD(16, NV097_SET_VERTEX_DATA_ARRAY_FORMAT);
		push = start + 1;
		for (dword i = 0; i < 16; i++)
		{
			dword element = elements[i];
			*push++ = (g_stream_sources[shader->slots[element].stream].stride << 8) + shader->slots[element].format;
		}
	}
	if (base == 0)
	{
		for (dword i = 0; i < 16; i++)
		{
			dword element = elements[i];
			if (shader->slots[element].format != SLOT_NOTHING)
			{
				const s_stream_source *stream = &g_stream_sources[shader->slots[element].stream];
				if (stream->buffer != 0)
				{
					push_1(push, METHOD(1, NV097_SET_VERTEX_DATA_ARRAY_OFFSET) + i * 4, stream->buffer->data + shader->slots[element].offset + stream->offset);
					push += 2;
				}
			}
		}
	}
	else
	{
		for (dword i = 0; i < 16; i++)
		{
			dword element = elements[i];
			if (shader->slots[element].format != SLOT_NOTHING)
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
	device->put = push;
}

// Fills in the header of a surface whose memory is there already.
// @retail 0x4011e0
void __stdcall d3d_make_surface_header(dword width, dword height, dword format, dword data, dword pitch, s_surface *surface)
{
	d3d_make_format(width, height, 1, 1, format, pitch, 0, 0, &surface->format, &surface->size);
	surface->common = TYPE_SURFACE | 1;
	surface->lock = 0;
	surface->data = data;
	surface->parent = 0;
}
