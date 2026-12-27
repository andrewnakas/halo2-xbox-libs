// Direct3D: viewport transform, vertex shaders and their constants, vertex streams, render targets.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

struct __declspec(align(16)) s_matrix { float m[4][4]; };

void __stdcall function_3f6840()
{
	s_device *device = data_407488;
	float scale_x = (float)device->viewport_width * device->field_95c * 0.5f;
	float offset_x = scale_x;
	float scale_y = (float)device->viewport_height * device->field_960 * -0.5f;
	float offset_y = -scale_y;
	float scale_z = (device->viewport_far - device->viewport_near) * device->field_948;
	float offset_z = device->field_948 * device->viewport_near;
	float w;
	if (data_4076d4 == 2)
	{
		w = device->field_944 * device->field_948;
		scale_x *= w;
		scale_y *= w;
		scale_z *= w;
		offset_x *= w;
		offset_y *= w;
		offset_z *= w;
	}
	else
		w = 1.0f;
	s_matrix matrix;
	memset(&matrix, 0, sizeof(matrix));
	matrix.m[0][0] = scale_x;
	matrix.m[1][1] = scale_y;
	matrix.m[2][2] = scale_z;
	matrix.m[3][0] = offset_x;
	matrix.m[3][1] = offset_y;
	matrix.m[3][2] = offset_z;
	matrix.m[3][3] = w;
	function_3fd080(device->matrix_980, device->matrices[1], matrix.m[0]);
	data_407490 |= 0x200;
}

extern const dword data_403f00[4];

// a shader that stands for a vertex format
void __stdcall function_3f6980(s_shader *shader, dword format)
{
	shader->flags = 0;
	shader->field_10 = 0;
	for (dword i = 0; i < 16; i++)
		shader->slots[i].format = 2;
	dword position = format & 0xe;
	dword offset = 0;
	if (position == 4)
	{
		shader->flags |= 2;
		shader->slots[0].format = 0x42;
		offset = 16;
	}
	else if (position != 0)
	{
		shader->slots[0].format = 0x32;
		offset = 12;
		if (position >= 6)
		{
			dword weights = ((position - 6) >> 1) + 1;
			shader->slots[1].offset = 12;
			shader->slots[1].format = weights << 4 | 2;
			offset = weights * 4 + 12;
		}
	}
	if (format & 0x10)
	{
		shader->slots[2].offset = offset;
		shader->slots[2].format = 0x32;
		offset += 12;
	}
	if (format & 0x40)
	{
		shader->slots[3].offset = offset;
		shader->slots[3].format = 0x40;
		shader->flags |= 0x400;
		offset += 4;
	}
	if (format & 0x80)
	{
		shader->slots[4].offset = offset;
		shader->slots[4].format = 0x40;
		shader->flags |= 0x800;
		offset += 4;
	}
	dword count = (format >> 8) & 0xf;
	dword sizes = format >> 16;
	for (dword i = 0; i < count; i++)
	{
		dword size = data_403f00[sizes & 3];
		shader->slots[9 + i].offset = offset;
		shader->slots[9 + i].format = size << 4 | 2;
		shader->field_10 |= size << (i * 8);
		offset += size * 4;
		sizes >>= 2;
	}
}

// keeps copies of what a shader's push buffer code loads
void __stdcall function_3f6ac0(s_shader *shader, dword address)
{
	const dword *source = shader->program;
	byte *constants;
	byte *program = (byte *)data_407488->program[address];
	do
	{
		dword command = *source++;
		dword count = command >> 18;
		if (count == 1)
			constants = (byte *)data_407738[*source];
		else
		{
			dword bytes = count * 4;
			if ((command & 0xffff) == 0xb00)
			{
				memcpy(program, source, bytes);
				program += bytes;
			}
			else
			{
				memcpy(constants, source, bytes);
				constants += bytes;
			}
		}
		source += count;
	}
	while (*source != 0);
}

push_dword *__stdcall function_3f6b70(push_dword *push, const dword *program, dword count)
{
	do
	{
		dword part = count < 32 ? count : 32;
		push[0] = (part << 18) + 0xb00;
		dword bytes = part * 4;
		memcpy((dword *)push + 1, program, bytes);
		program += part;
		push += part + 1;
		count -= part;
	}
	while (count != 0);
	return push;
}

void __stdcall function_3f6bd0(dword handle, dword address)
{
	s_device *device = data_407488;
	s_shader *shader = (s_shader *)(handle - 1);
	if (!(device->flags & 0x10))
		function_3f6ac0(shader, address);
	dword count = shader->program_size;
	push_dword *push = reserve_push(count + 2);
	push_1(push, 0x41e9c, address);
	memcpy((dword *)push + 2, shader->program, count * 4);
	device->put = push + 2 + count;
}

void __stdcall function_3f6c60(const dword *code, dword address)
{
	s_device *device = data_407488;
	dword count = ((const word *)code)[1] * 4;
	if (!(device->flags & 0x10))
		memcpy(device->program[address], code + 1, count * 4);
	push_dword *push = reserve_push(count + 19);
	push_1(push, 0x41e9c, address);
	device->put = function_3f6b70(push + 2, code + 1, count);
}

void __stdcall function_3f6cf0(const s_shader::s_slot *slots, dword address)
{
	if (slots != 0)
	{
		memcpy(data_408518.slots, slots, sizeof(data_408518.slots));
		function_3f6d50((dword)&data_408518 | 1, address);
	}
	else
	{
		s_device *device = data_407488;
		push_dword *push = begin_push(device);
		push_1(push, 0x41ea0, address);
		device->field_79c = address;
		device->put = push + 2;
	}
}

void __stdcall function_3f6d50(dword handle, dword address)
{
	s_device *device = data_407488;
	if (handle != 0)
	{
		s_shader *shader = (s_shader *)(handle - 1);
		dword flags = device->vertex_shader->flags;
		data_407490 |= 0x70;
		device->vertex_shader = shader;
		device->vertex_shader_handle = handle;
		if ((shader->flags ^ flags) & 0x13)
		{
			data_407490 |= 0x1000;
			push_dword *push = begin_push(device);
			push = function_3f6190(device, push);
			push_2(push, 0x81e94, 6, shader->flags & 1);
			device->put = push + 3;
		}
	}
	push_dword *push = begin_push(device);
	push_1(push, 0x41ea0, address);
	device->put = push + 2;
	device->field_79c = address;
}

extern const dword data_403ca0[12];

void __stdcall function_3f6e10(dword mode)
{
	s_device *device = data_407488;
	if (mode & 0x10)
		device->flags |= 0x200;
	else
		device->flags &= ~0x200;
	mode &= ~0x10;
	device->field_1928 = mode;
	if (mode == 0)
	{
		data_407490 |= 0x1600;
		push_dword *push = begin_push(device);
		push_1(push, 0x41ea4, 60);
		push[2] = 0x300b80;
		memcpy((dword *)push + 3, data_403ca0, sizeof(data_403ca0));
		push_dword *matrices = push + 15;
		function_3fae60(matrices, 0x400840, (const dword (*)[4])data_403a98);
		function_3fae60(matrices + 17, 0x400880, (const dword (*)[4])data_403a98);
		function_3fae60(matrices + 34, 0x4008c0, (const dword (*)[4])data_403a98);
		function_3fae60(matrices + 51, 0x400900, (const dword (*)[4])data_403a98);
		push_color(matrices + 68, 0x1009d0, 0.0f, 0.0f, 1.0f, 0.0f);
		push_color(matrices + 73, 0x100a50, 0.0f, 0.0f, 0.0f, 1.0f);
		device->put = matrices + 78;
	}
}

extern const dword data_403cd0[48];
extern const dword data_403d90[44];
extern const dword data_403e40[48];

// the program that passes transformed vertices through
void __stdcall function_3f6f40(s_device *device)
{
	if (!(device->vertex_shader->flags & 2))
		return;
	const dword *program;
	dword count;
	if (data_40760c == 0)
	{
		program = data_403e40;
		count = 48;
	}
	else if (device->flags & 2)
	{
		count = 44;
		program = data_403d90;
	}
	else
	{
		program = data_403cd0;
		count = 48;
	}
	push_dword *push = reserve_push(count + 30);
	push_1(push, 0x41ea4, 0);
	push[2] = 0x200b80;
	float w = data_4076d4 == 2 ? device->field_948 * device->field_944 : 1.0f;
	((float *)push)[3] = device->field_95c;
	((float *)push)[4] = device->field_960;
	((float *)push)[5] = device->field_948;
	((float *)push)[6] = w;
	float half = 0.0f;
	if ((device->flags & 0x8000) && data_4076f8 != 0)
		half = 0.5f;
	((float *)push)[7] = device->field_ef8 - half;
	((float *)push)[8] = device->field_efc - half;
	((float *)push)[9] = 0.0f;
	((float *)push)[10] = 0.0f;
	push_1(push + 11, 0x41e9c, 0);
	device->put = function_3f6b70(push + 13, program, count);
}

void __stdcall function_3f7060(dword handle)
{
	s_device *device = data_407488;
	dword flags = device->vertex_shader->flags;
	dword sizes = device->vertex_shader->field_10;
	s_shader *shader;
	if (handle & 1)
	{
		shader = (s_shader *)(handle - 1);
		if (shader->flags & 0x10)
		{
			function_3f6bd0(handle, 0);
			function_3f6d50(handle, 0);
			return;
		}
	}
	else
	{
		shader = &data_408340;
		function_3f6980(shader, handle);
	}
	data_407490 |= 0x70;
	if (sizes != shader->field_10)
		data_407490 |= 0x400;
	if (flags != shader->flags)
		data_407490 |= 0x1600;
	device->vertex_shader_handle = handle;
	device->vertex_shader = shader;
	device->field_79c = 0;
	push_dword *push = begin_push(device);
	if (!(shader->flags & 0x400))
	{
		push_1(push, 0x4194c, 0xffffffff);
		push += 2;
	}
	if (!(shader->flags & 0x800))
	{
		push_1(push, 0x41950, 0);
		push += 2;
	}
	if (!(shader->flags & 0x1000))
	{
		push_1(push, 0x4195c, 0xffffffff);
		push += 2;
	}
	if (!(shader->flags & 0x2000))
	{
		push_1(push, 0x41960, 0);
		push += 2;
	}
	if (shader->flags & 2)
	{
		push = function_3f6190(device, push);
		push_1(push, 0x41ea0, 0);
		push_2(push + 2, 0x81e94, 6, 0);
		device->put = push + 5;
		function_3f6f40(device);
		return;
	}
	if ((shader->flags ^ flags) & 0x12)
	{
		push_1(push, 0x41e94, 4);
		push += 2;
		push = function_3f6190(device, push);
	}
	device->put = push;
}

// setting one constant (retail has these four in assembly)
// @asm 0x3f71d0
__declspec(naked) void __fastcall function_3f71d0(dword index, const float *value)
{
	__asm
	{
		push ebx
again:
		mov eax, [data_404fe0]
		add eax, 1ch
		cmp eax, [data_404fe0 + 4]
		jae full
		mov [data_404fe0], eax
		mov dword ptr [eax - 1ch], 41ea4h
		mov [eax - 18h], ecx
		mov dword ptr [eax - 14h], 100b80h
		shl ecx, 4
		lea ecx, data_407738[ecx]
		mov ebx, [edx]
		mov [eax - 10h], ebx
		mov [ecx], ebx
		mov ebx, [edx + 4]
		mov [eax - 0ch], ebx
		mov [ecx + 4], ebx
		mov ebx, [edx + 8]
		mov [eax - 8], ebx
		mov [ecx + 8], ebx
		mov ebx, [edx + 0ch]
		mov [eax - 4], ebx
		mov [ecx + 0ch], ebx
		pop ebx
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

// @asm 0x3f7230
__declspec(naked) void __fastcall function_3f7230(dword index, const float *value)
{
	__asm
	{
again:
		mov eax, [data_404fe0]
		add eax, 1ch
		cmp eax, [data_404fe0 + 4]
		jae full
		mov [data_404fe0], eax
		mov dword ptr [eax - 1ch], 41ea4h
		mov [eax - 18h], ecx
		mov dword ptr [eax - 14h], 100b80h
		mov ecx, [edx]
		mov [eax - 10h], ecx
		mov ecx, [edx + 4]
		mov [eax - 0ch], ecx
		mov ecx, [edx + 8]
		mov [eax - 8], ecx
		mov ecx, [edx + 0ch]
		mov [eax - 4], ecx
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

// @asm 0x3f7280
__declspec(naked) void __fastcall function_3f7280(dword index, const float *matrix)
{
	__asm
	{
again:
		mov eax, [data_404fe0]
		add eax, 4ch
		cmp eax, [data_404fe0 + 4]
		jae full
		mov [data_404fe0], eax
		movq mm0, [edx]
		movq mm1, [edx + 8]
		movq mm2, [edx + 10h]
		movq mm3, [edx + 18h]
		movq mm4, [edx + 20h]
		movq mm5, [edx + 28h]
		movq mm6, [edx + 30h]
		movq mm7, [edx + 38h]
		mov dword ptr [eax - 4ch], 41ea4h
		mov [eax - 48h], ecx
		shl ecx, 4
		lea ecx, data_407738[ecx]
		mov dword ptr [eax - 44h], 400b80h
		movq [eax - 40h], mm0
		movq [ecx], mm0
		movq [eax - 38h], mm1
		movq [ecx + 8], mm1
		movq [eax - 30h], mm2
		movq [ecx + 10h], mm2
		movq [eax - 28h], mm3
		movq [ecx + 18h], mm3
		movq [eax - 20h], mm4
		movq [ecx + 20h], mm4
		movq [eax - 18h], mm5
		movq [ecx + 28h], mm5
		movq [eax - 10h], mm6
		movq [ecx + 30h], mm6
		movq [eax - 8], mm7
		movq [ecx + 38h], mm7
		emms
		ret
full:
		push edx
		push ecx
		call function_3fac20
		pop ecx
		pop edx
		jmp function_3f7280
	}
}

// @asm 0x3f7330
__declspec(naked) void __fastcall function_3f7330(dword index, const void *values, dword count)
{
	__asm
	{
		push esi
		push edi
		mov edi, [data_404fe0]
		mov esi, edx
		mov eax, [esp + 0ch]
		cmp edi, [data_404fe0 + 4]
		jae full
start:
		mov dword ptr [edi], 41ea4h
		mov [edi + 4], ecx
		add edi, 8
		cmp eax, 10h
		jae blocks
rest:
		add edi, 4
		mov ecx, eax
		shl eax, 12h
		or eax, 0b80h
		mov [edi - 4], eax
		rep movsd
done:
		mov [data_404fe0], edi
		emms
		pop edi
		pop esi
		ret 4
blocks:
		prefetchnta [esi + 40h]
		prefetchnta [esi + 60h]
		movq mm0, [esi]
		movq mm1, [esi + 8]
		movq mm2, [esi + 10h]
		movq mm3, [esi + 18h]
		movq mm4, [esi + 20h]
		movq mm5, [esi + 28h]
		movq mm6, [esi + 30h]
		movq mm7, [esi + 38h]
		mov dword ptr [edi], 400b80h
		movq [edi + 4], mm0
		movq [edi + 0ch], mm1
		movq [edi + 14h], mm2
		movq [edi + 1ch], mm3
		movq [edi + 24h], mm4
		movq [edi + 2ch], mm5
		movq [edi + 34h], mm6
		movq [edi + 3ch], mm7
		add edi, 44h
		sub eax, 10h
		je done
		add esi, 40h
		cmp eax, 10h
		jb rest
		cmp edi, [data_404fe0 + 4]
		jb blocks
		push eax
		mov [data_404fe0], edi
		call function_3fac20
		mov edi, eax
		pop eax
		jmp blocks
full:
		push eax
		push ecx
		call function_3fac20
		mov edi, eax
		pop ecx
		pop eax
		jmp start
	}
}

// @asm 0x3f7400
__declspec(naked) void __stdcall function_3f7400()
{
	__asm emms
	__asm int 3
}

void __stdcall function_3f7410(dword index, const float *values, dword count)
{
	if (!(data_404fe0.flags & 0x10))
		memcpy(data_407738[index], values, count * 4);
	function_3f7330(index, values, count);
}

__forceinline void copy_words(push_dword *to, const dword *from, dword count)
{
	memcpy((void *)to, from, count * 4);
}

__forceinline void put_slot(push_dword *place, dword *format, const s_shader::s_slot &slot, const s_stream *streams)
{
	const s_stream &stream = streams[slot.stream];
	*place = slot.offset + stream.buffer->data + stream.offset;
	*format = (stream.stride << 8) + slot.format;
}

void __stdcall function_3f7440(dword handle, dword count, const s_stream *streams)
{
	s_device *device = data_407488;
	if (handle == 0)
	{
		data_407490 = data_407490 & ~0x40000000 | 0x70;
		for (dword i = 0; i < device->stream_count; i++)
		{
			s_resource *buffer = device->streams[i].buffer;
			buffer->lock = device->time;
			release_internal_reference(buffer);
		}
		device->stream_count = 0;
		return;
	}
	for (dword i = 0; i < count; i++)
		streams[i].buffer->common += 0x80000;
	for (dword i = 0; i < device->stream_count; i++)
	{
		s_resource *buffer = device->streams[i].buffer;
		buffer->lock = device->time;
		release_internal_reference(buffer);
	}
	data_407490 = data_407490 & ~0x70 | 0x40000000;
	device->input_shader = handle;
	device->stream_count = count;
	memcpy(device->streams, streams, count * sizeof(s_stream));
	push_dword *push = device->put;
	if (push >= device->limit)
		push = function_3faae0(data_408648 >> 1, data_408648);
	const s_shader *shader = (const s_shader *)(handle - 1);
	dword formats[16];
	push[0] = 0x401720;
	for (dword i = 0; i < 16; i++)
	{
		put_slot(push + 1 + i, &formats[i], shader->slots[i], streams);
	}
	push[17] = 0x401760;
	copy_words(push + 18, formats, 16);
	device->put = push + 34;
}

__forceinline dword bits_of(dword format) { return data_403a50[format] & 0x3c; }

__forceinline dword bytes_for(int format, dword width)
{
	switch (format)
	{
	case 0xc:
		return width * 2;
	case 0xe:
	case 0xf:
		return width * 4;
	default:
		return bits_of(format) * width >> 3;
	}
}

__forceinline dword pitch_of(const s_surface *surface)
{
	if (surface->size == 0)
		return bytes_for(FORMAT_CODE(surface), 1 << (surface->format >> 20 & 0xf));
	return (((const byte *)&surface->size)[3] + 1) * 64;
}

dword __stdcall function_3f7600(s_surface *surface)
{
	if (surface->size == 0)
	{
		dword width = 1 << (surface->format >> 20 & 0xf);
		switch ((int)FORMAT_CODE(surface))
		{
		case 0xc:
			return width * 2;
		case 0xe:
		case 0xf:
			return width * 4;
		default:
			return (data_403a50[FORMAT_CODE(surface)] & 0x3c) * width >> 3;
		}
	}
	return (((const byte *)&surface->size)[3] + 1) * 64;
}

__forceinline bool is_compressed(int format)
{
	bool compressed = false;
	switch (format)
	{
	case 0xc:
	case 0xe:
	case 0xf:
		compressed = true;
	}
	return compressed;
}

// bytes of the first level
dword __stdcall function_3f7660(const s_surface *surface)
{
	dword format = surface->format_code();
	dword bits = bits_of(format);
	dword size = surface->size;
	dword least = is_compressed(format) ? 2 : 0;
	if (size == 0)
	{
		dword width = (surface->format >> 20) & 0xf;
		if (least > width)
			width = least;
		dword height = (surface->format >> 24) & 0xf;
		least = least > height ? least : height;
		return (1 << (width + least)) * bits >> 3;
	}
	return (((size >> 12) & 0xfff) + 1) * ((size >> 24) + 1) * 64;
}

extern float data_48004c[24];

void function_3f76e0()
{
	dword *values = (dword *)data_48004c;
	data_48004c[0] = -100000000.0f;
	data_48004c[1] = -100000000.0f;
	data_48004c[2] = 100000000.0f;
	data_48004c[3] = 100000000.0f;
	data_48004c[4] = 0.0f;
	values[5] = 0xff;
	values[6] = 0x80004;
	values[7] = 0xffffff;
	values[8] = 4;
	values[9] = 4;
	values[10] = 0xbb;
	values[11] = 8;
	values[12] = 0;
	values[13] = 4;
	values[14] = 0;
	data_48004c[15] = 64.0f;
	values[16] = 0xffff;
	values[17] = 0xffff;
	values[18] = 0x10;
	values[19] = 0xff;
	values[20] = 0xffff0101;
	values[21] = 0x60;
	values[22] = 0xffff0101;
	data_48004c[23] = 1.0f;
}

HRESULT __stdcall function_3f77c0(const s_parameters *parameters)
{
	s_device *device = data_407488;
	function_3fa970(device->time, 2);
	s_miniport *miniport = &device->miniport;
	dword index = miniport->flip_count & 1;
	while (miniport->flips[index].pending != 0)
		;
	function_3fc720(device);
	HRESULT hr = function_3fc930(parameters, device);
	if (FAILED(hr))
	{
		function_3fc720(device);
		return hr;
	}
	hr = miniport->function_3ff6b1(parameters->width, parameters->height, parameters->refresh, parameters->flags, parameters->format, function_3f7600(device->front_buffer));
	if (FAILED(hr))
		return hr;
	function_3f7870(device->back_buffer, device->field_1a20);
	function_3f9fc0(0, 0, 3, 0, 1.0f, 0);
	return 0;
}

void __stdcall function_3f7870(s_surface *target, s_surface *depth)
{
	s_device *device = data_407488;
	if (target == 0)
		target = device->render_target;
	add_internal_reference(target);
	if (device->render_target != 0)
	{
		touch(device, device->render_target);
		function_3fb5a0(device->render_target);
	}
	device->render_target = target;
	if (device->depth_buffer != 0)
	{
		touch(device, device->depth_buffer);
		function_3fb5a0(device->depth_buffer);
	}
	device->depth_buffer = depth;
	if (depth != 0)
	{
		add_internal_reference(depth);
		function_3fd970(&device->field_948, depth);
		device->depth_pitch = function_3f7600(depth);
	}
	push_dword *start = begin_push(device);
	push_dword *push = start;
	dword color_data = target->data;
	dword depth_data = depth != 0 ? depth->data : 0;
	for (dword i = 0; i < 2; i++)
	{
		push_1(push, 0x40100, 0);
		push_1(push + 2, 0x4020c, device->depth_pitch << 16 | pitch_of(target) & 0xffff);
		push_1(push + 4, 0x40100, 0);
		push_1(push + 6, 0x40110, 0);
		push += 8;
		push_1(push, 0x40100, 0);
		push_1(push + 2, 0x40210, color_data);
		push_1(push + 4, 0x40100, 0);
		push_1(push + 6, 0x40110, 0);
		push += 8;
		push_1(push, 0x40100, 0);
		push_1(push + 2, 0x40214, depth_data);
		push_1(push + 4, 0x40100, 0);
		push_1(push + 6, 0x40110, 0);
		push += 8;
	}
	push = function_3f6390(push, device);
	push_1(push, 0x4030c, data_4076d4 != 0 && device->depth_buffer != 0 ? 1 : 0);
	push_1(push + 2, 0x4032c, data_4076d8 != 0 && device->depth_buffer != 0 ? 1 : 0);
	push += 4;
	if ((device->flags & 0x100) && target == device->back_buffer)
	{
		device->flags &= ~0x100;
		push_1(push, 0x40130, 0);
		push += 2;
	}
	device->put = push;
	device->field_1a0c = function_3fd860(target, depth);
	function_3f6520(device, (void *)&data_403b88);
	function_3f57a0(data_407714);
}

void __stdcall function_3f7b30(s_surface *target, s_surface *depth, dword flags)
{
	s_device *device = data_407488;
	add_internal_reference(target);
	touch(device, device->render_target);
	function_3fb5a0(device->render_target);
	device->render_target = target;
	if (device->depth_buffer != 0)
	{
		touch(device, device->depth_buffer);
		function_3fb5a0(device->depth_buffer);
	}
	device->depth_buffer = depth;
	push_dword *push = begin_push(device);
	dword data = target->data;
	push_1(push, 0x40210, data);
	push_1(push + 2, 0x40210, data);
	if (depth == 0)
	{
		push_1(push + 4, 0x4030c, 0);
		push_1(push + 6, 0x4032c, 0);
		push += 8;
	}
	else
	{
		add_internal_reference(depth);
		data = depth->data;
		push_1(push + 4, 0x40214, data);
		push_1(push + 6, 0x40214, data);
		push_1(push + 8, 0x4030c, data_4076d4 != 0);
		push_1(push + 10, 0x4032c, data_4076d8);
		push += 12;
	}
	if ((device->flags & 0x100) && target == device->back_buffer)
	{
		device->flags &= ~0x100;
		push_1(push, 0x40130, 0);
		push += 2;
	}
	device->put = push;
}
