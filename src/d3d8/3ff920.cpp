// Direct3D: sending the state that was put off until the next draw: points, texture programs and filters, fog, texture coordinates, lights,
// matrices, vertex streams; pictures for the performance tool.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

push_dword *__stdcall function_3f6b70(push_dword *push, const dword *program, dword count);
void __stdcall function_3fcfe0(float *vector);
float __stdcall function_3fcf80(float value);
void __stdcall function_3fd020(float *result, const float *vector, float w, const float *matrix);
dword __stdcall function_3fd180(float *result, const float *matrix, dword normalize);
void __stdcall function_3fd6b0(float power, float *a, float *b);

// point size and its attenuation
void __stdcall function_3ff920(s_device *device)
{
	push_dword *start = begin_push(device);
	push_dword *push = start;
	float least = as_float(data_407498[117]);
	float most = as_float(data_407498[123]);
	float size = as_float(data_407498[116]);
	dword scaled = data_407498[119];
	if (scaled == 0)
	{
		size = size * device->field_964;
		if (size < least)
			size = least;
		if (size > most)
			size = most;
		if (size > 64.0f)
			size = 64.0f;
	}
	else
	{
		float a = as_float(data_407498[120]);
		float b = as_float(data_407498[121]);
		float c = as_float(data_407498[122]);
		most -= least;
		float factor = (float)device->viewport_height;
		factor = most / (factor * size);
		factor *= factor;
		start[0] = 0x200a30;
		((float *)start)[1] = a * factor;
		((float *)start)[2] = b * factor;
		((float *)start)[3] = c * factor;
		dword bits = *(volatile dword *)&most;
		start[4] = bits;
		start[5] = bits;
		start[6] = bits;
		((float *)start)[7] = -(least / most);
		((float *)start)[8] = least;
		push = start + 9;
	}
	push_2(push, 0x80318, scaled, data_407498[118]);
	dword value = function_3fcf00(size * 8.0f + 0.5f);
	if (value > 0x1ff)
		value = 0x1ff;
	push_1(push + 3, 0x4043c, value);
	device->put = push + 5;
}

// the program of a texture stage: a missing texture, bump mapping, a cube, a projected picture
#define STAGE_PROGRAM(program, control, stage) \
	control = device->field_c[stage]; \
	program = 1; \
	if (control & 0x80000000) \
		program = 0; \
	else if (data_404dd0[stage - 1][12] == 0x19) \
		program = 6; \
	else if (data_404dd0[stage - 1][12] == 0x1a) \
		program = 7; \
	else if (control & 4) \
		program = 3; \
	else if ((control & 0x40000000) || (control & 0xf0) == 0x30) \
		program = 2;

// a pixel shader's program made to fit the kind of texture that is set
#define FITTING_PROGRAM(program, control, stage) \
	control = device->field_c[stage]; \
	program = programs >> (stage) * 5 & 0x1f; \
	if ((control & 0x80000000) && program != 4 && program != 5 && program != 10 && program != 17) \
		program = 0; \
	else if (program >= 1 && program <= 3) \
	{ \
		if (control & 4) \
			program = 3; \
		else if (!(control & 0x40000000) && (control & 0xf0) != 0x30) \
			program = 1; \
		else \
			program = 2; \
	} \
	else if (program == 13 || program == 14) \
		program = control & 4 ? 14 : 13;

void __stdcall function_3ffa80(s_device *device)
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
		control = device->field_c[0];
		program = 1;
		if (control & 0x80000000)
			program = 0;
		else if (control & 4)
			program = 3;
		else if ((control & 0x40000000) || (control & 0xf0) == 0x30)
			program = 2;
		all = all << 5 | program;
		programs = all;
	}
	else
	{
		programs = device->field_790;
		if (device->field_78c != 0)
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
	push_1(push, 0x41e70, programs);
	device->put = push + 2;
}

extern const dword data_4039c4[];

void __stdcall function_3ffe00(s_device *device, dword changed)
{
	for (dword i = 0; i < 4; i++, changed >>= 1)
	{
		if (changed & 1)
		{
			const dword *states = data_404dd0[i];
			dword address = (states[2] << 8 | states[1]) << 8 | data_407498[98 + (states[28] & 0xffff)] | states[0];
			dword control = states[7] << 26 | states[11] | states[9] | 0x3ffc0;
			if (device->textures[i] != 0)
				control |= 0x40000000;
			dword minimum = states[4];
			dword magnify = states[3];
			dword kernel = 0x2000;
			if (minimum >= 3 || magnify >= 3)
			{
				if (minimum <= 3 && magnify <= 3)
				{
					dword anisotropy = states[8];
					if (anisotropy == 0)
					{
						minimum = 1;
						magnify = 1;
					}
					else
					{
						anisotropy--;
						minimum = 2;
						magnify = 2;
					}
					control |= anisotropy << 4;
				}
				else
				{
					if (minimum == 5 || magnify == 5)
						kernel = 0x4000;
					kernel |= 0x70000;
					minimum = 2;
					magnify = 4;
				}
			}
			device->field_774[i] = control | 0x40000000;
			int detail = function_3fcf00((as_float(states[6]) + *(float *)&device->field_968) * 256.0f + 0.5f);
			if (detail < -4096)
				detail = -4096;
			else if (detail > 4095)
				detail = 4095;
			dword border = states[12] >= 0x19 ? 0xc0000000 : states[10];
			dword filter = data_4039c4[states[5] + minimum * 3] | detail & 0x1fff | magnify << 24 | border | kernel;
			push_dword *push = begin_push(device);
			push_2(push, 0x81b08 + i * 64, address, control);
			push_1(push + 3, 0x41b14 + i * 64, filter);
			device->put = push + 5;
		}
	}
}

// fog
void __stdcall function_400000(s_device *device)
{
	function_3f6f40(device);
	if (data_407498[92] != 0)
	{
		dword mode = data_407498[93];
		float start = as_float(data_407498[94]);
		float end = as_float(data_407498[95]);
		float density = as_float(data_407498[96]);
		dword kind = (data_407498[97] == 0) + 1;
		dword formula;
		float bias, scale;
		if (mode == 0)
		{
			bias = 1.0f;
			scale = 1.0f;
			formula = 0x2601;
			kind = 0;
		}
		else if (mode == 3)
		{
			float slope = end != start ? 1.0f / (end - start) : 8192.0f;
			formula = 0x2601;
			bias = end * slope + 1.0f;
			scale = -slope;
		}
		else
		{
			if (mode == 1)
			{
				bias = 1.5f;
				formula = 0x800;
				scale = density * -0.090168074f;
			}
			else
			{
				bias = 1.5f;
				formula = 0x801;
				scale = density * -0.212330028f;
			}
		}
		push_dword *push = begin_push(device);
		push_2(push, 0x802a0, kind, 1);
		push_1(push + 3, 0x4029c, formula);
		push[5] = 0xc09c0;
		((float *)push)[6] = bias;
		((float *)push)[7] = scale;
		push[8] = 0;
		if (device->pixel_shader != 0 && device->field_788 != 0)
			device->put = push + 9;
		else
		{
			push_2(push + 9, 0x80288, data_407498[103] != 0 ? 0x130e0300 : 0x130c0300, 0x1c80);
			device->put = push + 12;
		}
	}
	else
	{
		push_dword *push = begin_push(device);
		push_1(push, 0x402a4, 0);
		if (device->pixel_shader != 0 && device->field_788 != 0)
			device->put = push + 2;
		else
		{
			push_2(push + 2, 0x80288, (data_407498[103] != 0) * 2 + 12, 0x1c80);
			device->put = push + 5;
		}
	}
}

// where the colours of the material come from
dword __stdcall function_4005c0()
{
	dword sources = 0;
	if (data_407498[105] != 0)
	{
		sources = data_407498[106];
		sources = sources << 2 | data_407498[107];
		sources = sources << 2 | data_407498[108];
		sources = sources << 2 | data_407498[109];
		sources = sources << 2 | data_407498[110];
		sources = sources << 2 | data_407498[111];
		sources = sources << 2 | data_407498[112];
		sources = sources << 2 | data_407498[113];
		const s_shader *shader = data_407488->vertex_shader;
		if (!(shader->flags & 0x400))
			sources &= ~0x55;
		if (!(shader->flags & 0x800))
			sources &= ~0xaa;
		if (!(shader->flags & 0x1000))
			sources &= ~0x5500;
		if (!(shader->flags & 0x2000))
			sources &= ~0xaa00;
	}
	return sources;
}

struct s_material { float diffuse[4], ambient[4], specular[4], emissive[4]; float power; };

struct s_light
{
	dword kind;
	float diffuse[4], specular[4], ambient[4];
	float position[3], direction[3];
	float range, falloff;
	float attenuation[3];
	float theta, phi;
	float half_direction[3];
	float spot[3];
	float cone[3];
	float cone_scale, cone_offset;
};

__forceinline s_material *materials_of(s_device *device) { return (s_material *)((byte *)device + 0xf00); }

push_dword *__stdcall function_400660(push_dword *push, const s_light *light, dword sources, dword index)
{
	dword sides = data_4076cc;
	s_device *device = data_407488;
	const s_material *material = materials_of(device);
	push[0] = (index + 0x4820) << 7;
	for (;;)
	{
		if (!(sources & 0xc))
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
		if (!(sources & 0x30))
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
		if (!(sources & 0xc0))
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
		push[0] = (index + 0x9030) << 6;
		sources >>= 8;
		material = materials_of(device) + 1;
	}
	return push;
}

push_dword *__stdcall function_400900(push_dword *push)
{
	s_device *device = data_407488;
	dword sides = data_4076cc;
	float a, b, c, d;
	float power = materials_of(device)[0].power;
	push[0] = 0x1809e0;
	function_3fd6b0(power, &a, &b);
	function_3fd6b0(power * 0.5f, &c, &d);
	((float *)push)[1] = a;
	((float *)push)[2] = b;
	((float *)push)[3] = a + 1.0f - b;
	((float *)push)[4] = c;
	((float *)push)[5] = d;
	((float *)push)[6] = c + 1.0f - d;
	push += 7;
	while (sides != 0)
	{
		sides--;
		power = materials_of(device)[1].power;
		push[0] = 0x181e28;
		function_3fd6b0(power, &a, &b);
		function_3fd6b0(power * 0.5f, &c, &d);
		((float *)push)[1] = a;
		((float *)push)[2] = b;
		((float *)push)[3] = a + 1.0f - b;
		push += 7;
		((float *)push)[-3] = c;
		((float *)push)[-2] = d;
		((float *)push)[-1] = c + 1.0f - d;
	}
	return push;
}

// light from everywhere, for each side
push_dword *__stdcall function_400750(push_dword *push, dword sources)
{
	dword sides = data_4076cc;
	const s_material *material = materials_of(data_407488);
	dword color = data_407498[115];
	dword base_method = 0xc0a10, factor_method = 0xc03a8, alpha_method = 0x403b4;
	for (;;)
	{
		float red = (float)(color >> 16 & 0xff);
		float green = (float)(color >> 8 & 0xff);
		float blue = (float)(color & 0xff);
		red *= 0.003921569f;
		green *= 0.003921569f;
		blue *= 0.003921569f;
		float factor_red, factor_green, factor_blue;
		if (sources & 0xc)
		{
			factor_red = red;
			factor_green = green;
			factor_blue = blue;
			red = material->emissive[0];
			green = material->emissive[1];
			blue = material->emissive[2];
		}
		else if (sources & 3)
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
		material = materials_of(data_407488) + 1;
		color = data_407498[114];
		base_method = 0xc17a0;
		factor_method = 0xc17b0;
		alpha_method = 0x417ac;
	}
	return push;
}

// room for the next light; the position is put back first
__forceinline push_dword *next_push(s_device *device, push_dword *push)
{
	device->put = push;
	push_dword *start = push;
	if (push >= device->limit)
		start = function_3faae0(data_408648 >> 1, data_408648);
	return start;
}

__forceinline void push_float(push_dword *push, dword method, float a) { push[0] = method; ((float *)push)[1] = a; }

struct s_vector3 { float x, y, z; };
__forceinline void push_vector(push_dword *push, const float *v) { ((volatile float *)push)[0] = v[0]; ((volatile float *)push)[1] = v[1]; ((volatile float *)push)[2] = v[2]; }

void __stdcall function_400a20(s_device *device, dword changed)
{
	push_dword *start = begin_push(device);
	push_dword *push = start;
	if (changed & 0x1000)
	{
		dword specular = data_407498[103] != 0 || (device->flags & 0x40) ? 1 : 0;
		if (!(device->vertex_shader->flags & 0x12) && data_407498[102] != 0 && (device->field_1928 & ~0x10) != 1)
		{
			dword control = 1;
			if (specular != 0)
			{
				if (data_407498[104] != 0 && device->first_light != 0)
					control = 0x10001;
				push = function_400900(start);
			}
			push_1(push, 0x40294, control);
			push_1(push + 2, 0x40314, 1);
			push_1(push + 4, 0x403b8, 1);
			dword sources = function_4005c0();
			device->color_sources = sources;
			push_1(push + 6, 0x40298, sources);
			push = function_400750(push + 8, sources);
		}
		else
		{
			push_1(start, 0x40314, 0);
			push_1(start + 2, 0x403b8, specular);
			push_1(start + 4, 0x40294, 0x20001);
			push = start + 6;
		}
	}
	if (changed & 0xff8000)
	{
		dword sources = device->color_sources;
		push_1(push, 0x403bc, device->first_light);
		push += 2;
		for (dword i = 0; i < 8; i++)
		{
			const s_light *light = device->lights[i];
			float direction[3];
			if (light == 0)
				continue;
			if (!(changed & (0x10000 << i)))
			{
				if (changed & 0x8000)
					push = function_400660(next_push(device, push), light, sources, i);
				continue;
			}
			push = function_400660(next_push(device, push), light, sources, i);
			if (light->kind == 3)
			{
				float half[3];
				function_3fd020(direction, (const float *)light + 27, 0.0f, device->matrices[0]);
				function_3fcfe0(direction);
				half[0] = direction[0];
				half[1] = direction[1];
				half[2] = direction[2] - 1.0f;
				function_3fcfe0(half);
				push[0] = 0x41024 + i * 128;
				((volatile float *)push)[1] = 1e30f;
				push[2] = 0x181028 + i * 128;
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
				push_float(push, 0x41024 + i * 128, ((const float *)light)[19]);
				function_3fd020(position, light->position, 1.0f, device->matrices[0]);
				push[2] = 0x18105c + i * 128;
				{
					const volatile float *v = position;
					((volatile float *)push)[3] = v[0];
					((volatile float *)push)[4] = v[1];
					((volatile float *)push)[5] = v[2];
				}
				push[6] = ((const dword *)light)[21];
				push[7] = ((const dword *)light)[22];
				push[8] = ((const dword *)light)[23];
				push += 9;
				if (light->kind == 2)
				{
					function_3fd020(direction, (const float *)light + 27, 0.0f, device->matrices[0]);
					float scale = function_3fcf80(direction[2] * direction[2] + direction[1] * direction[1] + direction[0] * direction[0])
						* ((const float *)light)[33];
					push[0] = 0x1c1040 + i * 128;
					push[1] = ((const dword *)light)[30];
					push[2] = ((const dword *)light)[31];
					push[3] = ((const dword *)light)[32];
					{
						const volatile float *v = direction;
						((volatile float *)push)[4] = v[0] * scale;
						((volatile float *)push)[5] = v[1] * scale;
						((volatile float *)push)[6] = direction[2] * scale;
					}
					push[7] = ((const dword *)light)[34];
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
	function_3fae60(push, method, (const dword (*)[4])matrix);
	return push + 17;
}

// the inverse of a matrix for the normals
__forceinline push_dword *push_inverse(push_dword *push, dword method, const float *matrix, float *inverse)
{
	function_3fd180(inverse, matrix, data_4076d0 == 0);
	push[0] = method;
	memcpy((dword *)push + 1, inverse, 48);
	return push + 13;
}

// world, view and projection
void __stdcall function_400d90(dword changed, s_device *device)
{
	struct { s_matrix model, inverse, world, all; } m;
	if ((changed & 0x80000000) || (device->vertex_shader->flags & 0x12) || (device->field_1928 & ~0x10) == 1)
		return;
	push_dword *push = begin_push(device);
	function_3fd080(m.model.m, device->matrices[6], device->matrices[0]);
	push = push_matrix(push, 0x400480, m.model.m);
	if (device->field_950 != 0 || data_407498[102] != 0)
		push = push_inverse(push, 0x300580, m.model.m, m.inverse.m);
	if (data_4076bc == 0)
	{
		function_3fd080(m.all.m, m.model.m, device->matrix_980);
		push = push_matrix(push, 0x400680, m.all.m);
	}
	else
	{
		device->put = push_matrix(push, 0x400680, device->matrix_980);
		push_dword *start = begin_push(device);
		push = start;
		for (dword i = 1; i < 4; i++)
		{
			function_3fd080(m.world.m, device->matrices[6 + i], device->matrices[0]);
			push = push_matrix(push, 0x400480 + i * 64, m.world.m);
			if (device->field_950 != 0 || data_407498[102] != 0)
				push = push_inverse(push, 0x300580 + i * 64, m.world.m, m.inverse.m);
		}
	}
	device->put = push;
}

void __stdcall function_3ffa80(s_device *device);
dword __stdcall function_403400(s_device *device, dword changed);
void __stdcall function_4001f0(s_device *device);
void __stdcall function_400a20(s_device *device, dword changed);
void __stdcall function_400d90(dword changed, s_device *device);

// sends everything that is marked in data_407490
void __stdcall function_400fa0()
{
	dword changed = data_407490;
	s_device *device = data_407488;
	if (changed & 0x100)
		function_3ff920(device);
	if (changed & 0x800)
		changed = function_403400(device, changed);
	if (changed & 0x4000)
		function_3ffa80(device);
	if (changed & 0xf)
		function_3ffe00(device, changed);
	if (changed & 0x2000)
		function_400000(device);
	if (changed & 0x400)
		function_4001f0(device);
	if (changed & 0xff1000)
		function_400a20(device, changed);
	if (changed & 0x200)
		function_400d90(changed, device);
	data_407490 = changed & 0xc0000070;
}

extern const byte data_475cb4[];     // the vertex streams' numbers by the shader's use of them

void __stdcall function_401030(s_device *device, dword base)
{
	dword changed = data_407490;
	data_407490 = changed & ~0x50;
	if (changed & 0x3fffff8f)
		function_400fa0();
	if (changed & 0x40000000)
		return;
	if (!(changed & 0x40) && device->field_20 == base)
		return;
	const s_shader *shader = device->vertex_shader;
	device->field_20 = base;
	const byte *numbers = &data_475cb4[shader->flags & 0x10];
	push_dword *start = begin_push(device);
	push_dword *push = start;
	if (changed & 0x10)
	{
		start[0] = 0x401760;
		push = start + 1;
		for (dword i = 0; i < 16; i++)
		{
			dword number = numbers[i];
			*push++ = (data_408458[shader->slots[number].stream].stride << 8) + shader->slots[number].format;
		}
	}
	if (base == 0)
	{
		for (dword i = 0; i < 16; i++)
		{
			dword number = numbers[i];
			if (shader->slots[number].format != 2)
			{
				const s_stream_source *stream = &data_408458[shader->slots[number].stream];
				if (stream->buffer != 0)
				{
					push_1(push, 0x41720 + i * 4, stream->buffer->data + shader->slots[number].offset + stream->offset);
					push += 2;
				}
			}
		}
	}
	else
	{
		for (dword i = 0; i < 16; i++)
		{
			dword number = numbers[i];
			if (shader->slots[number].format != 2)
			{
				const s_stream_source *stream = &data_408458[shader->slots[number].stream];
				if (stream->buffer != 0)
				{
					push_1(push, 0x41720 + i * 4, stream->stride * base + stream->buffer->data + shader->slots[number].offset + stream->offset);
					push += 2;
				}
			}
		}
	}
	device->put = push;
}

void __stdcall function_4011e0(dword width, dword height, dword format, dword data, dword pitch, s_surface *surface)
{
	function_3fde00(width, height, 1, 1, format, pitch, 0, 0, &surface->format, &surface->size);
	surface->common = 0x50001;
	surface->lock = 0;
	surface->data = data;
	surface->parent = 0;
}
