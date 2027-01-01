// Setting up the device and shutting it down, and its buffers: begin with d3d_open_device and d3d_create_buffers.
// @flags /O2 /Ob1 /Gz
#include "d3d8_miniport.h"
#include "console_records.h"
#include "layout_checks.h"

// Spends a short time by counting down from 400.
__forceinline void pause()
{
	volatile dword count = 400;
	while (--count != 0)
		;
}

// Returns true if the graphics chip reads the push buffer at `place` now.
__forceinline bool chip_reads_at(s_device *device, push_dword *place)
{
	dword get = device->channel->get;
	return (get & k_physical_bits) == (SHORT_ADDRESS(place) & k_physical_bits);
}

// Makes an object of a kind (NV.. class) in instance memory and enters it into the table of handles. `mode` is the object's second dword, whose
// meaning for most kinds is not known. The place in the table is the handle itself: for a handle below 32 on channel 0, as all are here, the
// calculation in s_miniport::register_object comes to the same.
__forceinline void create_object(s_miniport *miniport, dword handle, dword instance, dword kind, dword mode)
{
	s_registers *registers = miniport->registers;
	WRITE(registers, (instance + (NV_PRAMIN >> 4)) << 4, kind);
	WRITE(registers, NV_PRAMIN + 4 + (instance << 4), mode);
	WRITE(registers, NV_PRAMIN + 8 + (instance << 4), 0);
	WRITE(registers, NV_PRAMIN + 12 + (instance << 4), 0);
	dword channel = miniport->channel_number;
	dword entry = miniport->handle_table + handle * k_handle_entry_size;
	registers = miniport->registers;
	WRITE(registers, entry, handle);
	WRITE(registers, entry + 4, channel << 24 | instance & 0xffff | k_handle_valid | k_engine_graphics << 16);
}

// Makes an object at the next free place in instance memory, see create_object.
__forceinline void create_next_object(s_miniport *miniport, dword handle, dword kind, dword mode)
{
	dword instance = miniport->next_instance++;
	create_object(miniport, handle, instance, kind, mode);
}

// Makes the object for drawing in instance memory, and writes the first state of the channel, for which open_channel has taken the room.
__forceinline void create_context(s_miniport *miniport, dword handle)
{
	dword instance = miniport->next_instance;
	miniport->next_instance = instance + INSTANCE(k_kelvin_object_size);
	miniport->contexts[miniport->channel_number] = instance;
	miniport->fill_graphics_context();
	create_object(miniport, handle, instance, NV097_KELVIN_PRIMITIVE, 0xa00);
}

// Makes the objects that say what kind of work a command asks for: drawing, copying, and what the copies need. d3d_bind_objects gives the first
// five of them their subchannels.
__forceinline void create_working_objects(s_miniport *miniport)
{
	create_context(miniport, _object_3d);
	create_next_object(miniport, _object_memory_copy, 0x1000000 | NV039_MEMORY_TO_MEMORY_FORMAT, 0);      // what the added bit says is not known
	create_next_object(miniport, _object_blit, NV09F_IMAGE_BLIT, 0);
	create_next_object(miniport, _object_surfaces, NV062_CONTEXT_SURFACES_2D, 0);
	create_next_object(miniport, _object_pattern, NV044_CONTEXT_PATTERN, 0x201);
	create_next_object(miniport, _object_color_key, NV057_CONTEXT_COLOR_KEY, 0xb00);
	create_next_object(miniport, _object_operation, NV043_CONTEXT_ROP, 0);
	create_next_object(miniport, _object_blend, NV012_CONTEXT_BETA, 0);
	create_next_object(miniport, _object_blend_4, NV072_CONTEXT_BETA4, 0);
	create_next_object(miniport, _object_clip, NV019_CONTEXT_CLIP_RECTANGLE, 0);
	create_next_object(miniport, _object_null, NV01_NULL, 0);
}

struct s_debug_data          // what a debugger wants to know about the device; it makes the record, the library fills it in
{
	dword *flip_count;
	dword *swap_count;
	s_surface *front_buffer;
	s_miniport *miniport;
	dword unknown_10;            // the library does not fill it in
	volatile dword *command;     // `tool_command` of the device
	dword *arguments;            // `tool_data`
	void *question;              // d3d_answer_question
	dword signature;             // 0xabcdef00: the library has filled in the record
};
CHECK_SIZE(s_debug_data, 0x24);

// Returns the record that a debugger has left for the library, or null.
__forceinline s_debug_data *debug_data()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	return monitor != 0 ? (s_debug_data *)monitor->graphics_data : 0;
}

HRESULT __cdecl d3d_answer_question(dword question, dword *answer);    // textures_and_viewport.cpp
void __stdcall d3d_set_vertex_shader(dword handle);                    // shaders_and_targets.cpp
void __stdcall d3d_set_flicker_filter(dword value);                    // textures_and_viewport.cpp
void __stdcall d3d_bind_objects();                                     // push_buffer.cpp
void __stdcall d3d_set_first_states();                                 // push_buffer.cpp
HRESULT __stdcall d3d_create_push_buffer(s_device *device);            // push_buffer.cpp

// Lets the chip begin to read the push buffer. It begins at address 0; so a jump to the push buffer is written there, and taken away again when the
// chip has got through it.
__forceinline void start_reading(s_device *device)
{
	*FROM_SHORT_ADDRESS(volatile dword, k_cached_address) = JUMP(SHORT_ADDRESS(device->push_start));
	__asm wbinvd
	d3d_kick(device);
	while (!chip_reads_at(device, device->put))
		pause();
	*FROM_SHORT_ADDRESS(volatile dword, k_cached_address) = 0xdeadbeef;      // this value is easy to recognize
}

// Gives a debugger the addresses of what it wants to know, if it has left a record for them.
__forceinline void tell_debugger(s_device *device, s_miniport *miniport)
{
	s_debug_data *debug = debug_data();
	if (debug != 0)
	{
		debug->flip_count = &device->miniport.flip_count;
		debug->swap_count = &device->swap_count;
		debug->front_buffer = device->front_buffer;
		debug->miniport = miniport;
		debug->command = &device->tool_command;
		debug->arguments = (dword *)&device->tool_data;
		debug->question = (void *)d3d_answer_question;
		debug->signature = 0xabcdef00;
	}
}

extern s_registers *g_chip_registers;      // nothing reads it

#define k_notifier_size 32       // bytes

// Starts the device: notifiers and push buffer, the driver with its objects for the chip, buffers, video mode, first states; then clears depth
// and stencil. Returns 0 or an error code; the caller cleans up after a failure (s_device::close). As in the original the result of
// s_miniport::start is not looked at: if the driver could not be started, the chip is used all the same. And if the push buffer gets its memory
// but the list of its segments does not, `put` is set while the chip has not been started: close then waits for a fence through registers that
// are not there.
// @retail 0x3fbc10
HRESULT __stdcall d3d_open_device(s_device *device, const s_parameters *parameters)
{
	device->notifiers = allocate_memory(3 * k_notifier_size, _memory_notifier);      // one for the fences, one for errors, one for copies
	if (device->notifiers == 0)
		return E_OUTOFMEMORY;
	device->gpu_time = (dword *)device->notifiers;
	device->notifier = (dword *)device->notifiers + k_notifier_size / 4;
	device->copy_notifier = device->notifier + k_notifier_size / 4;
	memset(device->notifier, 0, 2 * k_notifier_size);
	HRESULT hr = d3d_create_push_buffer(device);
	if (FAILED(hr))
		return hr;
	// the driver: memory that the chip may use, the channel, and the objects for the subchannels
	g_changes |= k_changed_all;
	device->depth_pitch = k_pitch_unit;      // the smallest one, until there is a depth buffer
	s_miniport *miniport = &device->miniport;
	miniport->start();
	s_channel *channel;
	s_graphics_object color, depth, push_buffer, copy_target, reports, memory_write, memory_read, copy_notifier, memory, notifier, fence;
	miniport->create_memory_object(_object_memory, NV_DMA_IN_MEMORY, 0, k_last_of_memory, &memory);
	miniport->create_memory_object(_object_memory_read, NV_DMA_FROM_MEMORY, 0, k_last_of_memory, &memory_read);
	miniport->create_memory_object(_object_memory_write, NV_DMA_TO_MEMORY, 0, k_last_of_memory, &memory_write);
	miniport->create_memory_object(_object_color, NV_DMA_IN_MEMORY, 0, k_last_of_memory, &color);
	device->color_instance = color.instance;
	miniport->create_memory_object(_object_depth, NV_DMA_IN_MEMORY, 0, k_last_of_memory, &depth);
	device->depth_instance = depth.instance;
	miniport->create_memory_object(_object_copy_target, NV_DMA_IN_MEMORY, 0, k_last_of_memory, &copy_target);
	device->copy_instance = copy_target.instance;
	miniport->create_memory_object(_object_notifier, NV_DMA_TO_MEMORY, SHORT_ADDRESS(device->notifier), k_notifier_size - 1, &notifier);
	miniport->create_memory_object(_object_copy_notifier, NV_DMA_IN_MEMORY, SHORT_ADDRESS(device->copy_notifier), k_notifier_size - 1, &copy_notifier);
	// as in the original these two reach one byte further than their memory, because the last number is the size - 1
	miniport->create_memory_object(_object_reports, NV_DMA_IN_MEMORY, k_cached_address, k_physical_bits + 1, &reports);
	miniport->create_memory_object(_object_fence, NV_DMA_IN_MEMORY, SHORT_ADDRESS(device->gpu_time), k_notifier_size, &fence);
	miniport->create_memory_object(_object_push_buffer, NV_DMA_FROM_MEMORY, 0, k_last_of_memory, &push_buffer);
	miniport->open_channel(&push_buffer, &channel);
	miniport->register_object(&push_buffer);
	miniport->register_object(&reports);
	miniport->register_object(&notifier);
	miniport->register_object(&copy_notifier);
	miniport->register_object(&memory_write);
	miniport->register_object(&memory_read);
	miniport->register_object(&memory);
	miniport->register_object(&color);
	miniport->register_object(&depth);
	miniport->register_object(&copy_target);
	miniport->register_object(&fence);
	create_working_objects(miniport);
	// let the chip read
	device->registers = miniport->registers;
	device->channel = channel;
	g_chip_registers = device->registers;
	start_reading(device);
	// buffers, video mode, first states
	d3d_bind_objects();
	hr = d3d_create_buffers(parameters, device);
	if (FAILED(hr))
		return hr;
	hr = miniport->choose_video_mode(parameters->width, parameters->height, parameters->refresh, parameters->flags, parameters->format,
		d3d_surface_pitch(device->front_buffer));
	if (FAILED(hr))
		return hr;
	d3d_set_fence(0);
	while (channel_busy())
		;
	device->vertex_shader = &g_format_shader;
	d3d_set_vertex_shader(k_vertex_transformed);      // another one first, so that the next call sends everything
	d3d_set_vertex_shader(k_vertex_plain);
	memset(&g_direct_shader, 0, sizeof(g_direct_shader));
	g_direct_shader.flags = k_shader_program;
	D3DDevice_SetRenderTarget(device->back_buffer, device->own_depth_buffer);
	d3d_set_first_states();
	D3DDevice_Clear(0, 0, k_clear_depth | k_clear_stencil, 0, 1.0f, 0);
	tell_debugger(device, miniport);
	// the filters of the video encoder
	d3d_set_flicker_filter(5);
	set_soft_filter(0);
	return 0;
}

// Waits until the chip has done all its work, frees everything that belongs to the device and stops the chip. Also cleans up after a start that
// failed half way, except in the cases that d3d_open_device and d3d_create_buffers tell of. As in the original the buffers of streams that were set
// directly (d3d_set_direct_streams) are not given back: the title has to go back to the usual sources first.
// @retail 0x3fc530
void s_device::close()
{
	s_device *device = this;
	if (device->put != 0)
	{
		d3d_wait_for_fence(g_current_device->time, k_wait_for_all);
		*device->put = JUMP(SHORT_ADDRESS(device->push_start));      // so that the chip is at the start, not somewhere in memory that is given back
		device->put = device->push_start;
		d3d_kick(device);
		while (!chip_reads_at(device, device->push_start))
			pause();
	}
	// the buffers, the push buffer, what the title has set, and the rest of the memory
	s_miniport *miniport = &device->miniport;
	wait_for_flip(miniport);
	d3d_free_buffers(device);
	if (device->push_start != 0)
		free_memory(device->push_start, _memory_push_buffer);
	if (device->segments != 0)
		XMemFree(device->segments, k_header_memory_freed);
	if (device->indices != 0)
		release_internal_reference(device->indices);
	for (dword i = 0; i < k_stage_count; i++)
	{
		if (device->textures[i] != 0)
			release_internal_reference(device->textures[i]);
		if (device->palettes[i] != 0)
			release_internal_reference(device->palettes[i]);
	}
	for (dword i = 0; i < k_stream_count; i++)
	{
		if (g_stream_sources[i].buffer != 0)
			release_internal_reference(g_stream_sources[i].buffer);
	}
	for (dword i = 0; i < sizeof(device->reports) / sizeof(device->reports[0]); i++)
	{
		if (device->reports[i] != 0)
			free_memory(device->reports[i], _memory_report);
	}
	if (device->notifiers != 0)
		free_memory(device->notifiers, _memory_notifier);
	if (device->unused_header_memory != 0)
		free_memory(device->unused_header_memory, _memory_header);
	// at last the chip
	if (miniport->registers != 0)
	{
		((dword *)miniport->registers)[NV_PMC_INTR_EN_0 / 4] = 0;
		miniport->stop();
	}
	memset(g_stream_sources, 0, sizeof(g_stream_sources));
}

// Gives back the render target, the depth buffer, the buffers of the device and the memory that the library has taken for them. The memory goes
// even if the title still has references to the buffers. Blanks the screen first, unless a picture is kept for the next title.
// @retail 0x3fc720
void __stdcall d3d_free_buffers(s_device *device)
{
	if (AvGetSavedDataAddress() == 0)
		AvSendTVEncoderOption(device->miniport.registers, k_encoder_blank, 1, 0);
	// what the device draws into, then its buffers
	if (device->render_target != 0)
	{
		touch(device, device->render_target);
		d3d_release_internal(device->render_target);
		device->render_target = 0;
	}
	if (device->depth_buffer != 0)
	{
		touch(device, device->depth_buffer);
		d3d_release_internal(device->depth_buffer);
		device->depth_buffer = 0;
	}
	for (dword i = 0; i < device->color_buffer_count; i++)
	{
		s_surface **buffer = &(&device->back_buffer)[i];
		if (*buffer != 0)
		{
			release_reference(*buffer);
			*buffer = 0;
		}
	}
	if (device->own_depth_buffer != 0)
	{
		release_reference(device->own_depth_buffer);
		device->own_depth_buffer = 0;
	}
	// their memory, with the tiles
	if (device->depth_memory != 0)
	{
		forget_tile(k_tile_depth);
		free_memory(device->depth_memory, _memory_buffer);
		device->depth_memory = 0;
	}
	if (device->buffer_memory != 0)
	{
		forget_tile(k_tile_color);
		free_memory(device->buffer_memory, _memory_buffer);
		device->buffer_memory = 0;
	}
	if (device->extra_memory != 0)
	{
		free_memory(device->extra_memory, _memory_buffer);
		device->extra_memory = 0;
	}
}

// Fills in the header of a surface whose picture is at this address.
__forceinline void make_surface(s_surface *surface, dword address, dword format, dword size)
{
	surface->common = k_resource_allocated | k_type_surface | 1;
	surface->data = address & k_physical_bits;
	surface->format = format;
	surface->size = size;
	surface->parent = 0;
	surface->lock = 0;
}

// Makes buffer `i` of the device, whose picture is at this address.
__forceinline void make_buffer(s_device *device, dword i, dword address, dword format, dword size)
{
	(&device->back_buffer)[i] = &device->buffer_headers[i];
	make_surface(&device->buffer_headers[i], address, format, size);
}

// Returns the next larger size (or `size` itself) that is a whole number of lines and of 16 KB, as a tile must be. All in bytes.
__forceinline dword round_to_tile_size(dword size, dword pitch)
{
	size = (size + pitch - 1) / pitch * pitch;
	while (size & 16 * 1024 - 1)
		size += pitch;
	return size;
}

// Uses the buffers that the title brings: copies their headers. All `count` buffers must be there; the depth buffer may be missing.
__forceinline void take_buffers_of_title(s_device *device, const s_parameters *parameters, dword count)
{
	for (dword i = 0; i < count; i++)
	{
		device->buffer_headers[i] = *parameters->buffers[i];
		(&device->back_buffer)[i] = &device->buffer_headers[i];
	}
	if (parameters->depth != 0)
	{
		device->depth_header = *parameters->depth;
		device->own_depth_buffer = &device->depth_header;
	}
}

// Sets how the samples of a pixel are arranged, and the filter with which a swap makes one pixel out of them: `samples` has k_multisample_ bits.
__forceinline void choose_sampling(dword samples)
{
	dword mode = k_samples_one;
	if (samples & k_multisample_by_chip)
	{
		mode = k_samples_four;
		if ((byte)samples == 0x21)      // two side by side
			mode = k_samples_two;
	}
	dword filter = k_filter_linear;
	if (samples & k_multisample_quincunx)
		filter = k_filter_quincunx;
	else if (samples & k_multisample_gaussian)
		filter = k_filter_gaussian;
	g_render_states[_rs_multisample_mode] = mode;
	g_render_states[_rs_swap_filter] = filter;
}

// Returns the format of the back buffer: `format`, that of the picture, unless the title wants another one for it (k_multisample_format).
__forceinline dword back_buffer_format(dword multisample, dword format)
{
	switch (multisample & k_multisample_format)
	{
	case k_multisample_format_x1r5g5b5:
		format = k_format_linear_x1r5g5b5;
		break;
	case k_multisample_format_r5g6b5:
		format = k_format_linear_r5g6b5;
		break;
	case k_multisample_format_x8r8g8b8:
		format = k_format_linear_x8r8g8b8;
		break;
	case k_multisample_format_a8r8g8b8:
		format = k_format_linear_a8r8g8b8;
		break;
	}
	return format;
}

#define k_width_without_tiles 1920      // see below

// Makes the buffers that the parameters ask for, back buffers, front buffer and depth buffer, with their tiles; or uses those that the title
// brings, of which it copies only the headers. The title must bring all of the back buffers and the front buffer then; the depth buffer may be
// missing. Returns 0, or E_OUTOFMEMORY if memory is missing; what was made until then stays for d3d_free_buffers. As in the original that goes
// wrong if there is memory for the back buffer but not for the rest: each buffer has only the one reference it was made with then, because a
// second one, for the title, is added at the end. So d3d_free_buffers gives up the last one and passes their headers, which are part of the
// device, to XMemFree. There may be two back buffers at most, which is not checked.
// @retail 0x3fc930
HRESULT __stdcall d3d_create_buffers(const s_parameters *parameters, s_device *device)
{
	// how many buffers: the back buffers and the front buffer. If every swap is a copy, only the first is drawn into, and the others are pictures to
	// be shown
	dword back_buffer_count = parameters->back_buffer_count < 1 ? 1 : parameters->back_buffer_count;
	dword color_format = d3d_linear_format(parameters->format);
	dword depth_format = d3d_linear_format(parameters->depth_format);
	dword width = parameters->width;
	dword height = parameters->height;
	g_render_states[_rs_interval] = parameters->interval;
	device->swap_effect = parameters->swap_effect;
	dword buffer_count = back_buffer_count + 1;
	device->color_buffer_count = buffer_count;
	device->flags &= ~k_device_swaps_by_copy;
	dword separate_pictures = 0;
	if ((parameters->multisample & (k_multisample_by_chip | k_multisample_scaled)) || parameters->swap_effect == k_swap_effect_copy)
	{
		separate_pictures = 1;
		device->flags |= k_device_swaps_by_copy;
	}
	// how many samples a pixel has, and how a swap makes one pixel out of them
	dword samples = parameters->multisample;
	if (samples == 0)
		samples = k_multisample_none;
	dword samples_x = MULTISAMPLE_X(samples);
	dword samples_y = MULTISAMPLE_Y(samples);
	device->multisample = samples;
	device->buffer_scale_x = (float)samples_x;
	device->buffer_scale_y = (float)samples_y;
	choose_sampling(samples);
	if (parameters->buffers[0] != 0)
		take_buffers_of_title(device, parameters, buffer_count);
	else
	{
		dword format = back_buffer_format(parameters->multisample, color_format);
		dword surface_format, surface_size;
		// the back buffer, which has all samples of a pixel; without copies the other buffers are like it and lie in the same memory
		dword full_width = width * samples_x;
		dword full_height = height * samples_y;
		dword pitch = d3d_tile_pitch(format, full_width);
		dword size = d3d_make_format(full_width, full_height, 1, 1, format, pitch, 0, 0, &surface_format, &surface_size);
		dword drawn_count = separate_pictures ? 1 : buffer_count;
		dword total = round_to_tile_size(drawn_count * size, pitch);
		dword address = SHORT_ADDRESS(allocate_memory(total, _memory_buffer));
		if (address == 0)
			return E_OUTOFMEMORY;
		device->buffer_memory = FROM_SHORT_ADDRESS(void, address);
		for (dword i = 0; i < drawn_count; i++)
		{
			make_buffer(device, i, address, surface_format, surface_size);
			address += size;
		}
		if (full_width != k_width_without_tiles)      // as in the original buffers of just this width, 1920, get no tiles; the reason is not known
		{
			s_tile tile;
			memset(&tile, 0, sizeof(tile));
			tile.memory = SHORT_ADDRESS(device->buffer_memory);
			tile.size = total;
			tile.pitch = d3d_surface_pitch(device->back_buffer);
			d3d_set_tile(k_tile_color, &tile);
		}
		if (separate_pictures)      // the pictures to be shown, in the size of the display
		{
			size = d3d_make_format(width, height, 1, 1, color_format, 0, 0, 0, &surface_format, &surface_size);
			address = SHORT_ADDRESS(allocate_memory(size * back_buffer_count, _memory_buffer));
			if (address == 0)
				return E_OUTOFMEMORY;
			device->extra_memory = FROM_SHORT_ADDRESS(void, address);
			for (dword i = 1; i <= back_buffer_count; i++)
			{
				make_buffer(device, i, address, surface_format, surface_size);
				address += size;
			}
		}
		if (parameters->has_depth != 0)      // the depth buffer, with a place for every sample
		{
			pitch = d3d_tile_pitch(depth_format, full_width);
			size = d3d_make_format(full_width, full_height, 1, 1, depth_format, pitch, 0, 0, &surface_format, &surface_size);
			total = round_to_tile_size(size, pitch);
			address = SHORT_ADDRESS(allocate_memory(total, _memory_buffer));
			if (address == 0)
				return E_OUTOFMEMORY;
			device->depth_memory = FROM_SHORT_ADDRESS(void, address);
			device->own_depth_buffer = &device->depth_header;
			make_surface(&device->depth_header, address, surface_format, surface_size);
			if (full_width != k_width_without_tiles)
			{
				s_tile tile;
				memset(&tile, 0, sizeof(tile));
				tile.flags = k_tile_compressed | k_tile_second_bank;
				tile.memory = address;
				tile.size = total;
				tile.pitch = d3d_surface_pitch(device->own_depth_buffer);
				if ((g_format_properties[depth_format] & k_property_bits) == 32)
					tile.flags = k_tile_compressed | k_tile_32_bits | k_tile_second_bank;
				d3d_set_tile(k_tile_depth, &tile);
			}
		}
	}
	// one reference of the title for each: d3d_free_buffers gives it back
	for (dword i = 0; i < device->color_buffer_count; i++)
		add_reference((&device->back_buffer)[i]);
	if (device->own_depth_buffer != 0)
		add_reference(device->own_depth_buffer);
	// the numbers of the picture that is shown and of the one that is drawn, and how many there are: for NV097_FLIP_STALL
	push_dword *push = begin_push(device);
	push_3(push, METHOD(3, NV097_SET_FLIP_READ), 0, 1, device->color_buffer_count);
	device->put = push + 4;
	return 0;
}
