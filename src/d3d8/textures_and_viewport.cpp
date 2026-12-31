// What the title sets for drawing: textures, palettes, matrices, viewport and scissors; also copying rectangles, visibility tests, tiles, the
// filters of the video encoder, and the picture that stays on the screen over a restart. At the end are d3d_answer_question, which tells a debugger
// about the device, and the states with which the library draws a picture itself. Begin with D3DDevice_SetTexture: it shows how the device keeps
// references to what the chip still uses.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"
#undef min
#undef max

struct s_report              // written by the graphics chip at the end of a visibility test
{
	dword time_low, time_high;    // nanoseconds
	dword pixels;            // that were visible
	dword status;            // k_report_open until then
};
CHECK_SIZE(s_report, 0x10);

#define k_report_open 0xffffffff
#define k_reports_in_block 256

// questions of d3d_answer_question: the kind in the highest byte, what is asked for in the others
#define k_question_kind 0xff000000
#define k_question_render_state 0x89000000      // + _rs_ number
#define k_question_stage_state 0x8a000000       // + stage * 256 + _ts_ number
#define k_question_palette 0x8b000000           // + stage
#define k_question_finish 0x87000001            // not a question: waits until the chip has done everything
#define k_question_front_buffer 0x88000001
#define k_question_back_buffer 0x88000002
#define k_question_third_buffer 0x88000003
#define k_question_depth_buffer 0x88000004
#define k_question_texture 0x88000005           // + stage
#define k_question_tile 0x88000009              // + number of the tile
#define k_question_gamma 0x88000011
#define k_question_put 0x88000012
#define k_question_render_target 0x88000013
#define k_question_field_1c1c 0x88000014

dword __stdcall d3d_first_level_size(const s_surface *surface);                                 // shaders_and_targets.cpp
push_dword *__stdcall d3d_push_program(push_dword *push, const dword *program, dword count);    // shaders_and_targets.cpp
void __stdcall d3d_kick_and_wait(s_device *device);                                             // push_buffer.cpp
void __stdcall d3d_set_stage_state(dword stage, dword state, dword value);                      // render_states.cpp

#define k_picture_header 64         // bytes in front of a picture for its s_surface, see d3d_create_picture

#define k_copy_pitch 4096           // a surface that is copied whole goes in lines of this length ..
#define k_largest_pitch 0x1fc0      // .. or in one line, if that is not longer than this

// Copies `count` rectangles from one surface to another of the same format; 0 counts as 1. Without rectangles the whole surface is copied, without
// points each rectangle goes to the place that it came from. A swizzled or compressed surface is always copied whole, in lines that have nothing to
// do with its pixels. As in the original the title's rectangles, though const, are overwritten if the surface is swizzled or compressed; and
// without points a rectangle that did not begin at 0, 0 moves the place where the whole copy goes. Such a surface of more than k_largest_pitch
// bytes goes in full lines of k_copy_pitch bytes; nothing is left over, because its size is a power of two.
// @retail 0x3f7ca0
void __stdcall d3d_copy_rectangles(s_surface *source, const s_rectangle *rectangles, dword count, s_surface *target, const s_point *points)
{
	int format = source->format_code();
	byte properties = g_format_properties[format];
	dword bytes = (properties & k_property_bits) >> 3;      // of a pixel
	dword source_pitch = d3d_surface_pitch(source);
	dword target_pitch = d3d_surface_pitch(target);
	dword whole;      // is it swizzled or compressed? `> k_format_dxt3 - 1` and not `>= k_format_dxt3` only for the compiler (docs/STEERED.md)
	if ((properties & k_property_swizzled) || format == k_format_dxt1 || format > k_format_dxt3 - 1 && format <= k_format_dxt5)
		whole = 1;
	else
		whole = 0;
	s_device *device = g_current_device;
	dword color_format = device->copy_state[0];
	if (count == 0)
		count = 1;
	dword width, height;
	// a whole surface becomes a rectangle of `height` lines of `width` pixels. If the title has not chosen a format for copies, each byte is a pixel
	if (whole)
	{
		dword size = d3d_first_level_size(source);
		if (size <= k_largest_pitch)
		{
			source_pitch = ROUND_TO_PITCH(size);
			target_pitch = source_pitch;
			width = size;
			height = 1;
		}
		else
		{
			target_pitch = k_copy_pitch;
			source_pitch = k_copy_pitch;
			width = k_copy_pitch;
			height = size / k_copy_pitch;
		}
		if (color_format == 0)
			bytes = 1;
		else
			width /= bytes;
	}
	// the format, by the bytes of a pixel
	if (color_format == 0)
	{
		switch (bytes)
		{
		case 1:
			color_format = NV062_SET_COLOR_FORMAT_LE_Y8;
			break;
		case 2:
			color_format = NV062_SET_COLOR_FORMAT_LE_R5G6B5;
			break;
		default:
			color_format = NV062_SET_COLOR_FORMAT_LE_A8R8G8B8;
			break;
		}
	}
	push_dword *push = begin_push(device);
	push_2(push, METHOD_ON(k_subchannel_surfaces, 2, NV062_SET_OFFSET_SOURCE), source->data, target->data);
	push_2(push + 3, METHOD_ON(k_subchannel_surfaces, 2, NV062_SET_COLOR_FORMAT), color_format, target_pitch << 16 | source_pitch & 0xffff);
	device->put = push + 6;
	do
	{
		// One rectangle for each pass. So `part` is 1, the arrays have one element, and the loops over them run once. `one_rectangle` and
		// `one_point` stand for what the title did not give.
		s_rectangle one_rectangle[1];
		s_point one_point[1];
		dword part = count > 1 ? 1 : count;
		count -= part;
		// what is copied, and where it goes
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
				const s_rectangle *rectangle = &from[i];
				one_point[i].x = rectangle->left;
				one_point[i].y = rectangle->top;
			}
		}
		if (whole)
		{
			for (dword i = 0; i < part; i++)
			{
				s_rectangle *rectangle = &from[i];
				rectangle->left = 0;
				rectangle->top = 0;
				rectangle->right = width;
				rectangle->bottom = height;
			}
		}
		// the command
		const s_point *at = to;
		s_device *device = g_current_device;
		for (dword i = 0; i != part; i++)
		{
			push_dword *push = begin_push(device);
			dword source_place = from[i].top << 16 | from[i].left & 0xffff;
			dword target_place = at->y << 16 | at->x & 0xffff;
			dword extent = (from[i].bottom - from[i].top) << 16 ^ (from[i].right - from[i].left) & 0xffff;
			push[0] = METHOD_ON(k_subchannel_blit, 3, NV09F_CONTROL_POINT_IN);
			push[1] = source_place;
			push[2] = target_place;
			push[3] = extent;
			device->put = push + 4;
			at++;
		}
	}
	while (count != 0);
	// both are in use until the next fence
	touch(device, source);
	touch(device, target);
}

extern const dword g_changes_of_matrices[k_matrix_count];    // what each matrix changes in g_changes

// Sets one of the ten matrices. Of a projection it also finds out w at the near and far plane (0 and 1 if the matrix gives none), and whether it
// leaves w alone.
// @retail 0x3f7ff0
void __stdcall d3d_set_matrix(dword index, const float *matrix)
{
	s_device *device = g_current_device;
	memcpy(device->matrices[index], matrix, sizeof(device->matrices[index]));
	g_changes |= g_changes_of_matrices[index];
	if (index == k_matrix_projection)
	{
		// For a point at z the matrix gives the depth z * matrix[10] + matrix[14] and w = z * matrix[11] + matrix[15]. The depth is 0 at the near
		// plane, and as large as w at the far one: that gives z for both, and with it w
		if (matrix[10] != matrix[11] && matrix[10] != 0.0f)
		{
			device->near_w = matrix[15] - matrix[14] / matrix[10] * matrix[11];
			*(float *)&device->far_w = (matrix[15] - matrix[14]) / (matrix[10] - matrix[11]) * matrix[11] + matrix[15];
		}
		else
		{
			device->near_w = 0.0f;
			*(float *)&device->far_w = 1.0f;
		}
		device->flags &= ~k_device_affine;
		device->inverse_far_w = 1.0f / *(float *)&device->far_w;
		if (matrix[3] == 0.0f && matrix[7] == 0.0f && matrix[11] == 0.0f && ((const dword *)matrix)[15] == 0x3f800000)      // 1.0f
			device->flags |= k_device_affine;
		d3d_update_projection();
		d3d_load_pass_through_program(device);
	}
}

// Sets the part of the target that is drawn to, with its right and lower edge cut to the target. With null the old viewport stays. In both cases the
// scissors are taken away and projection and viewport are sent again. As in the original a viewport that begins to the right of the target or below
// it is not noticed: its width or height, which has no sign, becomes huge.
// @retail 0x3f8100
void __stdcall D3DDevice_SetViewport(const s_viewport *viewport)
{
	s_device *device = g_current_device;
	if (viewport != 0)
	{
		const s_surface *surface;
		if (device->render_target == device->back_buffer)
			surface = device->front_buffer;
		else
			surface = device->render_target;
		// the edges, cut to the surface; then the same with the scale, cut to the target in the chip
		dword left = larger(viewport->x, 0);
		dword top = larger(viewport->y, 0);
		dword right, bottom, limit;
		limit = MIN(viewport->x + viewport->width, surface->width());
		right = limit;
		limit = MIN(viewport->y + viewport->height, surface->height());
		bottom = limit;
		{
			float wide = (float)right * device->scale_x;
			limit = device->target_width;
			dword pixels = d3d_float_to_int(wide + 0.5f);
			if (pixels > limit)
				right = d3d_float_to_int((float)limit / device->scale_x);
		}
		{
			float high = (float)bottom * device->scale_y;
			limit = device->target_height;
			dword pixels = d3d_float_to_int(high + 0.5f);
			if (pixels > limit)
				bottom = d3d_float_to_int((float)limit / device->scale_y);
		}
		device->viewport_x = left;
		device->viewport_y = top;
		device->viewport_width = right - left;
		device->viewport_height = bottom - top;
		device->viewport_near = viewport->near_z;
		device->viewport_far = viewport->far_z;
		g_changes |= k_changed_points;
	}
	D3DDevice_SetScissors(0, 0, 0);
	d3d_update_projection();
	push_dword *push = begin_push(device);
	device->put = d3d_push_viewport(device, push);
}

// Sets the texture of a stage, null = none, which switches the stage off. The chip gets the address of its pixels (`data`) and its format at once.
// The device holds a reference; the old texture is marked with the current fence and loses its reference.
// @retail 0x3f8320
void __stdcall D3DDevice_SetTexture(dword stage, s_surface *texture)
{
	s_device *device = g_current_device;
	s_resource *old = device->textures[stage];
	if (old != 0)
	{
		old->lock = device->time;
		release_internal_reference(old);
	}
	device->textures[stage] = texture;
	// no texture
	if (texture == 0)
	{
		push_dword *push = begin_push(device);
		push_1(push, METHOD(1, NV097_SET_TEXTURE_CONTROL0) + STAGE_METHODS(stage), 0);
		device->put = push + 2;
		device->texture_kinds[stage] = k_kind_none;
		g_changes |= k_changed_combiners | k_changed_texture_programs;
		return;
	}
	texture->common += k_resource_use;
	push_dword *start = begin_push(device);
	push_2(start, METHOD(2, NV097_SET_TEXTURE_OFFSET) + STAGE_METHODS(stage), texture->data, texture->format);
	push_dword *push = start + 3;
	if (texture->size != 0)      // a linear texture needs its pitch and its size, too
	{
		dword width = texture->width();
		dword height = texture->height();
		dword pitch = (((texture->size & 0xff000000) >> 24) + 1) * k_pitch_unit;      // LINEAR_PITCH, of which the compiler makes other code here
		push_1(push, METHOD(1, NV097_SET_TEXTURE_CONTROL1) + STAGE_METHODS(stage), pitch << 16);
		push_1(push + 2, METHOD(1, NV097_SET_TEXTURE_IMAGE_RECT) + STAGE_METHODS(stage), width << 16 | height);
		push += 4;
	}
	// the program of the stage hangs on the kind of the texture: flat, a volume or a cube, and whether it holds depths
	dword format = texture->format & k_kind_header_bits;
	if (device->texture_kinds[stage] != (texture->format & k_kind_header_bits))
	{
		if (format & k_kind_maybe_depth)
		{
			dword code = texture->format & k_header_format;
			format &= ~k_kind_maybe_depth;
			if (code >= k_format_d24s8 << 8 && code <= k_format_linear_f16 << 8)
				format |= k_kind_depth;
		}
		device->texture_kinds[stage] = format;
		g_changes |= k_changed_texture_programs;
		if (old == 0)
		{
			push_1(push, METHOD(1, NV097_SET_TEXTURE_CONTROL0) + STAGE_METHODS(stage), device->texture_controls[stage]);
			push += 2;
			g_changes |= k_changed_combiners;
		}
	}
	device->put = push;
}

// Sets the palette of a stage. The device holds a reference. With null the chip keeps the old address.
// @retail 0x3f84d0
void __stdcall D3DDevice_SetPalette(dword stage, s_resource *palette)
{
	s_device *device = g_current_device;
	if (device->palettes[stage] != 0)
	{
		device->palettes[stage]->lock = device->time;
		release_internal_reference(device->palettes[stage]);
	}
	device->palettes[stage] = palette;
	if (palette != 0)
	{
		palette->common += k_resource_use;
		dword size = palette->common >> 28;       // the size code, where the chip wants it
		push_dword *push = begin_push(device);
		push_1(push, METHOD(1, NV097_SET_TEXTURE_PALETTE) + STAGE_METHODS(stage), palette->data | size);
		device->put = push + 2;
	}
}

// Returns the place for the result of a visibility test and marks it as open, but not while commands are recorded. Memory is taken for
// k_reports_in_block results at a time. Returns null if there is no memory.
// @retail 0x3f8570
s_report *__stdcall d3d_find_report(dword index)
{
	s_device *device = g_current_device;
	dword block = index / k_reports_in_block;
	if (device->reports[block] == 0)
	{
		device->reports[block] = (s_report *)allocate_memory(k_reports_in_block * sizeof(s_report), _memory_report);
		if (device->reports[block] == 0)
			return 0;
	}
	s_report *report = &device->reports[block][index % k_reports_in_block];
	if (!(device->flags & k_device_recording))
		report->status = k_report_open;
	return report;
}

// Ends counting the visible pixels; the chip writes the number to result `index`. Returns E_OUTOFMEMORY if there is no memory
// for it. As in the original the number of the next fence is noted before begin_push, which may have to make room and then
// sets that very fence in front of the command. D3DDevice_GetVisibilityTestResult does not send the command on in this case,
// and a title that does nothing but ask for the result waits forever.
// @retail 0x3f85d0
HRESULT __stdcall D3DDevice_EndVisibilityTest(dword index)
{
	s_report *report = d3d_find_report(index);
	if (report == 0)
		return E_OUTOFMEMORY;
	s_device *device = g_current_device;
	report->time_low = device->time;       // until the chip writes the time there: the number of the next fence, which is to come after the command
	push_dword *push = begin_push(device);
	push_2(push, METHOD(2, NV097_SET_ZPASS_PIXEL_COUNT_ENABLE), 0, SHORT_ADDRESS(report) & k_physical_bits | k_get_report_pixel_count);
	device->put = push + 3;
	return 0;
}

// Gives the pixels that a test has counted, and the chip's time in nanoseconds. If the chip is not that far, k_error_test_not_finished is
// returned; if no fence was set since the end of the test, one is set, and the chip may read up to it. The test must have been ended before: if
// no memory was taken for this number, the function reads at an address near 0. `time` gets two dwords, the low one first; it may be null.
// @retail 0x3f8630
HRESULT __stdcall D3DDevice_GetVisibilityTestResult(dword index, dword *pixels, dword *time)
{
	s_device *device = g_current_device;
	s_report *report = &device->reports[index / k_reports_in_block][index % k_reports_in_block];
	if (report->status == k_report_open)
	{
		if (report->time_low == device->time)      // the end of the test may not have been sent yet
			d3d_set_fence(0);
		return k_error_test_not_finished;
	}
	*pixels = report->pixels;
	if (time != 0)
	{
		time[0] = report->time_low;
		time[1] = report->time_high;
	}
	return 0;
}

// Declares a piece of memory as a tile, which the chip reads and writes faster; null frees the tile.
// @retail 0x3f8690
void __stdcall d3d_set_tile(dword index, const s_tile *tile)
{
	s_device *device = g_current_device;
	if (tile != 0 && tile->memory != 0)
	{
		s_tile copy = *tile;
		if (!(copy.flags & k_tile_compressed))
		{
			copy.depth_offset = 0;
			copy.depth_start = 0;
		}
		s_tile *place = &device->tiles[index];
		*place = copy;
		device->miniport.set_tile(index, copy.memory & k_physical_bits, copy.size, copy.pitch, copy.flags, copy.depth_start, copy.depth_offset);
	}
	else
	{
		device->miniport.free_tile(index, device->tiles[index].depth_offset);
		memset(&device->tiles[index], 0, sizeof(s_tile));
	}
}

// Limits drawing to up to eight rectangles, or with `exclusive` to what is outside of them. Without rectangles the viewport is
// the limit. More than eight are not refused; they would be written past the end of the device's list.
// @retail 0x3f8760
void __stdcall D3DDevice_SetScissors(dword count, dword exclusive, const s_rectangle *rectangles)
{
	s_device *device = g_current_device;
	float scale_x = device->scale_x;
	float scale_y = device->scale_y;
	push_dword *start = begin_push(device);
	push_dword *push;
	dword x, y, width, height;
	if (count == 0)
	{
		x = d3d_float_to_int((float)device->viewport_x * scale_x + 0.5f);
		y = d3d_float_to_int((float)device->viewport_y * scale_y + 0.5f);
		width = d3d_float_to_int((float)device->viewport_width * scale_x + 0.5f);
		height = d3d_float_to_int((float)device->viewport_height * scale_y + 0.5f);
	}
	else if (count == 1 && exclusive == 0)
	{
		x = d3d_float_to_int((float)rectangles->left * scale_x + 0.5f);
		y = d3d_float_to_int((float)rectangles->top * scale_y + 0.5f);
		width = d3d_float_to_int((float)rectangles->right * scale_x + 0.5f) - x;
		height = d3d_float_to_int((float)rectangles->bottom * scale_y + 0.5f) - y;
	}
	else
		goto several;
	push_2(start, METHOD(2, NV097_SET_SURFACE_CLIP_HORIZONTAL), width << 16 | x, height << 16 | y);
	push_1(start + 3, METHOD(1, NV097_SET_WINDOW_CLIP_TYPE), 0);
	push_1(start + 5, METHOD(1, NV097_SET_WINDOW_CLIP_HORIZONTAL), device->target_width << 16);
	push_1(start + 7, METHOD(1, NV097_SET_WINDOW_CLIP_VERTICAL), device->target_height << 16);
	push = start + 9;
	goto done;
several:
	push_2(start, METHOD(2, NV097_SET_SURFACE_CLIP_HORIZONTAL), device->target_width << 16, device->target_height << 16);
	push_1(start + 3, METHOD(1, NV097_SET_WINDOW_CLIP_TYPE), exclusive);
	push = start + 5;
	for (dword i = 0; i < count; i++)
	{
		// this is rectangles[i], counted by the place in the push buffer only for the compiler: each step writes 16 bytes, which is the size of a
		// rectangle, and before the first step the place is 20 bytes after `start`
		const s_rectangle &r = (*(const s_rectangle *)((const byte *)rectangles + ((byte *)push - (byte *)start) - 20));
		float low = (float)r.left * scale_x;
		float high = (float)r.right * scale_x;
		dword last = d3d_float_to_int(high + 0.5f);
		push_1(&push[0], METHOD(1, NV097_SET_WINDOW_CLIP_HORIZONTAL) + i * 4, d3d_float_to_int(low + 0.5f) | (last - 1) << 16);
		low = (float)r.top * scale_y;
		high = (float)r.bottom * scale_y;
		last = d3d_float_to_int(high + 0.5f);
		push_1(&push[2], METHOD(1, NV097_SET_WINDOW_CLIP_VERTICAL) + i * 4, d3d_float_to_int(low + 0.5f) | (last - 1) << 16);
		push += 4;
	}
done:
	device->put = push;
	memcpy(device->scissors, rectangles, count * sizeof(s_rectangle));
	device->scissor_count = count;
	device->scissors_exclusive = exclusive;
}

// Makes a surface header with its picture after it in one piece of contiguous memory, which the caller owns. Returns null if there is not enough.
// @retail 0x3f8a50
s_surface *__stdcall d3d_create_picture(dword width, dword height, dword format)
{
	dword header_format, header_size;
	dword size = d3d_make_format(width, height, 1, 1, format, 0, 0, 0, &header_format, &header_size);
	s_surface *surface = (s_surface *)MmAllocateContiguousMemoryEx(size + k_picture_header, 0, k_highest_address, k_picture_header,
		PAGE_READWRITE | PAGE_WRITECOMBINE);
	if (surface == 0)
		return 0;
	surface->data = SHORT_ADDRESS((byte *)surface + k_picture_header) & k_physical_bits;
	surface->common = k_resource_own_picture | k_resource_allocated | k_type_surface | 1;
	surface->format = header_format;
	surface->size = header_size;
	surface->parent = 0;
	surface->lock = 0;
	return surface;
}

// Leaves the picture on the screen for the next title: copies it into memory of its own, which lives through the restart. There must be a device
// (g_current_device); returns E_FAIL if nobody holds a reference to it, or if there is no memory. A picture that was kept before is freed even then.
// @retail 0x3f8ad0
HRESULT __stdcall D3DDevice_PersistDisplay()
{
	s_device *device = g_current_device;
	void *saved = AvGetSavedDataAddress();
	if (saved != 0)
	{
		MmFreeContiguousMemory(saved);
		AvSetSavedDataAddress(0);
	}
	if (device->reference_count == 0)
		return E_FAIL;
	// the copy, when the last picture is on the screen
	s_miniport *miniport = &device->miniport;
	wait_for_flip(miniport);
	s_surface *surface = device->front_buffer;
	dword format = surface->format_code();
	dword width = surface->width();
	dword height = surface->height();
	s_surface *copy = d3d_create_picture(width, height, format);
	if (copy == 0)
		return E_FAIL;
	d3d_copy_rectangles(surface, 0, 0, copy, 0);
	d3d_wait_for_fence(g_current_device->time, k_wait_for_all);
	void *registers = miniport->registers;      // the display shows the copy from now on
	dword mode = device->miniport.display_mode;
	dword step = 0;
	format = d3d_linear_format(format);
	do
		step = AvSetDisplayMode(registers, step, mode, format, d3d_surface_pitch(copy), copy->data);
	while (step != 0);
	g_flicker_filter_known = 0;
	g_soft_display_filter_known = 0;
	miniport->set_pixel_clock();
	// its memory stays over the restart, and the kernel keeps the address for the next title
	dword size = MmQueryAllocationSize(copy);
	MmPersistContiguousMemory(copy, size, 1);
	AvSetSavedDataAddress(copy);
	return 0;
}

// Sets the strength of the flicker filter in the video encoder, if it is not set already.
// @retail 0x3f8c30
void __stdcall d3d_set_flicker_filter(dword value)
{
	set_flicker_filter(value);
}

// Switches the soft filter of the video encoder, if it is not set already.
// @retail 0x3f8c70
void __stdcall D3DDevice_SetSoftDisplayFilter(dword enable)
{
	set_soft_filter(enable);
}

struct s_gamma { byte values[k_gamma_bytes]; };
CHECK_SIZE(s_gamma, 0x300);

// Tells a debugger about the device: a render state, a texture stage state, a palette or a pointer, by number. The answer is one dword or the address,
// of a tile an s_tile, of the gamma table k_gamma_bytes bytes, of a palette the number of colors and the colors; k_question_finish has none.
// Returns E_INVALIDARG for questions that it does not know; the number of a render state is not checked.
// @retail 0x3f8d20
HRESULT __cdecl d3d_answer_question(dword question, dword *answer)
{
	s_device *device = g_current_device;
	dword kind = question & k_question_kind;
	// the questions whose three lower bytes are numbers of their own
	if (kind == k_question_render_state)
	{
		*answer = g_render_states[question & ~k_question_kind];
		return 0;
	}
	if (kind == k_question_stage_state)
	{
		dword state = question & 0xff;
		dword stage = (question >> 8) & 0xffff;
		if (stage >= k_stage_count || state >= k_ts_count)
			return E_INVALIDARG;
		*answer = g_stage_states[stage][state];
		return 0;
	}
	if (kind == k_question_palette)
	{
		dword stage = question & 0xff;
		if (stage >= k_stage_count)
			return E_INVALIDARG;
		s_resource *palette = device->palettes[stage];
		if (palette == 0)
			return E_INVALIDARG;
		int size = palette->common >> k_palette_size_shift;
		if (size > 3)      // cannot happen with two bits; the original tests it anyway
			return E_INVALIDARG;
		dword count = 1 << (k_most_colors_log - size);
		answer[0] = count;       // then the colors
		memcpy(answer + 1, FROM_SHORT_ADDRESS(const void, palette->data | k_cached_address), count * 4);
		return 0;
	}
	// all others
	switch (question)
	{
	case k_question_finish:
		d3d_kick_and_wait(device);
		return 0;
	case k_question_front_buffer:
		*(s_surface **)answer = device->front_buffer;
		return 0;
	case k_question_back_buffer:
		*(s_surface **)answer = device->back_buffer;
		return 0;
	case k_question_third_buffer:
		*(s_surface **)answer = device->third_buffer;
		return 0;
	case k_question_depth_buffer:
		*(s_surface **)answer = device->depth_buffer;
		return 0;
	case k_question_texture:
	case k_question_texture + 1:
	case k_question_texture + 2:
	case k_question_texture + 3:
		*(s_resource **)answer = device->textures[question - k_question_texture];
		return 0;
	case k_question_tile:
	case k_question_tile + 1:
	case k_question_tile + 2:
	case k_question_tile + 3:
	case k_question_tile + 4:
	case k_question_tile + 5:
	case k_question_tile + 6:
	case k_question_tile + 7:
		*(s_tile *)answer = device->tiles[question - k_question_tile];
		return 0;
	case k_question_gamma:
		*(s_gamma *)answer = *(const s_gamma *)device->miniport.gamma[device->miniport.gamma_index];
		return 0;
	case k_question_put:
		*(push_dword **)answer = device->put;
		return 0;
	case k_question_render_target:
		*(s_surface **)answer = device->render_target;
		return 0;
	case k_question_field_1c1c:
		*answer = device->field_1c1c;
		return 0;
	}
	return E_INVALIDARG;
}

extern const dword g_picture_program[k_picture_program_size];      // in the form of g_pass_through_program

// Sets the states with which the library draws a picture itself, and a small vertex program, which it writes over the first instructions in the chip.
// The callers save the title's states before with d3d_save_states and restore them with d3d_restore_states (swap_and_clear.cpp).
// @retail 0x3f8f60
void __stdcall d3d_set_picture_states()
{
	s_device *device = g_current_device;
	for (dword i = 0; i < k_picture_render_states; i++)
	{
		int state = g_picture_render_states[i].number;
		dword value = g_picture_render_states[i].value;
		if (state < k_first_marked_state && (g_current_device->flags & k_device_no_copies) || value != g_render_states[state])
			set_render_state(state, value);
	}
	for (dword i = 0; i < k_picture_stage_states; i++)
	{
		if (g_picture_stage_states[i].value != g_stage_states[0][g_picture_stage_states[i].number])
			d3d_set_stage_state(0, g_picture_stage_states[i].number, g_picture_stage_states[i].value);
	}
	// the filter that the title wants for swaps; one stage only
	D3DDevice_SetPixelShader(0);
	dword filter = g_render_states[_rs_swap_filter];
	if (filter != g_stage_states[0][_ts_minify])
	{
		g_changes |= CHANGED_TEXTURE(0);
		g_stage_states[0][_ts_minify] = filter;
	}
	if (filter != g_stage_states[0][_ts_magnify])
	{
		g_changes |= CHANGED_TEXTURE(0);
		g_stage_states[0][_ts_magnify] = filter;
	}
	if (g_stage_states[1][_ts_color_operation] != _op_disable)
	{
		g_changes |= k_changed_combiners;
		g_stage_states[1][_ts_color_operation] = _op_disable;
	}
	d3d_send_changes();
	{
		s_device *device = g_current_device;
		push_dword *push = begin_push(device);
		push_1(push, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_LOAD), 0);
		device->put = d3d_push_program(push + 2, g_picture_program, k_picture_program_size);
	}
	push_dword *push = begin_push(device);
	push_2(push, METHOD(2, NV097_SET_TRANSFORM_EXECUTION_MODE), k_execute_program, 0);
	push_1(push + 3, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_START), 0);
	device->put = push_2_floats(push + 5, METHOD(2, NV097_SET_CLIP_MIN), 0.0f, k_highest_d24);
}
