// Showing the picture, clearing it, and setting the pixel shader. Begin with D3DDevice_Swap. If back buffer and picture have the same size, the
// buffers only change places; if not, the library draws the back buffer into the front buffer itself: it remembers the title's targets and states,
// sets its own, draws one triangle and restores everything.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#undef min
#undef max

struct s_setting { int number; dword value; };

struct s_saved_state             // what d3d_set_quad_states changes
{
	s_pixel_shader *pixel_shader;
	dword vertex_shader;
	dword stage_1_operation;
	dword texture_programs;
	dword states[20];
	dword stage_states[11];
	dword pixel_states[PIXEL_SHADER_STATES];
};

extern const s_setting g_quad_render_states[20];
extern const s_setting g_quad_stage_states[11];
extern dword g_soft_display_filter_known, g_flicker_filter_known;

push_dword *__stdcall d3d_push_bump_environments(push_dword *push, s_device *device);
void __stdcall D3DDevice_SetRenderState_TextureFactor(dword value);
void __stdcall d3d_set_stage_state(dword stage, dword state, dword value);
push_dword *__stdcall d3d_push_program(push_dword *push, const dword *program, dword count);
void __stdcall D3DDevice_SetTexture(dword stage, s_surface *texture);
void __stdcall d3d_set_quad_states();
void __stdcall D3DDevice_SetPixelShader(s_pixel_shader *shader);
void __stdcall D3DDevice_End();
void __stdcall d3d_send_changes();
void __stdcall d3d_film_before_swap();
void __stdcall d3d_film_after_swap();

// Remembers the states that d3d_set_quad_states changes.
// @retail 0x3f90f0
void __stdcall d3d_save_states(s_saved_state *saved)
{
	s_device *device = g_current_device;
	saved->pixel_shader = device->pixel_shader;
	saved->vertex_shader = device->vertex_shader_handle;
	saved->stage_1_operation = g_stage_states[1][TS_COLOR_OPERATION];
	for (dword i = 0; i < 20; i++)
		saved->states[i] = g_render_states[g_quad_render_states[i].number];
	for (dword i = 0; i < 11; i++)
		saved->stage_states[i] = g_stage_states[0][g_quad_stage_states[i].number];
	if (saved->pixel_shader != 0)
	{
		for (dword i = 0; i < PIXEL_SHADER_STATES; i++)
			saved->pixel_states[i] = g_render_states[i];
		saved->texture_programs = g_render_states[RS_TEXTURE_PROGRAMS];
	}
}

// Restores them, with the start of the vertex program that was overwritten. On a "pure" device there is no copy of the program and of the
// pixel shader's states, so these stay as they are.
// @retail 0x3f91d0
void __stdcall d3d_restore_states(s_saved_state *saved)
{
	s_device *device = g_current_device;
	D3DDevice_SetPixelShader(saved->pixel_shader);
	dword no_copies = device->flags & DEVICE_NO_COPIES;
	dword operation = saved->stage_1_operation;
	if (operation != g_stage_states[1][TS_COLOR_OPERATION])
	{
		g_changes |= operation < OP_BUMP ? CHANGED_COMBINERS : CHANGED_COMBINERS | CHANGED_TEXTURE_PROGRAMS | CHANGED_TEXTURES;
		g_stage_states[1][TS_COLOR_OPERATION] = operation;
	}
	for (dword i = 0; i < 20; i++)
	{
		int number = g_quad_render_states[i].number;
		dword value = saved->states[i];
		if ((number >= FIRST_MARKED_STATE || !(g_current_device->flags & DEVICE_NO_COPIES)) && value != g_render_states[number])
			set_render_state(number, value);
	}
	for (dword i = 0; i < 11; i++)
	{
		if (saved->stage_states[i] != g_stage_states[0][g_quad_stage_states[i].number])
			d3d_set_stage_state(0, g_quad_stage_states[i].number, saved->stage_states[i]);
	}
	if (no_copies == 0)
	{
		if (saved->pixel_shader != 0)
		{
			for (dword i = 0; i < PIXEL_SHADER_STATES; i++)
			{
				const dword *definition = saved->pixel_shader->definition;
				// without a last combiner of its own the shader has not changed those two states
				if (definition[RS_FINAL_COMBINER] != 0 || definition[RS_FINAL_COMBINER + 1] != 0 || i < RS_FINAL_COMBINER || i > RS_FINAL_COMBINER + 1)
					set_render_state(i, saved->pixel_states[i]);
			}
			set_render_state(RS_TEXTURE_PROGRAMS, saved->texture_programs);
		}
		s_device *current = g_current_device;
		push_dword *push = begin_push(current);
		push_1(push, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_LOAD), 0);
		current->put = d3d_push_program(push + 2, device->program[0], 8);
	}
	push_dword *push = begin_push(device);
	dword flags = device->vertex_shader->flags;
	if (!(flags & (SHADER_TRANSFORMED | SHADER_PROGRAM)))
	{
		push_1(push, METHOD(1, NV097_SET_TRANSFORM_EXECUTION_MODE), EXECUTE_FIXED);
		push += 2;
	}
	else
	{
		push_2(push, METHOD(2, NV097_SET_TRANSFORM_EXECUTION_MODE), EXECUTE_PROGRAM, flags & SHADER_WRITES_CONSTANTS);
		push_1(push + 3, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_START), device->program_start);
		push += 5;
	}
	device->put = d3d_push_viewport(device, push);
}

// Makes the front buffer the render target and the back buffer the only texture.
// @retail 0x3f9450
void __stdcall d3d_target_front_buffer(s_device *device)
{
	D3DDevice_SetRenderTarget(device->front_buffer, 0);
	D3DDevice_SetTexture(0, device->back_buffer);
	D3DDevice_SetTexture(1, 0);
	D3DDevice_SetTexture(2, 0);
	D3DDevice_SetTexture(3, 0);
}

// Remembers targets, textures and viewport, with a reference to each.
// @retail 0x3f94a0
void __stdcall d3d_save_targets(s_device *device)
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

// Restores what d3d_save_targets has remembered, and gives the references back.
// @retail 0x3f9580
void __stdcall d3d_restore_targets(s_device *device)
{
	D3DDevice_SetRenderTarget(device->saved_target, device->saved_depth);
	D3DDevice_SetViewport(&device->saved_viewport);
	D3DResource_Release(device->saved_target);
	if (device->saved_depth != 0)
		D3DResource_Release(device->saved_depth);
	for (dword i = 0; i < 4; i++)
	{
		D3DDevice_SetTexture(i, device->saved_textures[i]);
		if (device->saved_textures[i] != 0)
			release_reference(device->saved_textures[i]);
	}
}

__forceinline void begin_drawing(dword type)
{
	s_device *device = g_current_device;
	d3d_send_changes();
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_BEGIN_END), type);
	device->put = push + 2;
	device->flags |= DEVICE_DRAWING;
}

__forceinline void set_vertex_data(dword index, float a, float b)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	device->put = push_two(push, METHOD(2, NV097_SET_VERTEX_DATA2F_M) + index * 8, a, b);
}

// Draws the texture of stage 0 over the whole render target, as one triangle of four times the size, which the target cuts off.
// @retail 0x3f9620
void __stdcall d3d_draw_screen_quad(s_device *device)
{
	float scale_x = device->buffer_scale_x;
	float scale_y = device->buffer_scale_y;
	dword width = device->render_target->width();
	dword height = device->render_target->height();
	float offset_x = 0.0f;
	float offset_y = 0.0f;
	if (g_stage_states[0][TS_MINIFY] == FILTER_QUINCUNX || g_stage_states[0][TS_MINIFY] == FILTER_GAUSSIAN)
	{
		if (scale_x == 2.0f)
			offset_x = 0.5f;
		if (scale_y == 2.0f)
			offset_y = 0.5f;
	}
	begin_drawing(DRAW_TRIANGLES);
	set_vertex_data(ELEMENT_COORDINATES, offset_x, offset_y);
	set_vertex_data(ELEMENT_POSITION, 0.0f, 0.0f);
	set_vertex_data(ELEMENT_COORDINATES, (float)width * scale_x * 4.0f + offset_x, offset_y);
	set_vertex_data(ELEMENT_POSITION, (float)width * 4.0f, 0.0f);
	set_vertex_data(ELEMENT_COORDINATES, offset_x, (float)height * scale_y * 4.0f + offset_y);
	set_vertex_data(ELEMENT_POSITION, 0.0f, (float)height * 4.0f);
	D3DDevice_End();
}

__forceinline dword flip_command(dword address)
{
	dword interval = g_render_states[RS_INTERVAL];
	if (interval == INTERVAL_DEFAULT)
		interval = INTERVAL_ONE;
	if (interval & INTERVAL_ONE)
		address |= 1;
	if (interval & INTERVAL_TWO)
		address |= 2;
	if (interval & INTERVAL_FOUR)
		address |= 3;
	if (interval & INTERVAL_AT_ONCE)
		address |= SHOW_AT_ONCE;
	return COMMAND(COMMAND_SHOW_PICTURE, address);
}

// Returns the software command that shows a picture, with the presentation interval in its low bits.
// @retail 0x3f98b0
dword __stdcall d3d_flip_command(dword address)
{
	return flip_command(address);
}

// Draws the back buffer into the front buffer and restores the state. With three buffers the picture goes into the hidden front
// buffer, which is shown at the next retrace.
// @retail 0x3f98f0
void __stdcall d3d_swap_by_copy(s_device *device, dword flags)
{
	s_saved_state saved;
	if (flags & (SWAP_DRAW | SWAP_TARGET))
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
		d3d_save_targets(device);
		d3d_target_front_buffer(device);
		if (flags & SWAP_DRAW)
		{
			d3d_save_states(&saved);
			d3d_set_quad_states();
		}
		push_dword *start = begin_push(device);
		push_dword *push = start;
		if (device->buffer_count < 3)      // the front buffer is on the screen: draw into it only after a retrace
		{
			if (g_render_states[RS_INTERVAL] != INTERVAL_AT_ONCE)
			{
				push_1(start, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
				push = start + 2;
			}
			push_1(push, METHOD(1, NV097_NO_OPERATION), d3d_flip_command(device->front_buffer->data));
			push_1(push + 2, METHOD(1, NV097_FLIP_INCREMENT_WRITE), 0);
			push_1(push + 4, METHOD(1, NV097_NO_OPERATION), 0);
			push_1(push + 6, METHOD(1, NV097_FLIP_STALL), 0);
			push += 8;
		}
		else
		{
			push_1(start, METHOD(1, NV097_FLIP_INCREMENT_WRITE), 0);
			push_1(start + 2, METHOD(1, NV097_NO_OPERATION), 0);
			push_1(start + 4, METHOD(1, NV097_FLIP_STALL), 0);
			push = start + 6;
		}
		device->put = push;
	}
	if (flags & SWAP_DRAW)
	{
		d3d_draw_screen_quad(device);
		d3d_restore_states(&saved);
	}
	if (flags & SWAP_FINISH)
	{
		d3d_restore_targets(device);
		if (device->buffer_count == 3)
		{
			push_dword *push = begin_push(device);
			push_1(push, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
			push_1(push + 2, METHOD(1, NV097_NO_OPERATION), d3d_flip_command(device->front_buffer->data));
			device->put = push + 4;
		}
	}
}

// Passes the pictures on from buffer to buffer and shows the front one at the right retrace.
// @retail 0x3f9a70
void __stdcall d3d_swap_by_flip(s_device *device)
{
	dword count = device->buffer_count;      // `back_buffer`, `front_buffer` and `third_buffer` stand behind each other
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
	push_1(push, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
	push_1(push + 2, METHOD(1, NV097_NO_OPERATION), flip_command(address));
	push_1(push + 4, METHOD(1, NV097_FLIP_INCREMENT_WRITE), 0);
	push_1(push + 6, METHOD(1, NV097_NO_OPERATION), 0);
	push += 8;
	if (device->render_target != device->back_buffer && g_render_states[RS_INTERVAL] != INTERVAL_AT_ONCE)
		device->flags |= DEVICE_STALL_LATER;
	else
	{
		push_1(push, METHOD(1, NV097_FLIP_STALL), 0);
		push += 2;
	}
	push_1(push, METHOD(1, NV097_SET_SURFACE_COLOR_OFFSET), device->back_buffer->data);
	device->put = push + 2;
}

// Brings a new video mode to the encoder, after the first picture for it is ready. A picture that was kept from the title
// before is freed then.
// @retail 0x3f9b80
void __stdcall d3d_switch_display_mode(s_device *device)
{
	dword pitch = device->miniport.display_pitch;
	dword mode = device->miniport.display_mode;
	dword format = device->miniport.display_format;
	s_registers *registers = device->miniport.registers;
	d3d_wait_for_fence(g_current_device->time, WAIT_FOR_ALL);
	if (device->miniport.mode_flags & MODE_FIELDS)
		pitch >>= 1;
	dword data = device->front_buffer->data;
	dword step = 0;
	do
	{
		s_miniport *miniport = &g_current_device->miniport;
		miniport->retrace_event.signaled = 0;
		KeWaitForSingleObject(&miniport->retrace_event, UserRequest, UserMode, 0, 0);
		step = AvSetDisplayMode(registers, step, mode, format, pitch, data);
	}
	while (step != 0);
	if (device->miniport.mode_flags & MODE_FIELDS)
		AvSendTVEncoderOption(device->miniport.registers, ENCODER_FLICKER_FILTER, 0, 0);
	s_miniport *miniport = &device->miniport;
	dword field;
	AvSendTVEncoderOption(miniport->registers, ENCODER_FIELD, 0, &field);
	if (!((device->miniport.retrace_count ^ field) & 1))      // from now on the lowest bit of the count tells which half picture is shown
		device->miniport.retrace_count++;
	g_flicker_filter_known = 0;
	g_soft_display_filter_known = 0;
	miniport->set_pixel_clock();
	void *saved = AvGetSavedDataAddress();
	if (saved != 0)
	{
		dword size = MmQueryAllocationSize(saved);
		MmPersistContiguousMemory(saved, size, 0);
		MmFreeContiguousMemory(saved);
		AvSetSavedDataAddress(0);
	}
	AvSendTVEncoderOption(registers, ENCODER_BLANK, 0, 0);
	device->miniport.mode_pending = 0;
}

// Remembers the fence of this swap, so that the title cannot get more than two pictures ahead, and switches the video mode if
// that is still to be done.
// @retail 0x3f9cc0
void __stdcall d3d_finish_swap(s_device *device)
{
	touch(device, device->front_buffer);
	device->swap_times[device->swap_count & 1] = d3d_set_fence(0);
	if (device->miniport.mode_pending != 0)
		d3d_switch_display_mode(device);
}

__forceinline void next_picture(s_device *device)
{
	d3d_set_fence(0);
	dword time = device->swap_times[(device->swap_count - 1) & 1];
	if (time != 0)
		d3d_wait_for_fence(time, WAIT_FOR_SWAP);
	device->swap_count++;
}

// Shows the finished picture, either by exchanging the buffers or, with multisampling or scaling, by drawing it into the front
// buffer. The SWAP_ bits divide this into steps; 0 does all. Returns the number of the swap.
// @retail 0x3f9d00
dword __stdcall D3DDevice_Swap(dword flags)
{
	s_device *device = g_current_device;
	if (device->tool_command != 0 || device->tool_state != 0)
		d3d_film_before_swap();
	if (flags == 0)
		flags = SWAP_DRAW | SWAP_FINISH;
	if (device->flags & DEVICE_SWAPS_BY_COPY)
	{
		if (flags & (SWAP_DRAW | SWAP_TARGET))
			next_picture(device);
		d3d_swap_by_copy(device, flags);
		if (flags & SWAP_FINISH)
			d3d_finish_swap(device);
	}
	else
	{
		if (flags & SWAP_FINISH)
		{
			next_picture(device);
			d3d_swap_by_flip(device);
			d3d_finish_swap(device);
		}
	}
	if (flags & SWAP_FINISH)
	{
		g_changes |= CHANGED_LIGHTS | CHANGED_LIGHTING;      // the lights are sent again for each picture; the reason is not known
		if (device->tool_command != 0 || device->tool_state != 0)
			d3d_film_after_swap();
	}
	return device->swap_count;
}

// Lets the title draw into a smaller part of the back buffer; at the swap it is stretched to the whole picture.
// @retail 0x3f9df0
void __stdcall D3DDevice_SetBackBufferScale(float scale_x, float scale_y)
{
	s_device *device = g_current_device;
	dword samples = device->multisample;
	scale_x = (float)MULTISAMPLE_X(samples) * scale_x;
	scale_y = (float)MULTISAMPLE_Y(samples) * scale_y;
	if (device->swap_effect != SWAP_EFFECT_COPY)
	{
		if (scale_x == 1.0f && scale_y == 1.0f)
		{
			if (device->back_buffer->size == device->front_buffer->size && device->back_buffer->format == device->front_buffer->format)
				device->flags &= ~DEVICE_SWAPS_BY_COPY;
		}
		else
		{
			device->flags |= DEVICE_SWAPS_BY_COPY;
			if (device->flags & DEVICE_STALL_LATER)
			{
				device->flags &= ~DEVICE_STALL_LATER;
				push_dword *push = begin_push(device);
				push_1(push, METHOD(1, NV097_FLIP_STALL), 0);
				device->put = push + 2;
			}
		}
	}
	device->buffer_scale_x = scale_x;
	device->buffer_scale_y = scale_y;
	d3d_update_scale(device, 0);
}

// Draws a texture into another surface, `scale` texels for each pixel, and restores the state.
// @retail 0x3f9f00
void __stdcall d3d_draw_scaled_copy(s_surface *target, s_surface *texture, float scale)
{
	s_saved_state saved;
	s_device *device = g_current_device;
	d3d_save_targets(device);
	D3DDevice_SetRenderTarget(target, 0);
	D3DDevice_SetTexture(0, texture);
	d3d_save_states(&saved);
	d3d_set_quad_states();
	float scale_x = device->buffer_scale_x;
	float scale_y = device->buffer_scale_y;
	dword filter = g_stage_states[0][TS_MINIFY];
	device->buffer_scale_x = scale;
	device->buffer_scale_y = scale;
	g_stage_states[0][TS_MINIFY] = FILTER_GAUSSIAN;
	d3d_draw_screen_quad(device);
	device->buffer_scale_x = scale_x;
	device->buffer_scale_y = scale_y;
	g_stage_states[0][TS_MINIFY] = filter;
	d3d_restore_states(&saved);
	d3d_restore_targets(device);
}

__forceinline int clamp_depth(int value, int highest)
{
	if (value > highest)
		value = highest;
	return value < 0 ? 0 : value;
}

// Clears the target, depth and stencil in the given rectangles, or in the whole viewport. What the CLEAR_ bits do not name
// stays.
// @retail 0x3f9fc0
void __stdcall D3DDevice_Clear(dword count, const s_rectangle *rectangles, dword flags, dword color, float z, dword stencil)
{
	s_device *device = g_current_device;
	s_surface *depth = device->depth_buffer;
	s_surface *target = device->render_target;
	dword depth_value = 0;
	dword old_format = 0;
	if (g_format_properties[target->format_code()] & PROPERTY_SWIZZLED)      // the chip clears them as if they were stored line by line
	{
		old_format = d3d_target_format(target, depth);
		dword format = old_format & ~NV097_SET_SURFACE_FORMAT_SWIZZLE | NV097_SET_SURFACE_FORMAT_PITCH;
		push_dword *push = begin_push(device);
		push_1(push, METHOD(1, NV097_SET_SURFACE_FORMAT), format);
		device->put = push + 2;
	}
	if (flags & CLEAR_COLOR)
	{
		switch (target->format_code())      // from 32 to 16 bits
		{
		case FORMAT_R5G6B5:
		case FORMAT_LINEAR_A1R5G5B5:      // as in the original, though this format has five bits for green
			color = (((color >> 3 & 0x1f0000 | color & 0xfc00) >> 2) | color & 0xf8) >> 3;
			break;
		case FORMAT_X1R5G5B5:
		case FORMAT_LINEAR_X1R5G5B5:
			color = (((color >> 3 & 0x1f0000 | color & 0xf800) >> 3) | color & 0xf8) >> 3;
			break;
		}
	}
	if (depth == 0)
	{
		flags &= ~(CLEAR_DEPTH | CLEAR_STENCIL);
		if (flags == 0)
			return;
	}
	if (flags & SWAP_DRAW)
	{
		switch (depth->format_code())
		{
		case FORMAT_D16:
		case FORMAT_LINEAR_D16:
			depth_value = clamp_depth(d3d_float_to_int(z * HIGHEST_D16), 0xffff);
			break;
		case FORMAT_D24S8:
		case FORMAT_LINEAR_D24S8:
			depth_value = clamp_depth(d3d_float_to_int(z * HIGHEST_D24), 0xffffff) << 8;
			break;
		case FORMAT_F16:
		case FORMAT_LINEAR_F16:
			if (z == 0.0f)
				depth_value = 0;
			else
			{
				dword wide[2];      // exponent and the highest bits of a double, with another zero of the exponent
				*(double *)wide = z * 511.9375;
				depth_value = (wide[1] >> 8) - 0x8000 & 0xffff;
			}
			break;
		case FORMAT_F24S8:
		case FORMAT_LINEAR_F24S8:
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
			x = d3d_float_to_int((float)x * device->scale_x + 0.5f);
			end_x = d3d_float_to_int((float)end_x * device->scale_x + 0.5f);
			y = d3d_float_to_int((float)y * device->scale_y + 0.5f);
			end_y = d3d_float_to_int((float)end_y * device->scale_y + 0.5f);
			push_dword *push = begin_push(device);
			push[0] = METHOD(2, NV097_SET_CLEAR_RECT_HORIZONTAL);
			push[1] = (end_x << 16) - 0x10000 | x;       // the last column and line, not the ones behind them
			push[2] = (end_y << 16) - 0x10000 | y;
			push[3] = METHOD(3, NV097_SET_ZSTENCIL_CLEAR_VALUE);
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
		push_1(push, METHOD(1, NV097_SET_SURFACE_FORMAT), old_format);
		device->put = push + 2;
	}
}

#define SHADER_TEXTURE_PROGRAMS 54     // in a definition; among the render states it has number RS_TEXTURE_PROGRAMS

// Sets the pixel shader, null = the texture stage states make the combiners' program. Everything in the definition goes to the
// chip at once.
// @retail 0x3fa3d0
void __stdcall D3DDevice_SetPixelShader(s_pixel_shader *shader)
{
	s_device *device = g_current_device;
	s_pixel_shader *old = device->pixel_shader;
	device->pixel_shader = shader;
	if (shader == 0)
	{
		g_changes |= CHANGED_COMBINERS | CHANGED_TEXTURE_PROGRAMS;
		if (device->final_combiner != 0)
			g_changes |= CHANGED_FOG;
		D3DDevice_SetRenderState_TextureFactor(g_render_states[RS_TEXTURE_FACTOR]);
		push_dword *push = begin_push(device);
		push = d3d_push_bump_environments(push, device);
		push_1(push, METHOD(1, NV097_SET_SHADER_OTHER_STAGE_INPUT), OTHER_STAGE_INPUT_BEFORE);
		device->put = push + 2;
		return;
	}
	dword final_combiner = shader->definition[RS_FINAL_COMBINER + 1] | shader->definition[RS_FINAL_COMBINER];
	if (final_combiner == 0 && device->final_combiner != 0)
		g_changes |= CHANGED_FOG;
	device->final_combiner = final_combiner;
	device->fits_programs = shader->definition[59] & 0x100;      // behind the 57 states and one or two dwords that are not looked at
	const dword *definition = shader->definition;
	device->texture_programs = definition[SHADER_TEXTURE_PROGRAMS];
	g_changes |= CHANGED_TEXTURE_PROGRAMS;
	push_dword *push = begin_push(device);
	if (!(device->flags & DEVICE_NO_COPIES))
	{
		memcpy(g_render_states, definition, PIXEL_SHADER_STATES * 4);
		g_render_states[RS_TEXTURE_PROGRAMS] = definition[SHADER_TEXTURE_PROGRAMS];
	}
	if (old == 0)
		push = d3d_push_bump_environments(push, device);
	// the definition is laid out like the chip's registers, so it goes there in blocks
	push[0] = METHOD(8, NV097_SET_COMBINER_ALPHA_ICW);
	memcpy((dword *)push + 1, definition, 8 * 4);
	push[9] = METHOD(32, NV097_SET_COMBINER_FACTOR0);
	memcpy((dword *)push + 10, definition + 10, 32 * 4);
	push_1(push + 42, METHOD(1, NV097_SET_SHADER_CLIP_PLANE_MODE), definition[42]);
	push[44] = METHOD(2, NV097_SET_SPECULAR_FOG_FACTOR);
	push[45] = definition[43];
	push[46] = definition[44];
	push[47] = METHOD(9, NV097_SET_COMBINER_COLOR_OCW);
	memcpy((dword *)push + 48, definition + 45, 9 * 4);
	push[57] = METHOD(2, NV097_SET_DOT_RGBMAPPING);
	push[58] = definition[55];
	push[59] = definition[56];
	if (device->final_combiner != 0)
	{
		push[60] = METHOD(2, NV097_SET_COMBINER_SPECULAR_FOG_CW0);
		push[61] = definition[RS_FINAL_COMBINER];
		push[62] = definition[RS_FINAL_COMBINER + 1];
		device->put = push + 63;
	}
	else
		device->put = push + 60;
}
