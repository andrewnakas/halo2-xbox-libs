// Direct3D: device creation, the render states (each writes its method and value to the push buffer and keeps a copy), texture stage states.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

HRESULT __stdcall function_3fbc10(s_device *device, const s_parameters *parameters);

HRESULT __stdcall function_3f5240(dword adapter, dword type, void *window, dword flags, const s_parameters *parameters, s_device **result)
{
	if (data_40864c == 0)
		data_40864c = 0x80000;
	if (data_408648 == 0)
		data_408648 = 0x8000;
	data_407488 = &data_404fe0;
	data_405918 = 1;
	data_404fe0.flags |= flags & 0x10;
	HRESULT hr = function_3fbc10(&data_404fe0, parameters);
	if (FAILED(hr))
	{
		data_404fe0.function_3fc530();
		if (result != 0)
			*result = 0;
		memset(&data_404fe0, 0, sizeof(data_404fe0));
		data_407488 = 0;
		return hr;
	}
	if (result != 0)
		*result = &data_404fe0;
	return 0;
}

void __stdcall function_3f52f0(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_2(push, 0x80320, value, value);
	device->put = push + 3;
	data_4076f4 = value;
}

void __stdcall function_3f5330(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_1(push, 0x41e6c, value - 0x200);
	device->put = push + 2;
	data_407708 = value;
}

void __stdcall function_3f5370(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_1(push, 0x402a8, (value & 0xff00ff00) | (value & 0xff) << 16 | (value >> 16) & 0xff);
	device->put = push + 2;
	data_4076c0 = value;
}

void __stdcall function_3f53d0(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push[0] = 0x40308;
	if (value == 0)
	{
		push[1] = value;
		push += 2;
	}
	else
	{
		push[1] = 1;
		push_1(push + 2, 0x4039c, 0x404 + (value != data_4076e0));
		push += 4;
	}
	device->put = push;
	data_4076e4 = value;
}

void __stdcall function_3f5450(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_1(push, 0x403a0, value);
	device->put = push + 2;
	data_4076e0 = value;
	function_3f53d0(data_4076e4);
}

void __stdcall function_3f54a0(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_1(push, 0x403a4, value);
	device->put = push + 2;
	data_407490 |= 0x200;
	data_4076d0 = value;
}

void __stdcall function_3f54f0(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_1(push, 0x4030c, value != 0 && device->depth_buffer != 0 ? 1 : 0);
	push_1(push + 2, 0x41d78, data_4075e0);
	device->put = push + 4;
	dword old = data_4076d4;
	data_4076d4 = value;
	if (old == 2 || value == 2)
	{
		function_3f6840();
		function_3f6f40(device);
		push = begin_push(device);
		push = function_3f6390(push, device);
		push = function_3f6190(device, push);
		device->put = push;
	}
}

__forceinline dword stencil_mode()
{
	dword mode = 0;
	if (data_407720 != 0)
		mode = 2;
	if (data_40771c != 0 && (data_4076d8 == 0 || data_4076dc == 0x1e00))
		mode |= 1;
	return mode;
}

void __stdcall function_3f5590(dword value)
{
	s_device *device = data_407488;
	data_4076d8 = value;
	push_dword *push = begin_push(device);
	push_1(push, 0x41d84, stencil_mode());
	push_1(push + 2, 0x4032c, value != 0 && device->depth_buffer != 0 ? 1 : 0);
	device->put = push + 4;
}

void __stdcall function_3f5640(dword value)
{
	s_device *device = data_407488;
	data_4076dc = value;
	push_dword *push = begin_push(device);
	push_1(push, 0x41d84, stencil_mode());
	push_1(push + 2, 0x40370, value);
	device->put = push + 4;
}

void __stdcall function_3f56c0(dword value)
{
	s_device *device = data_407488;
	if (device->pixel_shader == 0)
	{
		push_dword *push = begin_push(device);
		*push++ = 0x400a60;
		dword i = 16;
		do
			*push++ = value;
		while (--i != 0);
		device->put = push;
	}
	data_4076e8 = value;
}

void __stdcall function_3f5730(dword value)
{
	s_device *device = data_407488;
	dword width = function_3fcf00(as_float(value) * device->field_964 * 8.0f + 0.5f);
	if (width > 0x1ff)
		width = 0x1ff;
	push_dword *push = begin_push(device);
	push_1(push, 0x40380, width);
	device->put = push + 2;
	data_40770c = value;
}

void __stdcall function_3f57a0(dword value)
{
	s_device *device = data_407488;
	dword enable = 0;
	if ((data_403a50[device->render_target->format_code()] & 0x3c) == 0x20)
		enable = value;
	if (enable != (device->flags & 1))
	{
		device->flags ^= 1;
		push_dword *push = begin_push(device);
		push_1(push, 0x40110, 0);
		push_1(push + 2, 0x40100, enable << 5 | 8);
		device->put = push + 4;
	}
	data_407714 = value;
}

void __stdcall function_3f5830(dword value)
{
	s_device *device = data_407488;
	data_407718 = value;
	push_dword *push = begin_push(device);
	device->put = function_3f6390(push, device);
}

void __stdcall function_3f5870(dword value)
{
	s_device *device = data_407488;
	data_40771c = value;
	push_dword *push = begin_push(device);
	push_1(push, 0x41d84, stencil_mode());
	device->put = push + 2;
}

void __stdcall function_3f58e0(dword value)
{
	s_device *device = data_407488;
	data_407720 = value;
	push_dword *push = begin_push(device);
	push_1(push, 0x41d84, stencil_mode());
	device->put = push + 2;
}

void __stdcall function_3f5950(dword value)
{
	data_407724 = value;
	function_3f6440();
}

void __stdcall function_3f5970(dword value)
{
	data_407728 = value;
	function_3f6440();
}

void __stdcall function_3f5990(dword value)
{
	data_40772c = value;
	function_3f6440();
}

__forceinline void set_simple(dword state, dword method, dword value)
{
	function_3f5cf0(method, value);
	data_407498[state] = value;
}

void __stdcall function_3f59b0(dword value)
{
	dword enable = value != 0;
	float units = -(float)value;
	float slope = units * 0.25f;
	set_simple(77, 0x40384, as_dword(slope));
	set_simple(78, 0x40388, as_dword(units));
	set_simple(79, 0x40330, enable);
	set_simple(80, 0x40334, enable);
	set_simple(81, 0x40338, enable);
	data_4076ec = value;
}

void __stdcall function_3f5a60(dword value)
{
	s_device *device = data_407488;
	data_407700 = value;
	if (device->render_target == device->back_buffer)
		function_3f6520(device, 0);
}

void __stdcall function_3f5a90(dword value)
{
	s_device *device = data_407488;
	data_407704 = value;
	if (device->render_target != device->back_buffer)
		function_3f6520(device, 0);
}

void __stdcall function_3f5ac0(dword value)
{
	s_device *device = data_407488;
	data_4076f8 = value;
	function_3f6f40(device);
	function_3f63f0(device);
	push_dword *push = begin_push(device);
	device->put = function_3f6190(device, push);
}

void __stdcall function_3f5b00(dword value)
{
	s_device *device = data_407488;
	data_4076fc = value;
	function_3f63f0(device);
}

void __stdcall function_3f5b20(dword value)
{
	s_device *device = data_407488;
	data_407710 = value;
	function_3f63f0(device);
}

void __stdcall function_3f5b40(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	if (value == 0)
	{
		push_1(push, 0x417bc, value);
		push += 2;
	}
	else
	{
		push_2(push, 0x817bc, 1, value);
		push += 3;
	}
	device->put = push;
	data_4076f0 = value;
}

void __stdcall function_3f5ba0(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	dword back = data_4076c8;
	if (data_4076cc == 0)
		back = value;
	push_2(push, 0x8038c, value, back);
	device->put = push + 3;
	data_4076c4 = value;
}

void __stdcall function_3f5bf0(dword value)
{
	data_4076c8 = value;
	function_3f5ba0(data_4076c4);
}

void __stdcall function_3f5c10(dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_1(push, 0x417c4, value);
	device->put = push + 2;
	if (value != 0)
		data_407490 |= 0x9000;
	data_4076cc = value;
	function_3f5ba0(data_4076c4);
}

void __stdcall function_3f5c70(dword value)
{
	s_device *device = data_407488;
	data_407490 |= 0x200;
	push_dword *push = begin_push(device);
	push_1(push, 0x40328, value);
	device->put = push + 2;
	data_4076bc = value;
}

void __stdcall function_3f5cc0(dword value)
{
	data_407488->field_790 = value;
	data_407490 |= 0x4000;
	data_4076b8 = value;
}

// the render states that are one method and one value
// @asm 0x3f5cf0
__declspec(naked) void __fastcall function_3f5cf0(dword method, dword value)
{
	__asm
	{
again:
		mov eax, [data_404fe0]
		add eax, 8
		cmp eax, [data_404fe0 + 4]
		jae full
		mov [data_404fe0], eax
		mov [eax - 8], ecx
		mov [eax - 4], edx
		ret
full:
		push edx
		push ecx
		call function_3fac20
		pop ecx
		pop edx
		jmp again
	}
}

void __stdcall function_3f5d20(dword stage, dword value)
{
	s_device *device = data_407488;
	data_404e40[stage][0] = value;
	dword filter = 0;
	dword anisotropic = 0;
	dword source = value;
	push_dword *push = begin_push(device);
	dword mode = value & 0xffff0000;
	if (mode != 0)
	{
		push[0] = 0x41964 + stage * 4;
		push[1] = 0xff000000;
		push += 2;
		source = stage;
		switch (mode)
		{
		case 0x10000:
			filter = 0x8511;
			anisotropic = 1;
			break;
		case 0x20000:
			filter = 0x2400;
			break;
		case 0x30000:
			filter = 0x8512;
			anisotropic = 1;
			break;
		case 0x40000:
			filter = 0x2401;
			break;
		default:
			__assume(0);
		}
	}
	data_475cbd[stage] = source + 9;
	push[0] = 0xc03c0 + stage * 16;
	push[1] = filter;
	push[2] = filter;
	push[3] = filter;
	device->put = push + 4;
	if (device->field_950 == 0 && anisotropic != 0)
		data_407490 |= 0x200;
	device->field_950 = (device->field_950 & ~(1 << stage)) | anisotropic << stage;
	data_407490 |= 0x47f;
}

void __stdcall function_3f5e30(dword stage, dword type, dword value)
{
	s_device *device = data_407488;
	dword unit = device->pixel_shader != 0 ? stage : stage + 1;
	if (unit & 3)
	{
		push_dword *push = begin_push(device);
		push[0] = 0x41ad0 + (unit * 16 + type) * 4;
		push[1] = value;
		device->put = push + 2;
	}
	data_404dd0[stage][type] = value;
}

void __stdcall function_3f5ea0(dword stage, dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push[0] = 0x41b24 + stage * 64;
	push[1] = value;
	device->put = push + 2;
	data_404dd0[stage][29] = value;
}

void __stdcall function_3f5ef0(dword stage, dword value)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push[0] = 0x40ae0 + stage * 4;
	push[1] = value;
	device->put = push + 2;
	data_404dd0[stage][30] = value;
}

void __stdcall function_3f5f30(dword stage, dword type, dword value)
{
	if ((int)type < 12)
	{
		data_407490 |= 1 << stage;
		data_404dd0[stage][type] = value;
	}
	else if (type == 12)
	{
		data_407490 |= value < 0x19 ? 0x800 : 0x480f;
		data_404dd0[stage][12] = value;
	}
	else if ((int)type < 22)
	{
		data_407490 |= data_43e5e8[type];
		data_404dd0[stage][type] = value;
	}
	else if (type == 28)
		function_3f5d20(stage, value);
	else if (type == 29)
		function_3f5ea0(stage, value);
	else if (type == 30)
		function_3f5ef0(stage, value);
	else if ((int)type <= 27)
		function_3f5e30(stage, type, value);
}

struct s_six { dword values[6]; };

push_dword *__stdcall function_3f5ff0(push_dword *push, s_device *device)
{
	dword stage = device->pixel_shader != 0;
	for (dword method = 0x181b68; method <= 0x181be8; method += 0x40, stage++)
	{
		push[0] = method;
		*(s_six *)(push + 1) = *(s_six *)&data_404dd0[stage][22];
		push += 7;
	}
	return push;
}

struct s_vector4 { float x, y, z, w; };

void __stdcall function_3f6060(s_vector4 *offset, s_vector4 *scale)
{
	s_device *device = data_407488;
	float x = (float)device->viewport_x * device->field_95c + device->field_ef8;
	float y = (float)device->viewport_y * device->field_960 + device->field_efc;
	if ((device->flags & 0x8000) && data_4076f8 != 0)
	{
		x -= 0.5f;
		y -= 0.5f;
	}
	float half_width = (float)device->viewport_width * device->field_95c * 0.5f;
	float half_height = (float)device->viewport_height * device->field_960 * -0.5f;
	float depth = (device->viewport_far - device->viewport_near) * device->field_948;
	float near_depth = device->viewport_near * device->field_948;
	offset->x = half_width + x;
	float upper = -half_height;
	offset->y = upper + y;
	offset->z = near_depth;
	offset->w = 0.0f;
	scale->x = half_width;
	scale->y = half_height;
	scale->z = depth;
	scale->w = 0.0f;
}

push_dword *__stdcall function_3f6190(s_device *device, push_dword *push)
{
	if (device->vertex_shader->flags & 0x12)
	{
		s_vector4 scale, offset;
		function_3f6060(&offset, &scale);
		if (!(device->flags & 0x200))
		{
			push_vector(push, 0x100a20, &offset.x);
			push_vector(push + 5, 0x100af0, &scale.x);
			push += 10;
		}
		if (!(device->field_1c18 & 2))
		{
			if (data_4076d4 == 2)
			{
				device->field_1c10 = device->field_944 * device->field_93c * device->field_948;
				device->field_1c14 = device->field_948;
			}
			else
			{
				device->field_1c10 = 0.0f;
				device->field_1c14 = device->field_948;
			}
		}
		return push_two(push, 0x80394, device->field_1c10, device->field_1c14);
	}
	else
	{
		float x = (float)device->viewport_x * device->field_95c + device->field_ef8;
		float y = (float)device->viewport_y * device->field_960 + device->field_efc;
		if ((device->flags & 0x8000) && data_4076f8 != 0)
		{
			x -= 0.5f;
			y -= 0.5f;
		}
		push[0] = 0x100a20;
		((float *)push)[1] = x;
		((float *)push)[2] = y;
		((float *)push)[3] = 0.0f;
		((float *)push)[4] = 0.0f;
		push += 5;
		if (!(device->field_1c18 & 1))
		{
			if (data_4076d4 == 2)
			{
				device->field_1c08 = device->field_944 * device->field_93c * device->field_948;
				device->field_1c0c = device->field_948;
			}
			else
			{
				device->field_1c08 = device->viewport_near * device->field_948;
				device->field_1c0c = device->viewport_far * device->field_948;
			}
		}
		return push_two(push, 0x80394, device->field_1c08, device->field_1c0c);
	}
}

push_dword *__stdcall function_3f6390(push_dword *push, s_device *device)
{
	dword mode = 0x100001;
	if (data_407718 != 0)
		mode = 0x10100001;
	if (data_4076d4 == 2)
		mode |= 0x10000;
	if (device->depth_buffer != 0)
	{
		dword format = device->depth_buffer->format_code();
		if (format == 0x2d || format == 0x2b || format == 0x31 || format == 0x2f)
			mode |= 0x1000;
	}
	push_1(push, 0x40290, mode);
	return push + 2;
}

void __stdcall function_3f63f0(s_device *device)
{
	dword mode = data_4076fc << 16 | data_407710;
	if ((device->flags & 0x8000) && data_4076f8 != 0)
		mode |= 1;
	push_dword *push = begin_push(device);
	push_1(push, 0x41d7c, mode);
	device->put = push + 2;
}

void __stdcall function_3f6440()
{
	s_device *device = data_407488;
	((dword *)&device->miniport)[0x200] &= ~8;
	if (data_40772c != 0)
		((dword *)&device->miniport)[0x200] |= 8;
	((dword *)&device->miniport)[0x201] &= ~0x18100000;
	if (data_407724 != 0)
		((dword *)&device->miniport)[0x201] |= 0x100000;
	if (data_407728 != 0)
		((dword *)&device->miniport)[0x201] |= 0x8000000;
	push_dword *push = begin_push(device);
	push_1(push, 0x40110, 0);
	push_2(push + 2, 0x81d8c, 0x400094, ((dword *)&device->miniport)[0x200]);
	push_1(push + 5, 0x40100, 9);
	push_2(push + 7, 0x81d8c, 0x400b80, ((dword *)&device->miniport)[0x201]);
	push_1(push + 10, 0x40100, 9);
	device->put = push + 12;
}

void __stdcall function_3f6520(s_device *device, void *viewport)
{
	float scale_x, scale_y;
	dword width, height, mode;
	if (device->render_target == device->back_buffer)
	{
		float x = device->field_96c;
		float y = device->field_970;
		mode = data_407700;
		width = function_3fcf00((float)device->front_buffer->width() * x + 0.5f);
		height = function_3fcf00((float)device->front_buffer->height() * y + 0.5f);
		scale_x = x;
		scale_y = y;
		if (width >= device->back_buffer->width())
			width = device->back_buffer->width();
		if (height >= device->back_buffer->height())
			height = device->back_buffer->height();
	}
	else
	{
		scale_x = 1.0f;
		scale_y = 1.0f;
		mode = data_407704;
		s_surface *target = device->render_target;
		dword w = target->width();
		dword h = target->height();
		width = w;
		height = h;
	}
	dword format = device->field_1a0c;
	dword columns = width, rows = height;
	device->flags &= ~0x8000;
#define width columns
#define height rows
	if (mode != 0 && !(format & 0x200))
	{
		device->flags |= 0x8000;
		scale_x *= 0.5f;
		width = (width + 1) >> 1;
		if (mode == 2)
		{
			scale_y *= 0.5f;
			height = (height + 1) >> 1;
			format |= 0x2000;
		}
		else
			format |= 0x1000;
	}
	device->field_95c = scale_x;
	device->field_960 = scale_y;
	device->field_954 = width;
	device->field_958 = height;
	float scale = scale_x < scale_y ? scale_x : scale_y;
	push_dword *push = begin_push(device);
	push_1(push, 0x40208, format);
	push += 2;
	if (device->field_964 != scale)
	{
		device->field_964 = scale;
		device->field_968 = data_403ad8[function_3fcf00(scale + scale + 0.5f)];
		data_407490 |= 0x10f;
		dword line = function_3fcf00(as_float(data_40770c) * scale * 8.0f + 0.5f);
		if (line > 0x1ff)
			line = 0x1ff;
		push_1(push, 0x40380, line);
		push += 2;
	}
	device->put = push;
	function_3f63f0(device);
	if (device->vertex_shader->flags & 2)
		function_3f6f40(device);
	function_3f8100(viewport);
}

// the render states that have a function of their own, from number 136 on
extern void (__stdcall *const data_403af8[])(dword) =
{
	function_3f5cc0, function_3f5c70, function_3f5370, function_3f5ba0, function_3f5bf0, function_3f5c10,
	function_3f54a0, function_3f54f0, function_3f5590, function_3f5640, function_3f5450, function_3f53d0,
	function_3f56c0, function_3f59b0, function_3f5b40, function_3f52f0, function_3f5ac0, function_3f5b00,
	function_3f5a60, function_3f5a90, function_3f5330, function_3f5730, function_3f5b20, function_3f57a0,
	function_3f5830, function_3f5870, function_3f58e0, function_3f5950, function_3f5970, function_3f5990,
};
