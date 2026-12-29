// Setting up the device and shutting it down, and its buffers: begin with d3d_open_device and d3d_create_buffers. At the end stand four small
// functions for floats in assembly.
// @flags /O2 /Ob1 /Gz
#include "d3d8_miniport.h"
#include "layout_checks.h"

// Spends a short time by counting down from 400.
__forceinline void pause()
{
	volatile dword count = 400;
	while (--count != 0)
		;
}

// Waits until the graphics chip reads at `position`. A macro: its one caller gives a volatile expression for `position`, which must be read twice.
#define WAIT_UNTIL_READ(device, position) \
{ \
	s_channel *channel = (device)->channel; \
	dword get = channel->get; \
	if (((dword)(position) ^ get) & k_physical_bits) \
	{ \
		dword wanted = (dword)(position) & k_physical_bits; \
		do \
		{ \
			pause(); \
			get = channel->get & k_physical_bits; \
		} \
		while (get != wanted); \
	} \
}

// Makes an object of a kind (NV.. class) in instance memory and enters it into the table of handles. `mode` is the object's second dword, whose
// meaning for most kinds is not known. The place in the table is the handle itself: for a handle below 32 on channel 0, as all are here, the
// calculation in s_miniport::register_object comes to the same.
__forceinline void create_object(s_miniport *miniport, dword handle, dword instance, dword kind, dword mode)
{
	s_registers *registers = miniport->registers;
	REGISTER(registers, (instance + (NV_PRAMIN >> 4)) << 4) = kind;
	REGISTER(registers, NV_PRAMIN + 4 + (instance << 4)) = mode;
	REGISTER(registers, NV_PRAMIN + 8 + (instance << 4)) = 0;
	REGISTER(registers, NV_PRAMIN + 12 + (instance << 4)) = 0;
	dword channel = miniport->channel_number;
	dword entry = miniport->handle_table + handle * 8;
	registers = miniport->registers;
	REGISTER(registers, entry) = handle;
	REGISTER(registers, entry + 4) = channel << 24 | instance & 0xffff | k_handle_valid | k_engine_graphics << 16;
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

struct s_debug_data          // what a debugger wants to know about the device; it makes the record, the library fills it in
{
	dword *flip_count;
	dword *swap_count;
	s_surface *front_buffer;
	s_miniport *miniport;
	dword unknown_10;
	volatile dword *command;     // `tool_command` of the device
	dword *arguments;            // `tool_data`
	void *question;              // d3d_answer_question
	dword signature;             // 0xabcdef00: the library has filled in the record
};
CHECK_SIZE(s_debug_data, 0x24);

// Returns the address of the kernel's record of the processor.
__forceinline dword current_processor()
{
	__asm mov eax, fs:[20h]
}

// Returns the record that a debugger has left for the library, or null.
__forceinline s_debug_data *debug_data()
{
	// the kernel's pointer to data of the debugger, which exists only on development consoles
	dword data = *(dword *)(current_processor() + 0x250);
	return data != 0 ? *(s_debug_data **)(data + 0x20) : 0;
}

extern dword g_soft_display_filter, g_soft_display_filter_known;

HRESULT __cdecl d3d_answer_question(dword question, dword *answer);
void __stdcall d3d_set_vertex_shader(dword handle);
void __stdcall d3d_set_flicker_filter(dword value);
void __stdcall d3d_bind_objects();
void __stdcall d3d_set_first_states();
HRESULT __stdcall d3d_create_push_buffer(s_device *device);

// Returns where the chip reads in the push buffer.
__forceinline dword gpu_get(s_channel *channel)
{
	dword get = channel->get;
	return get;
}

extern s_registers *g_chip_registers;

#define k_notifier_size 32       // bytes

// Starts the device: notifiers and push buffer, the driver with its objects for the chip, buffers, video mode, first states;
// then clears depth and stencil. Returns 0 or an error code; the caller cleans up after a failure (s_device::close).
// As in the original: whether the driver could be started is not looked at. And if the push buffer gets its memory but the list of its segments
// does not, `put` is set while the chip has not been started: close then waits for a fence through registers that are not there.
// @retail 0x3fbc10
HRESULT __stdcall d3d_open_device(s_device *device, const s_parameters *parameters)
{
	device->notifiers = XMemAllocDefault(3 * k_notifier_size, k_notifier_memory);      // one for the fences, one for errors, one for copies
	if (device->notifiers == 0)
		return k_error_no_memory;
	device->gpu_time = (dword *)device->notifiers;
	device->notifier = (dword *)device->notifiers + k_notifier_size / 4;
	device->copy_notifier = device->notifier + k_notifier_size / 4;
	memset(device->notifier, 0, 2 * k_notifier_size);
	HRESULT hr = d3d_create_push_buffer(device);
	if (FAILED(hr))
		return hr;
	// the driver: memory that the chip may use, the channel, and the objects for the subchannels
	g_changes |= k_changed_all;
	device->depth_pitch = 64;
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
	miniport->create_memory_object(_object_notifier, NV_DMA_TO_MEMORY, (dword)device->notifier, k_notifier_size - 1, &notifier);
	miniport->create_memory_object(_object_copy_notifier, NV_DMA_IN_MEMORY, (dword)device->copy_notifier, k_notifier_size - 1, &copy_notifier);
	// these two are one byte larger than their memory, as in the original: the last number is the size - 1
	miniport->create_memory_object(_object_reports, NV_DMA_IN_MEMORY, k_cached_address, 0x10000000, &reports);
	miniport->create_memory_object(_object_fence, NV_DMA_IN_MEMORY, (dword)device->gpu_time, k_notifier_size, &fence);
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
	// let the chip read
	device->registers = miniport->registers;
	device->channel = channel;
	g_chip_registers = device->registers;
	*(volatile dword *)k_cached_address = JUMP(device->push_start);      // the chip begins to read at address 0: from there it jumps to the push buffer
	__asm wbinvd
	d3d_kick(device);
	while ((gpu_get(device->channel) & k_physical_bits) != ((dword)device->put & k_physical_bits))
		pause();
	*(volatile dword *)k_cached_address = 0xdeadbeef;      // the jump has done its work; this value is easy to recognize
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
	// a record for the debugger; then the filters of the video encoder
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
	d3d_set_flicker_filter(5);
	s_device *current = g_current_device;
	if (g_soft_display_filter_known == 0 || g_soft_display_filter != 0)
	{
		AvSendTVEncoderOption(current->miniport.registers, k_encoder_soft_filter, 0, 0);
		g_soft_display_filter_known = 1;
		g_soft_display_filter = 0;
	}
	return 0;
}

// Waits until the chip has done all its work, frees everything that belongs to the device and stops the chip. Also cleans up after a start that
// failed half way, except in the one case that d3d_open_device tells of.
// @retail 0x3fc530
void s_device::close()
{
	s_device *device = this;
	if (device->put != 0)
	{
		d3d_wait_for_fence(g_current_device->time, k_wait_for_all);
		*device->put = JUMP(device->push_start);      // so that the chip stands at the start, not somewhere in memory that is given back
		device->put = device->push_start;
		d3d_kick(device);
		WAIT_UNTIL_READ(device, *(push_dword *volatile *)&device->push_start)
	}
	s_miniport *miniport = &device->miniport;
	wait_for_flip(miniport);
	d3d_free_buffers(device);
	if (device->push_start != 0)
		XMemFreeDefault(device->push_start, k_physical_memory_freed);
	if (device->segments != 0)
		XMemFree(device->segments, k_header_memory_freed);
	if (device->indices != 0)
		release_internal_reference(device->indices);
	for (dword i = 0; i < 4; i++)
	{
		if (device->textures[i] != 0)
			release_internal_reference(device->textures[i]);
		if (device->palettes[i] != 0)
			release_internal_reference(device->palettes[i]);
	}
	for (dword i = 0; i < 16; i++)
	{
		if (g_stream_sources[i].buffer != 0)
			release_internal_reference(g_stream_sources[i].buffer);
	}
	for (dword i = 0; i < sizeof(device->reports) / 4; i++)
	{
		if (device->reports[i] != 0)
			XMemFreeDefault(device->reports[i], k_physical_memory_freed);
	}
	if (device->notifiers != 0)
		XMemFreeDefault(device->notifiers, k_physical_memory_freed);
	if (device->field_7a4 != 0)
		XMemFreeDefault(device->field_7a4, k_header_memory_freed);
	if (miniport->registers != 0)
	{
		((dword *)miniport->registers)[NV_PMC_INTR_EN_0 / 4] = 0;
		miniport->stop();
	}
	memset(g_stream_sources, 0, sizeof(g_stream_sources));
}

// Frees the memory of a tile. The loop of one pass is there only for the compiler: it keeps the address in a value of its own.
__forceinline void free_tiled_memory(void *memory)
{
	for (int i = 0; i < 1; i++)
		XMemFreeDefault(memory, k_physical_memory_freed);
}

// Gives back the render target, the depth buffer, the buffers of the device and their memory. The memory goes even if the title still has
// references to the buffers. Blanks the screen first, unless a picture is kept for the next title.
// @retail 0x3fc720
void __stdcall d3d_free_buffers(s_device *device)
{
	if (AvGetSavedDataAddress() == 0)
		AvSendTVEncoderOption(device->miniport.registers, k_encoder_blank, 1, 0);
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
	for (dword i = 0; i < device->buffer_count; i++)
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
	if (device->depth_memory != 0)
	{
		forget_tile(k_tile_depth);
		free_tiled_memory(device->depth_memory);
		device->depth_memory = 0;
	}
	if (device->buffer_memory != 0)
	{
		forget_tile(k_tile_color);
		free_tiled_memory(device->buffer_memory);
		device->buffer_memory = 0;
	}
	if (device->extra_memory != 0)
	{
		XMemFreeDefault(device->extra_memory, k_physical_memory_freed);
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

// Returns the next larger size (or `size` itself) that is a whole number of lines and of 16 KB, as a tile must be. All in bytes.
__forceinline dword round_to_tile_size(dword size, dword pitch)
{
	size = (size + pitch - 1) / pitch * pitch;
	while (size & 16 * 1024 - 1)
		size += pitch;
	return size;
}

// Makes the buffers that the parameters ask for, back buffers, front buffer and depth buffer, with their tiles; or takes over those that the title
// brings, of which it copies only the headers. The title must bring all of the back buffers and the front buffer then; the depth buffer may be
// missing. Returns 0, or E_OUTOFMEMORY if memory is missing; what was made until then stays for d3d_free_buffers. There may be two back buffers at
// most, which is not checked.
// @retail 0x3fc930
HRESULT __stdcall d3d_create_buffers(const s_parameters *parameters, s_device *device)
{
	// how many buffers: `extra` back buffers and the front buffer. If every swap is a copy, only the first is drawn into, and the others are pictures
	// to be shown
	dword extra = parameters->buffer_count < 1 ? 1 : parameters->buffer_count;
	dword color_format = d3d_linear_format(parameters->format);
	dword depth_format = d3d_linear_format(parameters->depth_format);
	dword width = parameters->width;
	dword height = parameters->height;
	g_render_states[_rs_interval] = parameters->interval;
	device->swap_effect = parameters->swap_effect;
	dword count = extra + 1;
	device->buffer_count = count;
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
	if (parameters->buffers[0] != 0)      // the title's own buffers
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
	else
	{
		dword format = color_format;
		dword surface_format, surface_size;
		switch (parameters->multisample & k_multisample_format)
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
		// the back buffer, which has all samples of a pixel; without copies the other buffers are like it and lie in the same memory
		dword full_width = width * samples_x;
		dword full_height = height * samples_y;
		dword pitch = d3d_tile_pitch(format, full_width);
		dword size = d3d_make_format(full_width, full_height, 1, 1, format, pitch, 0, 0, &surface_format, &surface_size);
		dword pictures = separate_pictures ? 1 : count;
		dword total = round_to_tile_size(pictures * size, pitch);
		dword address = (dword)XMemAllocDefault(total, k_buffer_memory);
		if (address == 0)
			return k_error_no_memory;
		device->buffer_memory = (void *)address;
		for (dword i = 0; i < pictures; i++)
		{
			(&device->back_buffer)[i] = &device->buffer_headers[i];
			make_surface(&device->buffer_headers[i], address, surface_format, surface_size);
			address += size;
		}
		if (full_width != 1920)      // as in the original: such wide buffers get no tile, the depth buffer neither; the reason is not known
		{
			s_tile tile;
			memset(&tile, 0, sizeof(tile));
			tile.memory = (dword)device->buffer_memory;
			tile.size = total;
			tile.pitch = d3d_surface_pitch(device->back_buffer);
			d3d_set_tile(k_tile_color, &tile);
		}
		if (separate_pictures)      // the pictures to be shown, in the size of the display
		{
			// `address` holds the size at first, only for the compiler
			address = d3d_make_format(width, height, 1, 1, color_format, 0, 0, 0, &surface_format, &surface_size);
			size = address;
			address = (dword)XMemAllocDefault(address * extra, k_buffer_memory);
			if (address == 0)
				return k_error_no_memory;
			device->extra_memory = (void *)address;
			for (dword i = 1; i <= extra; i++)
			{
				(&device->back_buffer)[i] = &device->buffer_headers[i];
				make_surface(&device->buffer_headers[i], address, surface_format, surface_size);
				address += size;
			}
		}
		if (parameters->has_depth != 0)      // the depth buffer, with a place for every sample
		{
			pitch = d3d_tile_pitch(depth_format, full_width);
			size = d3d_make_format(full_width, full_height, 1, 1, depth_format, pitch, 0, 0, &surface_format, &surface_size);
			total = round_to_tile_size(size, pitch);
			address = (dword)XMemAllocDefault(total, k_buffer_memory);
			if (address == 0)
				return k_error_no_memory;
			device->depth_memory = (void *)address;
			device->own_depth_buffer = &device->depth_header;
			make_surface(&device->depth_header, address, surface_format, surface_size);
			if (full_width != 1920)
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
	for (dword i = 0; i < device->buffer_count; i++)
		add_reference((&device->back_buffer)[i]);
	if (device->own_depth_buffer != 0)
		add_reference(device->own_depth_buffer);
	// the numbers of the picture that is shown and of the one that is drawn, and how many there are: for NV097_FLIP_STALL
	push_dword *push = begin_push(device);
	push_3(push, METHOD(3, NV097_SET_FLIP_READ), 0, 1, device->buffer_count);
	device->put = push + 4;
	return 0;
}

// Converts to an integer and cuts the fraction off.
// @asm 0x3fcf00
// @retail 0x3fcf00
ASSEMBLY int __stdcall d3d_float_to_int(float value)
{
	__asm
	{
		cvttss2si eax, [esp + 4]
		ret 4
	}
}

// Returns e to the power of `value`: 2 to the power of value * log2(e), in two steps for the whole part and the fraction. The sign in `ch` is always
// 0.
// @asm 0x3fcf10
// @retail 0x3fcf10
ASSEMBLY float __stdcall d3d_exponential(float value)
{
	__asm
	{
		push ebp
		mov ebp, esp
		sub esp, 8
		fld dword ptr [ebp + 8]
		xor ch, ch
		fldl2e
		fmulp st(1), st
		fld st
		frndint
		ftst
		fstsw word ptr [ebp - 8]
		wait
		fxch
		fsub st, st(1)
		ftst
		fstsw word ptr [ebp - 4]
		fabs
		f2xm1
		fld1
		faddp st(1), st
		test word ptr [ebp - 3], 1
		je positive
		fld1
		fdivrp st(1), st
positive:
		test word ptr [ebp - 7], 40h
		jne whole
		fscale
whole:
		or ch, ch
		je done
		fchs
done:
		fxch
		fstp st
		mov esp, ebp
		pop ebp
		ret 4
	}
}

// Returns the natural logarithm.
// @asm 0x3fcf70
// @retail 0x3fcf70
ASSEMBLY float __stdcall d3d_logarithm(float value)
{
	__asm
	{
		fldln2
		fld dword ptr [esp + 4]
		fyl2x
		ret 4
	}
}

extern float g_root_guess_a, g_root_guess_b;     // 0.47, 1.47

// Returns about 1 / sqrt(value): a guess from the bits of the number, then two steps that make it better. The first one, guess * (1.47 - 0.47 * value
// * guess * guess), is assembly because the compiler puts the same in C into another order.
// @asm 0x3fcf80
// @retail 0x3fcf80
float __stdcall d3d_inverse_square_root(float value)
{
	float guess;
	__asm
	{
		mov eax, 0be800000h
		sub eax, value
		sar eax, 1
		mov guess, eax
		fld g_root_guess_a
		fmul value
		fld guess
		fld st(0)
		fmul st(0), st(1)
		fld g_root_guess_b
		fxch st(3)
		fmulp st(1), st(0)
		fsubp st(2), st(0)
		fmulp st(1), st(0)
		fstp guess
		mov eax, guess
		and eax, 7fffffffh
		mov guess, eax
	}
	return guess * (3.0f - guess * guess * value) * 0.5f;
}
