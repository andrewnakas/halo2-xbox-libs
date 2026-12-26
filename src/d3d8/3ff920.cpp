// Direct3D: sending the state that was put off until the next draw: points, texture programs and filters, fog, texture coordinates, lights,
// matrices, vertex streams; pictures for the performance tool.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

push_dword *__stdcall function_3f6b70(push_dword *push, const dword *program, dword count);
void __stdcall function_3fcfe0(float *vector);
float __stdcall function_3fcf80(float value);
void __stdcall function_3fd020(float *result, const float *vector, float w, const float *matrix);
dword __stdcall function_3fd180(const float *matrix, float *result, dword normalize);
void __stdcall function_3fd6b0(float power, float *a, float *b);

// point size and its attenuation
void __stdcall function_3ff920(s_device *device)
{
	push_dword *start = begin_push(device);
	float least = as_float(data_407498[117]);
	float most = as_float(data_407498[123]);
	float size = as_float(data_407498[116]);
	dword scaled = data_407498[119];
	push_dword *push = start;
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
		float factor = most / ((float)device->viewport_height * size);
		factor *= factor;
		((dword *)start)[0] = 0x200a30;
		((float *)start)[1] = a * factor;
		((float *)start)[2] = b * factor;
		((float *)start)[3] = c * factor;
		((float *)start)[4] = most;
		((float *)start)[5] = most;
		((float *)start)[6] = most;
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

__forceinline dword stage_program(dword control, dword operation)
{
	dword program = 1;
	if (control & 0x80000000)
		program = 0;
	else if (operation == 0x19)
		program = 6;
	else if (operation == 0x1a)
		program = 7;
	else if (control & 4)
		program = 3;
	else if ((control & 0x40000000) || (control & 0xf0) == 0x30)
		program = 2;
	return program;
}

__forceinline dword first_stage_program(dword control)
{
	dword program = 1;
	if (control & 0x80000000)
		program = 0;
	else if (control & 4)
		program = 3;
	else if ((control & 0x40000000) || (control & 0xf0) == 0x30)
		program = 2;
	return program;
}

// a pixel shader's program made to fit the kind of texture that is set
__forceinline dword fitting_program(dword program, dword control)
{
	if ((control & 0x80000000) && program != 4 && program != 5 && program != 10 && program != 17)
		program = 0;
	else if (program >= 1 && program <= 3)
	{
		if (control & 4)
			program = 3;
		else if (!(control & 0x40000000) && (control & 0xf0) != 0x30)
			program = 1;
		else
			program = 2;
	}
	else if (program == 13 || program == 14)
		program = control & 4 ? 14 : 13;
	return program;
}

void __stdcall function_3ffa80(s_device *device)
{
	dword programs;
	if (device->pixel_shader == 0)
	{
		programs = stage_program(device->field_c[3], data_404dd0[2][12]);
		programs = programs << 5 | stage_program(device->field_c[2], data_404dd0[1][12]);
		programs = programs << 5 | stage_program(device->field_c[1], data_404dd0[0][12]);
		programs = programs << 5 | first_stage_program(device->field_c[0]);
	}
	else
	{
		programs = device->field_790;
		if (device->field_78c != 0)
		{
			dword wanted = programs;
			programs = fitting_program(wanted >> 15 & 0x1f, device->field_c[3]);
			programs = programs << 5 | fitting_program(wanted >> 10 & 0x1f, device->field_c[2]);
			programs = programs << 5 | fitting_program(wanted >> 5 & 0x1f, device->field_c[1]);
			programs = programs << 5 | fitting_program(wanted & 0x1f, device->field_c[0]);
		}
	}
	push_dword *push = begin_push(device);
	push_1(push, 0x41e70, programs);
	device->put = push + 2;
}

extern const dword data_4039c4[];

void __stdcall function_3ffe00(s_device *device, dword changed)
{
	for (dword i = 0; i < 4; i++)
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
			dword border = states[12] < 0x19 ? states[10] : 0xc0000000;
			dword filter = data_4039c4[states[5] + minimum * 3] | detail & 0x1fff | magnify << 24 | border | kernel;
			push_dword *push = begin_push(device);
			push_2(push, 0x81b08 + i * 64, address, control);
			push_1(push + 3, 0x41b14 + i * 64, filter);
			device->put = push + 5;
		}
		changed >>= 1;
	}
}

// fog
void __stdcall function_400000(s_device *device)
{
	function_3f6f40(device);
	if (data_407498[92] != 0)
	{
		float start = as_float(data_407498[94]);
		float end = as_float(data_407498[95]);
		float density = as_float(data_407498[96]);
		dword kind = (data_407498[97] == 0) + 1;
		dword formula;
		if (data_407498[93] == 0)
		{
			start = 1.0f;
			end = 1.0f;
			formula = 0x2601;
			kind = 0;
		}
		else if (data_407498[93] == 3)
		{
			float slope = start != end ? 1.0f / (end - start) : 8192.0f;
			formula = 0x2601;
			start = end * slope + 1.0f;
			end = -slope;
		}
		else if (data_407498[93] == 1)
		{
			start = 1.5f;
			formula = 0x800;
			end = density * -0.090168074f;
		}
		else
		{
			start = 1.5f;
			formula = 0x801;
			end = density * -0.212330028f;
		}
		push_dword *push = begin_push(device);
		push_2(push, 0x802a0, kind, 1);
		push_1(push + 3, 0x4029c, formula);
		push_3(push + 5, 0xc09c0, as_dword(start), as_dword(end), 0);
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
	if (data_407498[105] == 0)
		return 0;
	dword sources = data_407498[106];
	sources = sources << 2 | data_407498[107];
	sources = sources << 2 | data_407498[108];
	sources = sources << 2 | data_407498[109];
	sources = sources << 2 | data_407498[110];
	sources = sources << 2 | data_407498[111];
	sources = sources << 2 | data_407498[112];
	sources = sources << 2 | data_407498[113];
	dword flags = data_407488->vertex_shader->flags;
	if (!(flags & 0x400))
		sources &= ~0x55;
	if (!(flags & 0x800))
		sources &= ~0xaa;
	if (!(flags & 0x1000))
		sources &= ~0x5500;
	if (!(flags & 0x2000))
		sources &= ~0xaa00;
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

__forceinline void push_product(push_dword *push, const float *a, const float *b)
{
	((float *)push)[0] = a[0] * b[0];
	((float *)push)[1] = a[1] * b[1];
	((float *)push)[2] = a[2] * b[2];
}

__forceinline void push_three(push_dword *push, const float *a)
{
	((float *)push)[0] = a[0];
	((float *)push)[1] = a[1];
	((float *)push)[2] = a[2];
}

push_dword *__stdcall function_400660(push_dword *push, const s_light *light, dword sources, dword index)
{
	dword sides = data_4076cc;
	const s_material *material = materials_of(data_407488);
	push[0] = (index + 0x4820) << 7;
	for (;;)
	{
		if (!(sources & 0xc))
			push_product(push + 1, material->ambient, light->ambient);
		else
			push_three(push + 1, light->ambient);
		if (!(sources & 0x30))
			push_product(push + 4, material->diffuse, light->diffuse);
		else
			push_three(push + 4, light->diffuse);
		if (!(sources & 0xc0))
			push_product(push + 7, material->specular, light->specular);
		else
			push_three(push + 7, light->specular);
		push += 10;
		if (sides-- == 0)
			break;
		push[0] = (index + 0x9030) << 6;
		sources >>= 8;
		material = materials_of(data_407488) + 1;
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
	for (; sides != 0; sides--)
	{
		power = materials_of(device)[1].power;
		push[0] = 0x181e28;
		function_3fd6b0(power, &a, &b);
		function_3fd6b0(power * 0.5f, &c, &d);
		((float *)push)[1] = a;
		((float *)push)[2] = b;
		((float *)push)[3] = a + 1.0f - b;
		((float *)push)[4] = c;
		((float *)push)[5] = d;
		((float *)push)[6] = c + 1.0f - d;
		push += 7;
	}
	return push;
}

void __stdcall function_3ffa80(s_device *device);
s_device *__stdcall function_403400(s_device *device, dword changed);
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
		changed = (dword)function_403400(device, changed);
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

extern const s_shader::s_slot *data_475cb4;     // the vertex streams' numbers by the shader's use of them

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
	const byte *numbers = (const byte *)data_475cb4 + (shader->flags & 0x10);
	push_dword *push = begin_push(device);
	if (changed & 0x10)
	{
		push[0] = 0x401760;
		push++;
		for (dword i = 0; i < 16; i++)
		{
			const s_shader::s_slot *slot = &shader->slots[numbers[i]];
			*push++ = (data_408458[slot->stream].stride << 8) + slot->format;
		}
	}
	if (base == 0)
	{
		for (dword i = 0; i < 16; i++)
		{
			const s_shader::s_slot *slot = &shader->slots[numbers[i]];
			if (slot->format != 2)
			{
				const s_stream_source *stream = &data_408458[slot->stream];
				if (stream->buffer != 0)
				{
					push_1(push, 0x41720 + i * 4, stream->buffer->data + slot->offset + stream->offset);
					push += 2;
				}
			}
		}
	}
	else
	{
		for (dword i = 0; i < 16; i++)
		{
			const s_shader::s_slot *slot = &shader->slots[numbers[i]];
			if (slot->format != 2)
			{
				const s_stream_source *stream = &data_408458[slot->stream];
				if (stream->buffer != 0)
				{
					push_1(push, 0x41720 + i * 4, stream->stride * base + stream->buffer->data + slot->offset + stream->offset);
					push += 2;
				}
			}
		}
	}
	device->put = push;
}

extern dword data_408668, data_40869c;

void __stdcall function_4011e0(dword width, dword height, dword format, dword data, dword pitch, s_surface *surface)
{
	function_3fde00(width, height, 1, 1, format, pitch, 0, 0, &surface->format, &surface->size);
	surface->common = 0x50001;
	surface->lock = 0;
	surface->data = data;
	surface->parent = 0;
}

void __stdcall function_4015e0()
{
	if ((data_407488->field_8d8 & 0x10) && (data_40869c & 0x70) && data_408668 == 0xffffffff)
	{
		data_408668 = data_407498[127];
		switch (data_40869c >> 4 & 7)
		{
		case 1:
			data_407498[127] = 1;
			break;
		case 2:
			data_407498[127] = 2;
			break;
		case 3:
			data_407498[127] = 4;
			break;
		case 4:
			data_407498[127] = 0x80000000;
			break;
		case 5:
			data_407498[127] = 0x80000001;
			break;
		case 6:
			data_407498[127] = 0x80000002;
			break;
		case 7:
			data_407498[127] = 0x80000004;
			break;
		}
	}
}
