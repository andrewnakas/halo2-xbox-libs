// Direct3D: showing the picture (saving and restoring the state around the library's own quad, exchanging the buffers), clearing, pixel shaders.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#undef min
#undef max

struct s_setting { int number; dword value; };

struct s_saved_state
{
	s_pixel_shader *pixel_shader;
	dword vertex_shader;
	dword field_8;
	dword field_c;
	dword states[20];
	dword stage_states[11];
	dword pixel_states[57];
};

extern const s_setting data_403f90[20];
extern const s_setting data_403f38[11];
extern dword data_40863c, data_408640;

push_dword *__stdcall function_3f5ff0(push_dword *push, s_device *device);
void __stdcall function_3f56c0(dword value);
void __stdcall function_3f5f30(dword stage, dword type, dword value);
push_dword *__stdcall function_3f6b70(push_dword *push, const dword *program, dword count);
void __stdcall function_3f8320(dword stage, s_surface *texture);
void __stdcall function_3f8f60();
void __stdcall function_3fa3d0(s_pixel_shader *shader);
void __stdcall function_3fb480();
void __stdcall function_400fa0();
void __stdcall function_4015e0();
void __stdcall function_401690();

void __stdcall function_3f90f0(s_saved_state *saved)
{
	s_device *device = data_407488;
	saved->pixel_shader = device->pixel_shader;
	saved->vertex_shader = device->vertex_shader_handle;
	saved->field_8 = data_404dd0[1][12];
	for (dword i = 0; i < 20; i++)
		saved->states[i] = data_407498[data_403f90[i].number];
	for (dword i = 0; i < 11; i++)
		saved->stage_states[i] = data_404dd0[0][data_403f38[i].number];
	if (saved->pixel_shader != 0)
	{
		for (dword i = 0; i < 57; i++)
			saved->pixel_states[i] = data_407498[i];
		saved->field_c = data_4076b8;
	}
}

void __stdcall function_3f91d0(s_saved_state *saved)
{
	s_device *device = data_407488;
	function_3fa3d0(saved->pixel_shader);
	dword recording = device->flags & 0x10;
	dword operation = saved->field_8;
	if (operation != data_404dd0[1][12])
	{
		data_407490 |= operation < 0x19 ? 0x800 : 0x480f;
		data_404dd0[1][12] = operation;
	}
	for (dword i = 0; i < 20; i++)
	{
		int number = data_403f90[i].number;
		dword value = saved->states[i];
		if ((number >= 92 || !(data_407488->flags & 0x10)) && value != data_407498[number])
			set_render_state(number, value);
	}
	for (dword i = 0; i < 11; i++)
	{
		if (saved->stage_states[i] != data_404dd0[0][data_403f38[i].number])
			function_3f5f30(0, data_403f38[i].number, saved->stage_states[i]);
	}
	if (recording == 0)
	{
		if (saved->pixel_shader != 0)
		{
			for (dword i = 0; i < 57; i++)
			{
				const dword *definition = saved->pixel_shader->definition;
				if (definition[8] != 0 || definition[9] != 0 || i < 8 || i > 9)
					set_render_state(i, saved->pixel_states[i]);
			}
			set_render_state(136, saved->field_c);
		}
		s_device *current = data_407488;
		push_dword *push = begin_push(current);
		push_1(push, 0x41e9c, 0);
		current->put = function_3f6b70(push + 2, device->program[0], 8);
	}
	push_dword *push = begin_push(device);
	dword flags = device->vertex_shader->flags;
	if (!(flags & 0x12))
	{
		push_1(push, 0x41e94, 4);
		push += 2;
	}
	else
	{
		push_2(push, 0x81e94, 6, flags & 1);
		push_1(push + 3, 0x41ea0, device->field_79c);
		push += 5;
	}
	device->put = function_3f6190(device, push);
}

void __stdcall function_3f9450(s_device *device)
{
	function_3f7870(device->front_buffer, 0);
	function_3f8320(0, device->back_buffer);
	function_3f8320(1, 0);
	function_3f8320(2, 0);
	function_3f8320(3, 0);
}

void __stdcall function_3f94a0(s_device *device)
{
	device->saved_target = device->render_target;
	add_reference(device->saved_target);
	device->saved_depth = device->depth_buffer;
	if (device->saved_depth != 0)
		add_reference(device->saved_depth);
	for (dword i = 0; i < 4; i++)
	{
		device->saved_textures[i] = (s_surface *)device->textures[i];
		if (device->saved_textures[i] != 0)
			add_reference(device->saved_textures[i]);
	}
	device->saved_viewport = *(const s_viewport *)&device->viewport_x;
}

void __stdcall function_3f9580(s_device *device)
{
	function_3f7870(device->saved_target, device->saved_depth);
	function_3f8100(&device->saved_viewport);
	function_3fb640(device->saved_target);
	if (device->saved_depth != 0)
		function_3fb640(device->saved_depth);
	for (dword i = 0; i < 4; i++)
	{
		function_3f8320(i, device->saved_textures[i]);
		if (device->saved_textures[i] != 0)
			release_reference(device->saved_textures[i]);
	}
}

__forceinline void begin_drawing(dword type)
{
	s_device *device = data_407488;
	function_400fa0();
	push_dword *push = begin_push(device);
	push_1(push, 0x417fc, type);
	device->put = push + 2;
	device->flags |= 0x800;
}

__forceinline void set_vertex_data(dword index, float a, float b)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	device->put = push_two(push, 0x81880 + index * 8, a, b);
}

// a quad of the size of the render target
void __stdcall function_3f9620(s_device *device)
{
	float scale_x = device->field_96c;
	float scale_y = device->field_970;
	dword width = device->render_target->width();
	dword height = device->render_target->height();
	float offset_x = 0.0f;
	float offset_y = 0.0f;
	if (data_404dd0[0][4] == 4 || data_404dd0[0][4] == 5)
	{
		if (scale_x == 2.0f)
			offset_x = 0.5f;
		if (scale_y == 2.0f)
			offset_y = 0.5f;
	}
	begin_drawing(5);
	set_vertex_data(9, offset_x, offset_y);
	set_vertex_data(0, 0.0f, 0.0f);
	set_vertex_data(9, (float)width * scale_x * 4.0f + offset_x, offset_y);
	set_vertex_data(0, (float)width * 4.0f, 0.0f);
	set_vertex_data(9, offset_x, (float)height * scale_y * 4.0f + offset_y);
	set_vertex_data(0, 0.0f, (float)height * 4.0f);
	function_3fb480();
}

__forceinline dword flip_command(dword address)
{
	dword interval = data_407498[127];
	if (interval == 0)
		interval = 1;
	if (interval & 1)
		address |= 1;
	if (interval & 2)
		address |= 2;
	if (interval & 4)
		address |= 3;
	if (interval & 0x80000000)
		address |= 8;
	return address << 5 | 1;
}

dword __stdcall function_3f98b0(dword address)
{
	return flip_command(address);
}

void __stdcall function_3f98f0(s_device *device, dword flags)
{
	s_saved_state saved;
	if (flags & 3)
	{
		if (device->buffer_count == 3)
		{
			s_surface *front = device->front_buffer;
			s_surface *third = device->third_buffer;
			dword data = third->data;
			dword time = third->lock;
			third->data = front->data;
			third->lock = front->lock;
			front->lock = time;
			front->data = data;
		}
		function_3f94a0(device);
		function_3f9450(device);
		if (flags & 1)
		{
			function_3f90f0(&saved);
			function_3f8f60();
		}
		push_dword *start = begin_push(device);
		push_dword *push = start;
		if (device->buffer_count < 3)
		{
			if (data_407498[127] != 0x80000000)
			{
				push_1(start, 0x40110, 0);
				push = start + 2;
			}
			push_1(push, 0x40100, function_3f98b0(device->front_buffer->data));
			push_1(push + 2, 0x4012c, 0);
			push_1(push + 4, 0x40100, 0);
			push_1(push + 6, 0x40130, 0);
			push += 8;
		}
		else
		{
			push_1(start, 0x4012c, 0);
			push_1(start + 2, 0x40100, 0);
			push_1(start + 4, 0x40130, 0);
			push = start + 6;
		}
		device->put = push;
	}
	if (flags & 1)
	{
		function_3f9620(device);
		function_3f91d0(&saved);
	}
	if (flags & 4)
	{
		function_3f9580(device);
		if (device->buffer_count == 3)
		{
			push_dword *push = begin_push(device);
			push_1(push, 0x40110, 0);
			push_1(push + 2, 0x40100, function_3f98b0(device->front_buffer->data));
			device->put = push + 4;
		}
	}
}

// passes the pictures on from buffer to buffer and shows the front one
void __stdcall function_3f9a70(s_device *device)
{
	dword count = device->buffer_count;
	s_surface *buffer = (&device->back_buffer)[--count];
	dword data = buffer->data;
	dword time = buffer->lock;
	s_surface **next = &(&device->back_buffer)[count - 1];
	s_surface *previous;
	do
	{
		previous = *next;
		buffer->data = previous->data;
		buffer->lock = previous->lock;
		buffer = previous;
		count--;
		next--;
	}
	while (count != 0);
	previous->data = data;
	previous->lock = time;
	push_dword *push = begin_push(device);
	dword address = device->front_buffer->data;
	push_1(push, 0x40110, 0);
	push_1(push + 2, 0x40100, flip_command(address));
	push_1(push + 4, 0x4012c, 0);
	push_1(push + 6, 0x40100, 0);
	push += 8;
	if (device->render_target != device->back_buffer && data_407498[127] != 0x80000000)
		device->flags |= 0x100;
	else
	{
		push_1(push, 0x40130, 0);
		push += 2;
	}
	push_1(push, 0x40210, device->back_buffer->data);
	device->put = push + 2;
}

void __stdcall function_3f9b80(s_device *device)
{
	dword pitch = device->miniport.display_pitch;
	dword mode = device->miniport.display_mode;
	dword format = device->miniport.display_format;
	s_registers *registers = device->miniport.registers;
	function_3fa970(data_407488->time, 2);
	if (device->miniport.field_1b4 & 0x1000000)
		pitch >>= 1;
	dword data = device->front_buffer->data;
	dword step = 0;
	do
	{
		s_miniport *miniport = &data_407488->miniport;
		miniport->event_194.signaled = 0;
		KeWaitForSingleObject(&miniport->event_194, (KWAIT_REASON)6, 1, 0, 0);
		step = AvSetDisplayMode(registers, step, mode, format, pitch, data);
	}
	while (step != 0);
	if (device->miniport.field_1b4 & 0x1000000)
		AvSendTVEncoderOption(device->miniport.registers, 0xb, 0, 0);
	s_miniport *miniport = &device->miniport;
	dword field;
	AvSendTVEncoderOption(miniport->registers, 0xf, 0, &field);
	if (!((device->miniport.retrace_count ^ field) & 1))
		device->miniport.retrace_count++;
	data_408640 = 0;
	data_40863c = 0;
	miniport->function_3fea5b();
	void *saved = AvGetSavedDataAddress();
	if (saved != 0)
	{
		dword size = MmQueryAllocationSize(saved);
		MmPersistContiguousMemory(saved, size, 0);
		MmFreeContiguousMemory(saved);
		AvSetSavedDataAddress(0);
	}
	AvSendTVEncoderOption(registers, 9, 0, 0);
	device->miniport.field_1b8 = 0;
}

void __stdcall function_3f9cc0(s_device *device)
{
	touch(device, device->front_buffer);
	device->swap_times[device->field_2478 & 1] = function_3fa680(0);
	if (device->miniport.field_1b8 != 0)
		function_3f9b80(device);
}

__forceinline void next_picture(s_device *device)
{
	function_3fa680(0);
	dword time = device->swap_times[(device->field_2478 - 1) & 1];
	if (time != 0)
		function_3fa970(time, 1);
	device->field_2478++;
}

dword __stdcall function_3f9d00(dword flags)
{
	s_device *device = data_407488;
	if (device->field_8d4 != 0 || device->field_8d8 != 0)
		function_4015e0();
	if (flags == 0)
		flags = 5;
	if (device->flags & 0x4000)
	{
		if (flags & 3)
			next_picture(device);
		function_3f98f0(device, flags);
		if (flags & 4)
			function_3f9cc0(device);
	}
	else
	{
		if (flags & 4)
		{
			next_picture(device);
			function_3f9a70(device);
			function_3f9cc0(device);
		}
	}
	if (flags & 4)
	{
		data_407490 |= 0xff1000;
		if (device->field_8d4 != 0 || device->field_8d8 != 0)
			function_401690();
	}
	return device->field_2478;
}

void __stdcall function_3f9df0(float scale_x, float scale_y)
{
	s_device *device = data_407488;
	dword samples = device->field_196c;
	scale_x = (float)((samples >> 4) & 0xf) * scale_x;
	scale_y = (float)(samples & 0xf) * scale_y;
	if (device->field_1970 != 3)
	{
		if (scale_x == 1.0f && scale_y == 1.0f)
		{
			if (device->back_buffer->size == device->front_buffer->size && device->back_buffer->format == device->front_buffer->format)
				device->flags &= ~0x4000;
		}
		else
		{
			device->flags |= 0x4000;
			if (device->flags & 0x100)
			{
				device->flags &= ~0x100;
				push_dword *push = begin_push(device);
				push_1(push, 0x40130, 0);
				device->put = push + 2;
			}
		}
	}
	device->field_96c = scale_x;
	device->field_970 = scale_y;
	function_3f6520(device, 0);
}

void __stdcall function_3f9f00(s_surface *target, s_surface *texture, float scale)
{
	s_saved_state saved;
	s_device *device = data_407488;
	function_3f94a0(device);
	function_3f7870(target, 0);
	function_3f8320(0, texture);
	function_3f90f0(&saved);
	function_3f8f60();
	float scale_x = device->field_96c;
	float scale_y = device->field_970;
	dword filter = data_404dd0[0][4];
	device->field_96c = scale;
	device->field_970 = scale;
	data_404dd0[0][4] = 5;
	function_3f9620(device);
	device->field_96c = scale_x;
	device->field_970 = scale_y;
	data_404dd0[0][4] = filter;
	function_3f91d0(&saved);
	function_3f9580(device);
}

__forceinline int clamp_depth(int value, int highest)
{
	if (value > highest)
		value = highest;
	return value < 0 ? 0 : value;
}

void __stdcall function_3f9fc0(dword count, const s_rectangle *rectangles, dword flags, dword color, float z, dword stencil)
{
	s_device *device = data_407488;
	s_surface *depth = device->depth_buffer;
	s_surface *target = device->render_target;
	dword depth_value = 0;
	dword old_format = 0;
	if (data_403a50[target->format_code()] & 1)
	{
		old_format = function_3fd860(target, depth);
		dword format = old_format & ~0x200 | 0x100;
		push_dword *push = begin_push(device);
		push_1(push, 0x40208, format);
		device->put = push + 2;
	}
	if (flags & 0xf0)
	{
		switch (target->format_code())
		{
		case 5:
		case 0x10:
			color = (((color >> 3 & 0x1f0000 | color & 0xfc00) >> 2) | color & 0xf8) >> 3;
			break;
		case 3:
		case 0x1c:
			color = (((color >> 3 & 0x1f0000 | color & 0xf800) >> 3) | color & 0xf8) >> 3;
			break;
		}
	}
	if (depth == 0)
	{
		flags &= ~3;
		if (flags == 0)
			return;
	}
	if (flags & 1)
	{
		switch (depth->format_code())
		{
		case 0x2c:
		case 0x30:
			depth_value = clamp_depth(function_3fcf00(z * 65535.0f), 0xffff);
			break;
		case 0x2a:
		case 0x2e:
			depth_value = clamp_depth(function_3fcf00(z * 16777215.0f), 0xffffff) << 8;
			break;
		case 0x2d:
		case 0x31:
			if (z == 0.0f)
				depth_value = 0;
			else
			{
				dword wide[2];
				*(double *)wide = z * 511.9375;
				depth_value = (wide[1] >> 8) - 0x8000 & 0xffff;
			}
			break;
		case 0x2b:
		case 0x2f:
			if (z == 0.0f)
				depth_value = 0;
			else
			{
				dword wide[2];
				*(double *)wide = z * 1e30;
				depth_value = (wide[1] - 0x8000000 & 0xfffffff0) << 4;
			}
			break;
		default:
			__assume(0);
		}
	}
	long left = device->viewport_x;
	long top = device->viewport_y;
	long right = device->viewport_width + left;
	long bottom = device->viewport_height + top;
	s_rectangle whole;
	if (count == 0)
	{
		s_rectangle viewport = { left, top, right, bottom };
		whole = viewport;
		rectangles = &whole;
		count = 1;
	}
	do
	{
		long x = rectangles->left > left ? rectangles->left : left;
		long y = rectangles->top > top ? rectangles->top : top;
		long end_x = rectangles->right < right ? rectangles->right : right;
		long end_y = rectangles->bottom < bottom ? rectangles->bottom : bottom;
		if (x < end_x && y < end_y)
		{
			x = function_3fcf00((float)x * device->field_95c + 0.5f);
			end_x = function_3fcf00((float)end_x * device->field_95c + 0.5f);
			y = function_3fcf00((float)y * device->field_960 + 0.5f);
			end_y = function_3fcf00((float)end_y * device->field_960 + 0.5f);
			push_dword *push = begin_push(device);
			push[0] = 0x81d98;
			push[1] = (end_x << 16) - 0x10000 | x;
			push[2] = (end_y << 16) - 0x10000 | y;
			push[3] = 0xc1d8c;
			push[4] = depth_value | stencil;
			push[5] = color;
			push[6] = flags;
			device->put = push + 7;
		}
		rectangles++;
		count--;
	}
	while (count != 0);
	if (old_format != 0)
	{
		push_dword *push = begin_push(device);
		push_1(push, 0x40208, old_format);
		device->put = push + 2;
	}
}

void __stdcall function_3fa3d0(s_pixel_shader *shader)
{
	s_device *device = data_407488;
	s_pixel_shader *old = device->pixel_shader;
	device->pixel_shader = shader;
	if (shader == 0)
	{
		data_407490 |= 0x4800;
		if (device->field_788 != 0)
			data_407490 |= 0x2000;
		function_3f56c0(data_4076e8);
		push_dword *push = begin_push(device);
		push = function_3f5ff0(push, device);
		push_1(push, 0x41e78, 0x210000);
		device->put = push + 2;
		return;
	}
	dword final_combiner = shader->definition[9] | shader->definition[8];
	if (final_combiner == 0 && device->field_788 != 0)
		data_407490 |= 0x2000;
	device->field_788 = final_combiner;
	device->field_78c = shader->definition[59] & 0x100;
	const dword *definition = shader->definition;
	device->field_790 = definition[54];
	data_407490 |= 0x4000;
	push_dword *push = begin_push(device);
	if (!(device->flags & 0x10))
	{
		memcpy(data_407498, definition, 57 * 4);
		data_4076b8 = definition[54];
	}
	if (old == 0)
		push = function_3f5ff0(push, device);
	push[0] = 0x200260;
	memcpy((dword *)push + 1, definition, 8 * 4);
	push[9] = 0x800a60;
	memcpy((dword *)push + 10, definition + 10, 32 * 4);
	push_1(push + 42, 0x417f8, definition[42]);
	push[44] = 0x81e20;
	push[45] = definition[43];
	push[46] = definition[44];
	push[47] = 0x241e40;
	memcpy((dword *)push + 48, definition + 45, 9 * 4);
	push[57] = 0x81e74;
	push[58] = definition[55];
	push[59] = definition[56];
	if (device->field_788 != 0)
	{
		push[60] = 0x80288;
		push[61] = definition[8];
		push[62] = definition[9];
		device->put = push + 63;
	}
	else
		device->put = push + 60;
}
