// Showing the picture, clearing it, and setting the pixel shader. Begin with D3DDevice_Swap. There are two kinds of swap. If the back buffer is
// like the picture on the screen, the buffers only change places. If it has another size or several samples for a pixel, or if the title asks for a
// copy (k_swap_effect_copy), the library draws the back buffer into the front buffer itself: it saves the title's targets and states, sets its
// own, draws one triangle and restores what it has saved. The title can also draw that picture itself, between two calls of D3DDevice_Swap. The
// pixel shader stands here because a copy has to switch the title's off and on again.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"
#undef min
#undef max

struct s_saved_state             // what d3d_set_picture_states changes
{
	s_pixel_shader *pixel_shader;
	dword vertex_shader;         // nothing reads it: the device still has the same shader when the states are restored
	dword stage_1_operation;
	dword texture_programs;      // this and `pixel_states` are filled in only if there is a pixel shader
	dword states[k_picture_render_states];
	dword stage_states[k_picture_stage_states];
	dword pixel_states[k_pixel_shader_states];
};
CHECK_SIZE(s_saved_state, 0x170);

push_dword *__stdcall d3d_push_bump_environments(push_dword *push, s_device *device);           // render_states.cpp
void __stdcall d3d_set_stage_state(dword stage, dword state, dword value);                      // render_states.cpp
push_dword *__stdcall d3d_push_program(push_dword *push, const dword *program, dword count);    // shaders_and_targets.cpp
void __stdcall d3d_set_picture_states();                                                        // textures_and_viewport.cpp
void __stdcall d3d_film_before_swap();                                                          // film.cpp
void __stdcall d3d_film_after_swap();                                                           // film.cpp

// Saves the states that d3d_set_picture_states changes.
// @retail 0x3f90f0
void __stdcall d3d_save_states(s_saved_state *saved)
{
	s_device *device = g_current_device;
	saved->pixel_shader = device->pixel_shader;
	saved->vertex_shader = device->vertex_shader_handle;
	saved->stage_1_operation = g_stage_states[1][_ts_color_operation];
	for (dword i = 0; i < k_picture_render_states; i++)
		saved->states[i] = g_render_states[g_picture_render_states[i].number];
	for (dword i = 0; i < k_picture_stage_states; i++)
		saved->stage_states[i] = g_stage_states[0][g_picture_stage_states[i].number];
	if (saved->pixel_shader != 0)
	{
		for (dword i = 0; i < k_pixel_shader_states; i++)
			saved->pixel_states[i] = g_render_states[i];
		saved->texture_programs = g_render_states[_rs_texture_programs];
	}
}

// Restores the states that d3d_save_states has saved, and the start of the vertex program that was overwritten. The pixel shader is always set again.
// But a "pure" device (k_device_no_copies) has no copy of the vertex program, of the render states below k_first_marked_state, and of changes that
// the title has made to the pixel shader's states after setting it: these are not restored.
// @retail 0x3f91d0
void __stdcall d3d_restore_states(s_saved_state *saved)
{
	s_device *device = g_current_device;
	// the pixel shader and the states of the stages; of the render states only those that are different now
	D3DDevice_SetPixelShader(saved->pixel_shader);
	dword no_copies = device->flags & k_device_no_copies;
	dword operation = saved->stage_1_operation;
	if (operation != g_stage_states[1][_ts_color_operation])
	{
		g_changes |= operation < _op_bump ? k_changed_combiners : k_changed_combiners | k_changed_texture_programs | k_changed_textures;
		g_stage_states[1][_ts_color_operation] = operation;
	}
	for (dword i = 0; i < k_picture_render_states; i++)
	{
		int number = g_picture_render_states[i].number;
		dword value = saved->states[i];
		if ((number >= k_first_marked_state || !(g_current_device->flags & k_device_no_copies)) && value != g_render_states[number])
			set_render_state(number, value);
	}
	for (dword i = 0; i < k_picture_stage_states; i++)
	{
		if (saved->stage_states[i] != g_stage_states[0][g_picture_stage_states[i].number])
			d3d_set_stage_state(0, g_picture_stage_states[i].number, saved->stage_states[i]);
	}
	if (no_copies == 0)
	{
		// what the title has changed in the pixel shader's states, and the vertex program
		if (saved->pixel_shader != 0)
		{
			for (dword i = 0; i < k_pixel_shader_states; i++)
			{
				const dword *definition = saved->pixel_shader->definition;
				// without a last combiner of its own the shader has not changed those two states
				if (definition[_rs_final_combiner] != 0 || definition[_rs_final_combiner + 1] != 0 || i < _rs_final_combiner || i > _rs_final_combiner + 1)
					set_render_state(i, saved->pixel_states[i]);
			}
			set_render_state(_rs_texture_programs, saved->texture_programs);
		}
		s_device *current = g_current_device;
		push_dword *push = begin_push(current);
		push_1(push, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_LOAD), 0);
		current->put = d3d_push_program(push + 2, device->program[0], k_picture_program_size);
	}
	// how the title's vertices are transformed, and the viewport
	push_dword *push = begin_push(device);
	dword flags = device->vertex_shader->flags;
	if (!(flags & (k_shader_transformed | k_shader_program)))
	{
		push_1(push, METHOD(1, NV097_SET_TRANSFORM_EXECUTION_MODE), k_execute_fixed);
		push += 2;
	}
	else
	{
		push_2(push, METHOD(2, NV097_SET_TRANSFORM_EXECUTION_MODE), k_execute_program, flags & k_shader_writes_constants);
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

// Saves targets, textures and viewport, with a reference to each surface.
// @retail 0x3f94a0
void __stdcall d3d_save_targets(s_device *device)
{
	device->saved_target = device->render_target;
	add_reference(device->saved_target);
	device->saved_depth = device->depth_buffer;
	if (device->saved_depth != 0)
		add_reference(device->saved_depth);
	for (dword i = 0; i < k_stage_count; i++)
	{
		device->saved_textures[i] = (s_surface *)device->textures[i];
		if (device->saved_textures[i] != 0)
			add_reference(device->saved_textures[i]);
	}
	device->saved_viewport = *(const s_viewport *)&device->viewport_x;
}

// Restores what d3d_save_targets has saved, and gives the references back.
// @retail 0x3f9580
void __stdcall d3d_restore_targets(s_device *device)
{
	D3DDevice_SetRenderTarget(device->saved_target, device->saved_depth);
	D3DDevice_SetViewport(&device->saved_viewport);
	D3DResource_Release(device->saved_target);
	if (device->saved_depth != 0)
		D3DResource_Release(device->saved_depth);
	for (dword i = 0; i < k_stage_count; i++)
	{
		D3DDevice_SetTexture(i, device->saved_textures[i]);
		if (device->saved_textures[i] != 0)
			release_reference(device->saved_textures[i]);
	}
}

// Sets two values of a vertex element. The position comes last for each vertex: it finishes the vertex.
__forceinline void set_vertex_data(dword index, float a, float b)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	device->put = push_2_floats(push, METHOD(2, NV097_SET_VERTEX_DATA2F_M) + index * 8, a, b);
}

// Draws the texture of stage 0 over the whole render target, as one triangle of four times the width and height, which the target cuts off. The
// scales of the back buffer say how many texels go into a pixel.
// @retail 0x3f9620
void __stdcall d3d_draw_picture(s_device *device)
{
	float scale_x = device->buffer_scale_x;
	float scale_y = device->buffer_scale_y;
	dword width = device->render_target->width();
	dword height = device->render_target->height();
	float offset_x = 0.0f;       // half a texel for the two filters that take several samples, in a direction in which two of them make one pixel
	float offset_y = 0.0f;
	if (g_stage_states[0][_ts_minify] == k_filter_quincunx || g_stage_states[0][_ts_minify] == k_filter_gaussian)
	{
		if (scale_x == 2.0f)
			offset_x = 0.5f;
		if (scale_y == 2.0f)
			offset_y = 0.5f;
	}
	begin_drawing(k_draw_triangles);
	set_vertex_data(_element_coordinates, offset_x, offset_y);
	set_vertex_data(_element_position, 0.0f, 0.0f);
	set_vertex_data(_element_coordinates, (float)width * scale_x * 4.0f + offset_x, offset_y);
	set_vertex_data(_element_position, (float)width * 4.0f, 0.0f);
	set_vertex_data(_element_coordinates, offset_x, (float)height * scale_y * 4.0f + offset_y);
	set_vertex_data(_element_position, 0.0f, (float)height * 4.0f);
	D3DDevice_End();
}

// Returns the software command that shows the picture at `address`. The lowest bits of the address, which are free, say for how many retraces the
// last picture stays (three bits, at most 3), and with k_show_at_once that a late picture does not wait for the next retrace. Both come from the
// render state for the interval.
__forceinline dword flip_command(dword address)
{
	dword interval = g_render_states[_rs_interval];
	if (interval == k_interval_default)
		interval = k_interval_one;
	if (interval & k_interval_one)
		address |= 1;
	if (interval & k_interval_two)
		address |= 2;
	if (interval & k_interval_three)
		address |= 3;
	if (interval & k_interval_at_once)
		address |= k_show_at_once;
	return COMMAND(k_command_show_picture, address);
}

// Returns the software command that shows the picture at `address`, see flip_command.
// @retail 0x3f98b0
dword __stdcall d3d_flip_command(dword address)
{
	return flip_command(address);
}

// Does the steps of a swap by copy that `flags` names. k_swap_target makes the front buffer the target, so that the title can draw the picture into
// it. k_swap_draw does the same and draws the back buffer into it. k_swap_finish restores the title's targets; without it the title has to call again
// with it. With three buffers the picture goes into a hidden front buffer, which k_swap_finish orders to be shown.
// @retail 0x3f98f0
void __stdcall d3d_swap_by_copy(s_device *device, dword flags)
{
	s_saved_state saved;
	if (flags & (k_swap_draw | k_swap_target))
	{
		if (device->color_buffer_count == 3)      // the two front buffers change places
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
		if (flags & k_swap_draw)
		{
			d3d_save_states(&saved);
			d3d_set_picture_states();
		}
		push_dword *start = begin_push(device);
		push_dword *push = start;
		// with two buffers the front one is on the screen: draw into it only when flip_command's order is done, which waits for a retrace if the
		// interval says so
		if (device->color_buffer_count < 3)
		{
			if (g_render_states[_rs_interval] != k_interval_at_once)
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
	if (flags & k_swap_draw)
	{
		d3d_draw_picture(device);
		d3d_restore_states(&saved);
	}
	if (flags & k_swap_finish)
	{
		d3d_restore_targets(device);
		if (device->color_buffer_count == 3)
		{
			push_dword *push = begin_push(device);
			push_1(push, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
			push_1(push + 2, METHOD(1, NV097_NO_OPERATION), d3d_flip_command(device->front_buffer->data));
			device->put = push + 4;
		}
	}
}

// Passes the pictures on from buffer to buffer and orders the front one to be shown at the right retrace. The memory of the back buffer goes to the
// front buffer, that of the front buffer to the third one if there is one, and that of the last one to the back buffer.
// @retail 0x3f9a70
void __stdcall d3d_swap_by_flip(s_device *device)
{
	dword count = device->color_buffer_count;      // `back_buffer`, `front_buffer` and `third_buffer` are one after the other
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
	if (device->render_target != device->back_buffer && g_render_states[_rs_interval] != k_interval_at_once)
		device->flags |= k_device_stall_later;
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
	d3d_wait_for_fence(g_current_device->time, k_wait_for_all);
	if (device->miniport.mode_flags & k_mode_fields)
		pitch >>= 1;
	// the kernel changes the mode in steps, each one after a retrace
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
	if (device->miniport.mode_flags & k_mode_fields)
		AvSendTVEncoderOption(device->miniport.registers, k_encoder_flicker_filter, 0, 0);
	s_miniport *miniport = &device->miniport;
	dword field;
	AvSendTVEncoderOption(miniport->registers, k_encoder_field, 0, &field);
	if (!((device->miniport.retrace_count ^ field) & 1))      // from now on the lowest bit of the count tells which half picture is shown
		device->miniport.retrace_count++;
	g_flicker_filter_known = 0;
	g_soft_display_filter_known = 0;
	miniport->set_pixel_clock();
	// the picture of the title before
	void *saved = AvGetSavedDataAddress();
	if (saved != 0)
	{
		dword size = MmQueryAllocationSize(saved);
		MmPersistContiguousMemory(saved, size, 0);
		MmFreeContiguousMemory(saved);
		AvSetSavedDataAddress(0);
	}
	AvSendTVEncoderOption(registers, k_encoder_blank, 0, 0);
	device->miniport.mode_pending = 0;
}

// Notes the fence of this swap for next_picture, and switches the video mode if that is still to be done.
// @retail 0x3f9cc0
void __stdcall d3d_finish_swap(s_device *device)
{
	touch(device, device->front_buffer);
	device->swap_times[device->swap_count & 1] = d3d_set_fence(0);
	if (device->miniport.mode_pending != 0)
		d3d_switch_display_mode(device);
}

// Sets a fence, waits for the fence of the swap before the last one, so that the title cannot get more than two pictures ahead, and counts this one.
__forceinline void next_picture(s_device *device)
{
	d3d_set_fence(0);
	dword time = device->swap_times[(device->swap_count - 1) & 1];
	if (time != 0)
		d3d_wait_for_fence(time, k_wait_for_swap);
	device->swap_count++;
}

// Shows the finished picture, by exchanging the buffers or by drawing it into the front buffer: see the first lines of this file. The k_swap_ bits
// divide this into steps; 0 does all. If the buffers are exchanged, only k_swap_finish does. Returns the number of swaps until now, this one
// included; if a copy is done in several calls, the first counts. The tool that films the screen (film.cpp) gets its turn in each call.
// @retail 0x3f9d00
dword __stdcall D3DDevice_Swap(dword flags)
{
	s_device *device = g_current_device;
	if (device->tool_command != 0 || device->tool_state != 0)
		d3d_film_before_swap();
	if (flags == 0)
		flags = k_swap_draw | k_swap_finish;
	if (device->flags & k_device_swaps_by_copy)
	{
		if (flags & (k_swap_draw | k_swap_target))
			next_picture(device);
		d3d_swap_by_copy(device, flags);
		if (flags & k_swap_finish)
			d3d_finish_swap(device);
	}
	else
	{
		if (flags & k_swap_finish)
		{
			next_picture(device);
			d3d_swap_by_flip(device);
			d3d_finish_swap(device);
		}
	}
	if (flags & k_swap_finish)
	{
		g_changes |= k_changed_lights | k_changed_lighting;      // the lights are sent again for each picture; the reason is not known
		if (device->tool_command != 0 || device->tool_state != 0)
			d3d_film_after_swap();
	}
	return device->swap_count;
}

// Lets the title draw into a smaller part of the back buffer; at the swap it is stretched to the whole picture. The scales are parts of the picture's
// width and height, 1 = all of it.
// @retail 0x3f9df0
void __stdcall D3DDevice_SetBackBufferScale(float scale_x, float scale_y)
{
	s_device *device = g_current_device;
	dword samples = device->multisample;
	scale_x = (float)MULTISAMPLE_X(samples) * scale_x;
	scale_y = (float)MULTISAMPLE_Y(samples) * scale_y;
	if (device->swap_effect != k_swap_effect_copy)      // else every swap is a copy
	{
		if (scale_x == 1.0f && scale_y == 1.0f)
		{
			if (device->back_buffer->size == device->front_buffer->size && device->back_buffer->format == device->front_buffer->format)
				device->flags &= ~k_device_swaps_by_copy;
		}
		else
		{
			device->flags |= k_device_swaps_by_copy;
			if (device->flags & k_device_stall_later)
			{
				device->flags &= ~k_device_stall_later;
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

// Draws a texture into another surface, `scale` texels for each pixel, and restores the state as far as d3d_restore_states can. As in the
// original the gaussian filter does not reach the chip: it is written into the stage's states after these were sent, and is not marked in
// g_changes, so that only d3d_draw_picture sees it, for its offset, while the chip keeps the filter for swaps (_rs_swap_filter).
// @retail 0x3f9f00
void __stdcall d3d_draw_scaled_copy(s_surface *target, s_surface *texture, float scale)
{
	s_saved_state saved;
	s_device *device = g_current_device;
	d3d_save_targets(device);
	D3DDevice_SetRenderTarget(target, 0);
	D3DDevice_SetTexture(0, texture);
	d3d_save_states(&saved);
	d3d_set_picture_states();
	float scale_x = device->buffer_scale_x;
	float scale_y = device->buffer_scale_y;
	dword filter = g_stage_states[0][_ts_minify];
	device->buffer_scale_x = scale;
	device->buffer_scale_y = scale;
	g_stage_states[0][_ts_minify] = k_filter_gaussian;
	d3d_draw_picture(device);
	device->buffer_scale_x = scale_x;
	device->buffer_scale_y = scale_y;
	g_stage_states[0][_ts_minify] = filter;
	d3d_restore_states(&saved);
	d3d_restore_targets(device);
}

// Limits a value to the range from 0 to `highest`.
__forceinline int clamp_depth(int value, int highest)
{
	if (value > highest)
		value = highest;
	return value < 0 ? 0 : value;
}

// Turns the depth `z`, from 0 to 1, into the form of the depth buffer, `depth_value`: a number of 16 or 24 bits, or a small float.
__forceinline void depth_for_buffer(const s_surface *depth, float z, dword &depth_value)
{
	switch (depth->format_code())
	{
	case k_format_d16:
	case k_format_linear_d16:
		depth_value = clamp_depth(d3d_float_to_int(z * k_highest_d16), 0xffff);
		break;
	case k_format_d24s8:
	case k_format_linear_d24s8:
		depth_value = clamp_depth(d3d_float_to_int(z * k_highest_d24), 0xffffff) << 8;
		break;
	case k_format_f16:
	case k_format_linear_f16:
		if (z == 0.0f)
			depth_value = 0;
		else
		{
			// the chip's number: 4 bits of exponent, which count from -7, and 12 bits of fraction. They are cut out of the high half of a double,
			// where 11 bits of exponent, which count from -1023, are above 20 bits of fraction
			dword wide[2];
			*(double *)wide = z * (double)k_highest_f16;
			depth_value = (wide[1] >> 8) - ((1023 - 7) << 12 & 0xffff) & 0xffff;
		}
		break;
	case k_format_f24s8:
	case k_format_linear_f24s8:
		if (z == 0.0f)
			depth_value = 0;
		else
		{
			dword wide[2];      // the same with 8 bits of exponent, which count from -127, and 16 bits of fraction
			*(double *)wide = z * 1e30;      // k_highest_f24, but as a double it would have other bits
			depth_value = (wide[1] - ((1023 - 127) << 20 & 0xfffffff) & 0xfffffff0) << 4;
		}
		break;
	default:
		NOT_REACHED;
	}
}

// Tells the chip formats and arrangement of target and depth buffer, see d3d_target_format.
__forceinline void send_surface_format(s_device *device, dword format)
{
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_SURFACE_FORMAT), format);
	device->put = push + 2;
}

// Clears one rectangle: turns its edges, which it changes, from the title's pixels into those of the target and sends the command. `flags` are
// k_clear_ bits.
__forceinline void clear_rectangle(s_device *device, long &x, long &y, long &end_x, long &end_y, dword flags, dword color, dword depth_value,
	dword stencil)
{
	x = d3d_float_to_int((float)x * device->scale_x + 0.5f);
	end_x = d3d_float_to_int((float)end_x * device->scale_x + 0.5f);
	y = d3d_float_to_int((float)y * device->scale_y + 0.5f);
	end_y = d3d_float_to_int((float)end_y * device->scale_y + 0.5f);
	push_dword *push = begin_push(device);
	push[0] = METHOD(2, NV097_SET_CLEAR_RECT_HORIZONTAL);
	push[1] = (end_x << 16) - 0x10000 | x;       // the last column and line, not the ones after them
	push[2] = (end_y << 16) - 0x10000 | y;
	push[3] = METHOD(3, NV097_SET_ZSTENCIL_CLEAR_VALUE);
	push[4] = depth_value | stencil;
	push[5] = color;
	push[6] = flags;
	device->put = push + 7;
}

// Clears the target, depth and stencil in the given rectangles, or with `count` 0 in the whole viewport. The rectangles are cut to the viewport. What
// the k_clear_ bits do not name stays. `z` goes from 0 to 1, `stencil` from 0 to 255, which is not checked.
// @retail 0x3f9fc0
void __stdcall D3DDevice_Clear(dword count, const s_rectangle *rectangles, dword flags, dword color, float z, dword stencil)
{
	s_device *device = g_current_device;
	s_surface *depth = device->depth_buffer;
	s_surface *target = device->render_target;
	dword depth_value = 0;
	dword old_format = 0;
	// the chip clears a swizzled target as if it were stored line by line
	if (g_format_properties[target->format_code()] & k_property_swizzled)
	{
		old_format = d3d_target_format(target, depth);
		dword format = old_format & ~NV097_SET_SURFACE_FORMAT_SWIZZLE | NV097_SET_SURFACE_FORMAT_PITCH;
		send_surface_format(device, format);
	}
	if (flags & k_clear_color)      // the color in the form of the target
	{
		switch (target->format_code())      // from 32 to 16 bits: the highest 5 bits of each part, of green 6 in the first format, side by side
		{
		case k_format_r5g6b5:
		case k_format_linear_r5g6b5:
			color = (((color >> 3 & 0x1f0000 | color & 0xfc00) >> 2) | color & 0xf8) >> 3;
			break;
		case k_format_x1r5g5b5:
		case k_format_linear_x1r5g5b5:
			color = (((color >> 3 & 0x1f0000 | color & 0xf800) >> 3) | color & 0xf8) >> 3;
			break;
		}
	}
	if (depth == 0)
	{
		flags &= ~(k_clear_depth | k_clear_stencil);
		if (flags == 0)
			return;      // as in the original: for a swizzled target the format that was sent above stays, and what is drawn next goes into it line by line
	}
	if (flags & k_clear_depth)
		depth_for_buffer(depth, z, depth_value);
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
	// each rectangle: cut to the viewport, turned from the title's pixels into those of the target, cleared
	do
	{
		long x = rectangles->left > left ? rectangles->left : left;
		long y = rectangles->top > top ? rectangles->top : top;
		long end_x = rectangles->right < right ? rectangles->right : right;
		long end_y = rectangles->bottom < bottom ? rectangles->bottom : bottom;
		if (x < end_x && y < end_y)
			clear_rectangle(device, x, y, end_x, end_y, flags, color, depth_value, stencil);
		rectangles++;
		count--;
	}
	while (count != 0);
	if (old_format != 0)
		send_surface_format(device, old_format);
}

// Where the parts of a pixel shader's definition are, in dwords. All but the last one are also render states, with the same number. The texture
// programs are a render state once more, with a number of its own.
enum e_definition
{
	_definition_alpha_inputs = 0,
	_definition_constants = 10,            // then the outputs for alpha and the inputs for the color: 32 dwords in all
	_definition_clip_planes = 42,
	_definition_fog_factors,               // two
	_definition_color_outputs = 45,        // then the number of the combiners
	_definition_texture_programs = 54,     // also _rs_texture_programs
	_definition_dot_mapping,
	_definition_other_inputs,              // which stage's result a later stage uses
	_definition_options = 59               // after two dwords that are not looked at
};
#define k_option_fits_programs 0x100     // the title wants the texture programs fitted to the textures

// Sets the pixel shader, null = the texture stage states make the combiners' program. The definition goes to the chip at once, but for the texture
// programs, which are sent before the next draw. The definition is also copied to the render states, unless the device is one without copies. The
// record itself is not copied: it must stay in memory as long as it is set.
// @retail 0x3fa3d0
void __stdcall D3DDevice_SetPixelShader(s_pixel_shader *shader)
{
	s_device *device = g_current_device;
	s_pixel_shader *old = device->pixel_shader;
	device->pixel_shader = shader;
	if (shader == 0)
	{
		// none: the combiners' program is made before the next draw
		g_changes |= k_changed_combiners | k_changed_texture_programs;
		if (device->final_combiner != 0)
			g_changes |= k_changed_fog;
		D3DDevice_SetRenderState_TextureFactor(g_render_states[_rs_texture_factor]);
		push_dword *push = begin_push(device);
		push = d3d_push_bump_environments(push, device);
		push_1(push, METHOD(1, NV097_SET_SHADER_OTHER_STAGE_INPUT), k_other_stage_input_before);
		device->put = push + 2;
		return;
	}
	dword final_combiner = shader->definition[_rs_final_combiner + 1] | shader->definition[_rs_final_combiner];
	if (final_combiner == 0 && device->final_combiner != 0)
		g_changes |= k_changed_fog;
	device->final_combiner = final_combiner;
	device->fits_programs = shader->definition[_definition_options] & k_option_fits_programs;
	const dword *definition = shader->definition;
	device->texture_programs = definition[_definition_texture_programs];
	g_changes |= k_changed_texture_programs;
	push_dword *push = begin_push(device);
	if (!(device->flags & k_device_no_copies))
	{
		memcpy(g_render_states, definition, k_pixel_shader_states * 4);
		g_render_states[_rs_texture_programs] = definition[_definition_texture_programs];
	}
	if (old == 0)
		push = d3d_push_bump_environments(push, device);
	// the definition is laid out like the chip's registers, so it goes there in blocks
	push[0] = METHOD(8, NV097_SET_COMBINER_ALPHA_ICW);
	memcpy((dword *)push + 1, definition + _definition_alpha_inputs, 8 * 4);
	push[9] = METHOD(32, NV097_SET_COMBINER_FACTOR0);
	memcpy((dword *)push + 10, definition + _definition_constants, 32 * 4);
	push_1(push + 42, METHOD(1, NV097_SET_SHADER_CLIP_PLANE_MODE), definition[_definition_clip_planes]);
	push[44] = METHOD(2, NV097_SET_SPECULAR_FOG_FACTOR);
	push[45] = definition[_definition_fog_factors];
	push[46] = definition[_definition_fog_factors + 1];
	push[47] = METHOD(9, NV097_SET_COMBINER_COLOR_OCW);
	memcpy((dword *)push + 48, definition + _definition_color_outputs, 9 * 4);
	push[57] = METHOD(2, NV097_SET_DOT_RGBMAPPING);
	push[58] = definition[_definition_dot_mapping];
	push[59] = definition[_definition_other_inputs];
	if (device->final_combiner != 0)
	{
		push[60] = METHOD(2, NV097_SET_COMBINER_SPECULAR_FOG_CW0);
		push[61] = definition[_rs_final_combiner];
		push[62] = definition[_rs_final_combiner + 1];
		device->put = push + 63;
	}
	else
		device->put = push + 60;
}
