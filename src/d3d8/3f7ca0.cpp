// Direct3D: copying rectangles, textures and palettes, visibility tests, tiles, scissors, keeping the picture over a restart, queries, saving the state.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#undef min
#undef max

struct s_report              // written by the graphics chip at the end of a visibility test
{
	dword time_low, time_high;
	dword pixels;
	dword status;            // 0xffffffff until then
};

extern dword data_408630, data_408638, data_40863c, data_408640;

dword __stdcall function_3f7660(const s_surface *surface);
push_dword *__stdcall function_3f6b70(push_dword *push, const dword *program, dword count);
void __stdcall function_3face0(s_device *device);
void __stdcall function_400fa0();
void __stdcall function_3f5f30(dword stage, dword type, dword value);
void __stdcall function_3fa3d0(s_pixel_shader *shader);

__forceinline void touch_resource(s_device *device, s_surface *surface)
{
	s_resource *resource = surface;
	if (surface->parent != 0)
		resource = surface->parent;
	resource->lock = device->time;
}

void __stdcall function_3f7ca0(s_surface *source, const s_rectangle *rectangles, dword count, s_surface *target, const s_point *points)
{
	int format = source->format_code();
	byte properties = data_403a50[format];
	dword bytes = (properties >> 3) & 7;
	dword source_pitch = function_3f7600(source);
	dword target_pitch = function_3f7600(target);
	dword whole;
	if ((properties & 1) || format == 0xc || format > 0xd && format <= 0xf)
		whole = 1;
	else
		whole = 0;
	s_device *device = data_407488;
	dword color_format = device->field_192c[0];
	if (count == 0)
		count = 1;
	dword width, height;
	if (whole)
	{
		dword size = function_3f7660(source);
		if (size <= 0x1fc0)
		{
			source_pitch = (size + 0x3f) & ~0x3f;
			target_pitch = source_pitch;
			width = size;
			height = 1;
		}
		else
		{
			target_pitch = 0x1000;
			source_pitch = 0x1000;
			width = 0x1000;
			height = size >> 12;
		}
		if (color_format == 0)
			bytes = 1;
		else
			width /= bytes;
	}
	if (color_format == 0)
	{
		switch (bytes)
		{
		case 1:
			color_format = 1;
			break;
		case 2:
			color_format = 4;
			break;
		default:
			color_format = 10;
			break;
		}
	}
	push_dword *push = begin_push(device);
	push_2(push, 0x86308, source->data, target->data);
	push_2(push + 3, 0x86300, color_format, target_pitch << 16 | source_pitch & 0xffff);
	device->put = push + 6;
	do
	{
		s_rectangle one_rectangle[1];
		s_point one_point[1];
		dword part = count > 1 ? 1 : count;
		count -= part;
		s_rectangle *from;
		if (rectangles != 0)
		{
			from = (s_rectangle *)rectangles;
			rectangles++;
		}
		else
		{
			from = one_rectangle;
			for (dword i = 0; i < part; i++)
			{
				one_rectangle[i].top = 0;
				one_rectangle[i].bottom = source->height();
				one_rectangle[i].left = 0;
				one_rectangle[i].right = source->width();
			}
		}
		const s_point *to;
		if (points != 0)
		{
			to = points;
			points++;
		}
		else
		{
			to = one_point;
			for (dword i = 0; i < part; i++)
			{
				const s_rectangle *r = &from[i];
				one_point[i].x = r->left;
				one_point[i].y = r->top;
			}
		}
		if (whole)
		{
			for (dword i = 0; i < part; i++)
			{
				s_rectangle *r = &from[i];
				r->left = 0;
				r->top = 0;
				r->right = width;
				r->bottom = height;
			}
		}
		const s_point *at = to;
		s_device *device = data_407488;
		for (dword i = 0; i != part; i++)
		{
			push_dword *push = begin_push(device);
			dword source_place = from[i].top << 16 | from[i].left & 0xffff;
			dword target_place = at->y << 16 | at->x & 0xffff;
			dword extent = (from[i].bottom - from[i].top) << 16 ^ (from[i].right - from[i].left) & 0xffff;
			push[0] = 0xc4300;
			push[1] = source_place;
			push[2] = target_place;
			push[3] = extent;
			device->put = push + 4;
			at++;
		}
	}
	while (count != 0);
	touch_resource(device, source);
	touch_resource(device, target);
}

extern const dword data_403f10[10];    // what each matrix changes in data_407490

void __stdcall function_3f7ff0(dword index, const float *matrix)
{
	s_device *device = data_407488;
	memcpy(device->matrices[index], matrix, 64);
	data_407490 |= data_403f10[index];
	if (index == 1)
	{
		if (matrix[10] != matrix[11] && matrix[10] != 0.0f)
		{
			device->field_93c = matrix[15] - matrix[14] / matrix[10] * matrix[11];
			*(float *)&device->field_940 = (matrix[15] - matrix[14]) / (matrix[10] - matrix[11]) * matrix[11] + matrix[15];
		}
		else
		{
			device->field_93c = 0.0f;
			*(float *)&device->field_940 = 1.0f;
		}
		device->flags &= ~2;
		device->field_944 = 1.0f / *(float *)&device->field_940;
		if (matrix[3] == 0.0f && matrix[7] == 0.0f && matrix[11] == 0.0f && ((const dword *)matrix)[15] == 0x3f800000)
			device->flags |= 2;
		function_3f6840();
		function_3f6f40(device);
	}
}

void __stdcall function_3f8760(dword count, dword exclusive, const s_rectangle *rectangles);

__forceinline dword larger(dword a, dword b) { return a > b ? a : b; }

void __stdcall function_3f8100(void *data)
{
	const s_viewport *viewport = (const s_viewport *)data;
	s_device *device = data_407488;
	if (viewport != 0)
	{
		const s_surface *surface;
		if (device->render_target == device->back_buffer)
			surface = device->front_buffer;
		else
			surface = device->render_target;
		dword left = larger(viewport->x, 0);
		dword top = larger(viewport->y, 0);
		dword right, bottom, size;
		right = size = MINIMUM(viewport->x + viewport->width, surface->width());
		bottom = size = MINIMUM(viewport->y + viewport->height, surface->height());
		{
			float wide = (float)right * device->field_95c;
			size = device->field_954;
			dword pixels = function_3fcf00(wide + 0.5f);
			if (pixels > size)
				right = function_3fcf00((float)size / device->field_95c);
		}
		{
			float high = (float)bottom * device->field_960;
			size = device->field_958;
			dword pixels = function_3fcf00(high + 0.5f);
			if (pixels > size)
				bottom = function_3fcf00((float)size / device->field_960);
		}
		device->viewport_x = left;
		device->viewport_y = top;
		device->viewport_width = right - left;
		device->viewport_height = bottom - top;
		device->viewport_near = viewport->near_z;
		device->viewport_far = viewport->far_z;
		data_407490 |= 0x100;
	}
	function_3f8760(0, 0, 0);
	function_3f6840();
	push_dword *push = begin_push(device);
	device->put = function_3f6190(device, push);
}

void __stdcall function_3f8320(dword stage, s_surface *texture)
{
	s_device *device = data_407488;
	s_resource *old = device->textures[stage];
	if (old != 0)
	{
		old->lock = device->time;
		release_internal_reference(old);
	}
	device->textures[stage] = texture;
	if (texture == 0)
	{
		push_dword *push = begin_push(device);
		push_1(push, 0x41b0c + stage * 64, 0);
		device->put = push + 2;
		device->field_c[stage] = 0x80000000;
		data_407490 |= 0x4800;
		return;
	}
	texture->common += 0x80000;
	push_dword *start = begin_push(device);
	push_2(start, 0x81b00 + stage * 64, texture->data, texture->format);
	push_dword *push = start + 3;
	if (texture->size != 0)
	{
		dword width = (texture->size & 0xfff) + 1;
		dword height = ((texture->size & 0xfff000) >> 12) + 1;
		dword pitch = (((texture->size & 0xff000000) >> 24) + 1) * 64;
		push_1(push, 0x41b10 + stage * 64, pitch << 16);
		push_1(push + 2, 0x41b1c + stage * 64, width << 16 | height);
		push += 4;
	}
	dword format = texture->format & 0x20f4;
	if (device->field_c[stage] != (texture->format & 0x20f4))
	{
		if (format & 0x2000)
		{
			dword code = texture->format & 0xff00;
			format &= ~0x2000;
			if (code >= 0x2a00 && code <= 0x3100)
				format |= 0x40000000;
		}
		device->field_c[stage] = format;
		data_407490 |= 0x4000;
		if (old == 0)
		{
			push_1(push, 0x41b0c + stage * 64, device->field_774[stage]);
			push += 2;
			data_407490 |= 0x800;
		}
	}
	device->put = push;
}

void __stdcall function_3f84d0(dword stage, s_resource *palette)
{
	s_device *device = data_407488;
	if (device->palettes[stage] != 0)
	{
		device->palettes[stage]->lock = device->time;
		release_internal_reference(device->palettes[stage]);
	}
	device->palettes[stage] = palette;
	if (palette != 0)
	{
		palette->common += 0x80000;
		dword size = palette->common >> 28;
		push_dword *push = begin_push(device);
		push_1(push, 0x41b20 + stage * 64, palette->data | size);
		device->put = push + 2;
	}
}

s_report *__stdcall function_3f8570(dword index)
{
	s_device *device = data_407488;
	dword block = index >> 8;
	if (device->reports[block] == 0)
	{
		device->reports[block] = (s_report *)XMemAllocDefault(0x1000, 0xa1800000);
		if (device->reports[block] == 0)
			return 0;
	}
	s_report *report = &device->reports[block][index & 0xff];
	if (!(device->flags & 4))
		report->status = 0xffffffff;
	return report;
}

HRESULT __stdcall function_3f85d0(dword index)
{
	s_report *report = function_3f8570(index);
	if (report == 0)
		return 0x8007000e;
	s_device *device = data_407488;
	report->time_low = device->time;
	push_dword *push = begin_push(device);
	push_2(push, 0x817cc, 0, (dword)report & 0xfffffff | 0x1000000);
	device->put = push + 3;
	return 0;
}

HRESULT __stdcall function_3f8630(dword index, dword *pixels, dword *time)
{
	s_device *device = data_407488;
	s_report *report = &device->reports[index >> 8][index & 0xff];
	if (report->status == 0xffffffff)
	{
		if (report->time_low == device->time)
			function_3fa680(0);
		return 0x88760828;
	}
	*pixels = report->pixels;
	if (time != 0)
	{
		time[0] = report->time_low;
		time[1] = report->time_high;
	}
	return 0;
}

void __stdcall function_3f8690(dword index, const s_tile *tile)
{
	s_device *device = data_407488;
	if (tile != 0 && tile->memory != 0)
	{
		s_tile copy = *tile;
		if (!(copy.flags & 0x80000000))
		{
			copy.depth_offset = 0;
			copy.depth_start = 0;
		}
		s_tile *place = &device->tiles[index];
		*place = copy;
		device->miniport.function_3fe67f(index, copy.memory & 0xfffffff, copy.size, copy.pitch, copy.flags, copy.depth_start, copy.depth_offset);
	}
	else
	{
		device->miniport.function_3fe86a(index, device->tiles[index].depth_offset);
		memset(&device->tiles[index], 0, sizeof(s_tile));
	}
}

void __stdcall function_3f8760(dword count, dword exclusive, const s_rectangle *rectangles)
{
	s_device *device = data_407488;
	float scale_x = device->field_95c;
	float scale_y = device->field_960;
	push_dword *start = begin_push(device);
	push_dword *push;
	dword x, y, width, height;
	if (count == 0)
	{
		x = function_3fcf00((float)device->viewport_x * scale_x + 0.5f);
		y = function_3fcf00((float)device->viewport_y * scale_y + 0.5f);
		width = function_3fcf00((float)device->viewport_width * scale_x + 0.5f);
		height = function_3fcf00((float)device->viewport_height * scale_y + 0.5f);
	}
	else if (count == 1 && exclusive == 0)
	{
		x = function_3fcf00((float)rectangles->left * scale_x + 0.5f);
		y = function_3fcf00((float)rectangles->top * scale_y + 0.5f);
		width = function_3fcf00((float)rectangles->right * scale_x + 0.5f) - x;
		height = function_3fcf00((float)rectangles->bottom * scale_y + 0.5f) - y;
	}
	else
		goto several;
	push_2(start, 0x80200, width << 16 | x, height << 16 | y);
	push_1(start + 3, 0x402b4, 0);
	push_1(start + 5, 0x402c0, device->field_954 << 16);
	push_1(start + 7, 0x402e0, device->field_958 << 16);
	push = start + 9;
	goto done;
several:
	push_2(start, 0x80200, device->field_954 << 16, device->field_958 << 16);
	push_1(start + 3, 0x402b4, exclusive);
	push = start + 5;
	for (dword i = 0; i < count; i++)
	{
		const s_rectangle &r = (*(const s_rectangle *)((const byte *)rectangles + ((byte *)push - (byte *)start) - 0x14));
		float low = (float)r.left * scale_x;
		float high = (float)r.right * scale_x;
		dword last = function_3fcf00(high + 0.5f);
		push_1(&push[0], 0x402c0 + i * 4, function_3fcf00(low + 0.5f) | (last - 1) << 16);
		low = (float)r.top * scale_y;
		high = (float)r.bottom * scale_y;
		last = function_3fcf00(high + 0.5f);
		push_1(&push[2], 0x402e0 + i * 4, function_3fcf00(low + 0.5f) | (last - 1) << 16);
		push += 4;
	}
done:
	device->put = push;
	memcpy(device->scissors, rectangles, count * sizeof(s_rectangle));
	device->scissor_count = count;
	device->scissors_exclusive = exclusive;
}

// a surface header and its picture in one piece of contiguous memory
s_surface *__stdcall function_3f8a50(dword width, dword height, dword format)
{
	dword size = function_3fde00(width, height, 1, 1, format, 0, 0, 0, &height, &width);
	s_surface *surface = (s_surface *)MmAllocateContiguousMemoryEx(size + 0x40, 0, 0x7ffffff, 0x40, 0x404);
	if (surface == 0)
		return 0;
	surface->data = (dword)((byte *)surface + 0x40) & 0xfffffff;
	surface->common = 0x81050001;
	surface->format = height;
	surface->size = width;
	surface->parent = 0;
	surface->lock = 0;
	return surface;
}

// leaves the picture on the screen for the next program
HRESULT __stdcall function_3f8ad0()
{
	s_device *device = data_407488;
	void *saved = AvGetSavedDataAddress();
	if (saved != 0)
	{
		MmFreeContiguousMemory(saved);
		AvSetSavedDataAddress(0);
	}
	if (device->field_938 == 0)
		return 0x80004005;
	s_miniport *miniport = &device->miniport;
	dword index = miniport->flip_count & 1;
	while (miniport->flips[index].pending != 0)
		;
	s_surface *surface = device->front_buffer;
	dword format = surface->format_code();
	dword width = surface->width();
	dword height = surface->height();
	s_surface *copy = function_3f8a50(width, height, format);
	if (copy == 0)
		return 0x80004005;
	function_3f7ca0(surface, 0, 0, copy, 0);
	function_3fa970(data_407488->time, 2);
	void *registers = miniport->registers;
	dword mode = device->miniport.display_mode;
	dword step = 0;
	format = function_3fd780(format);
	do
		step = AvSetDisplayMode(registers, step, mode, format, function_3f7600(copy), copy->data);
	while (step != 0);
	data_408640 = 0;
	data_40863c = 0;
	miniport->function_3fea5b();
	dword size = MmQueryAllocationSize(copy);
	MmPersistContiguousMemory(copy, size, 1);
	AvSetSavedDataAddress(copy);
	return 0;
}

void __stdcall function_3f8c30(dword value)
{
	s_device *device = data_407488;
	if (data_408640 != 0 && data_408638 == value)
		return;
	AvSendTVEncoderOption(device->miniport.registers, 0xb, value, 0);
	data_408640 = 1;
	data_408638 = value;
}

void __stdcall function_3f8c70(dword enable)
{
	s_device *device = data_407488;
	if (data_40863c != 0 && data_408630 == (enable != 0))
		return;
	AvSendTVEncoderOption(device->miniport.registers, 0xe, enable, 0);
	data_40863c = 1;
	data_408630 = enable != 0;
}

void __stdcall function_3f8cc0(const dword *pattern)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	if (!(device->flags & 0x10))
		memcpy(device->stipple, pattern, sizeof(device->stipple));
	push[0] = 0x801480;
	memcpy((dword *)push + 1, pattern, 32 * 4);
	device->put = push + 33;
}

struct s_gamma { byte values[0x300]; };

// answers questions about the device by number
HRESULT __cdecl function_3f8d20(dword question, dword *answer)
{
	s_device *device = data_407488;
	dword kind = question & 0xff000000;
	if (kind == 0x89000000)
	{
		*answer = data_407498[question & 0xffffff];
		return 0;
	}
	if (kind == 0x8a000000)
	{
		dword type = question & 0xff;
		dword stage = (question >> 8) & 0xffff;
		if (stage >= 4 || type >= 32)
			return 0x80070057;
		*answer = data_404dd0[stage][type];
		return 0;
	}
	if (kind == 0x8b000000)
	{
		dword stage = question & 0xff;
		if (stage >= 4)
			return 0x80070057;
		s_resource *palette = device->palettes[stage];
		if (palette == 0)
			return 0x80070057;
		int size = palette->common >> 30;
		if (size > 3)
			return 0x80070057;
		dword count = 1 << (8 - size);
		answer[0] = count;
		memcpy(answer + 1, (const void *)(palette->data | 0x80000000), count * 4);
		return 0;
	}
	switch (question)
	{
	case 0x87000001:
		function_3face0(device);
		return 0;
	case 0x88000001:
		*answer = (dword)device->front_buffer;
		return 0;
	case 0x88000002:
		*answer = (dword)device->back_buffer;
		return 0;
	case 0x88000003:
		*answer = (dword)device->third_buffer;
		return 0;
	case 0x88000004:
		*answer = (dword)device->depth_buffer;
		return 0;
	case 0x88000005:
	case 0x88000006:
	case 0x88000007:
	case 0x88000008:
		*answer = (dword)device->textures[question - 0x88000005];
		return 0;
	case 0x88000009:
	case 0x8800000a:
	case 0x8800000b:
	case 0x8800000c:
	case 0x8800000d:
	case 0x8800000e:
	case 0x8800000f:
	case 0x88000010:
		*(s_tile *)answer = device->tiles[question - 0x88000009];
		return 0;
	case 0x88000011:
		*(s_gamma *)answer = *(const s_gamma *)device->miniport.gamma[device->miniport.gamma_index];
		return 0;
	case 0x88000012:
		*answer = (dword)device->put;
		return 0;
	case 0x88000013:
		*answer = (dword)device->render_target;
		return 0;
	case 0x88000014:
		*answer = device->field_1c1c;
		return 0;
	}
	return 0x80070057;
}

struct s_setting { int number; dword value; };

extern const s_setting data_403f90[20];
extern const s_setting data_403f38[11];
extern const dword data_404030[8];

// the states for drawing the library's own rectangles
void __stdcall function_3f8f60()
{
	s_device *device = data_407488;
	for (dword i = 0; i < 20; i++)
	{
		int state = data_403f90[i].number;
		dword value = data_403f90[i].value;
		if (state < 92 && (data_407488->flags & 0x10) || value != data_407498[state])
			set_render_state(state, value);
	}
	for (dword i = 0; i < 11; i++)
	{
		if (data_403f38[i].value != data_404dd0[0][data_403f38[i].number])
			function_3f5f30(0, data_403f38[i].number, data_403f38[i].value);
	}
	function_3fa3d0(0);
	dword factor = data_407498[126];
	if (factor != data_404dd0[0][4])
	{
		data_407490 |= 1;
		data_404dd0[0][4] = factor;
	}
	if (factor != data_404dd0[0][3])
	{
		data_407490 |= 1;
		data_404dd0[0][3] = factor;
	}
	if (data_404dd0[1][12] != 1)
	{
		data_407490 |= 0x800;
		data_404dd0[1][12] = 1;
	}
	function_400fa0();
	{
		s_device *device = data_407488;
		push_dword *push = begin_push(device);
		push_1(push, 0x41e9c, 0);
		device->put = function_3f6b70(push + 2, data_404030, 8);
	}
	push_dword *push = begin_push(device);
	push_2(push, 0x81e94, 6, 0);
	push_1(push + 3, 0x41ea0, 0);
	device->put = push_two(push + 5, 0x80394, 0.0f, 16777215.0f);
}
