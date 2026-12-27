// Direct3D: setting up and shutting down the device, its buffers, small float functions.
// @flags /O2 /Ob1 /Gz
#include "d3d8_miniport.h"


__forceinline void pause()
{
	volatile dword count = 400;
	while (--count != 0)
		;
}

// spins until the graphics chip reads at the write position
#define WAIT_UNTIL_READ(device, position) \
{ \
	s_channel *channel = (device)->channel; \
	dword get = channel->get; \
	if (((dword)(position) ^ get) & 0xfffffff) \
	{ \
		dword wanted = (dword)(position) & 0xfffffff; \
		do \
		{ \
			pause(); \
			get = channel->get & 0xfffffff; \
		} \
		while (get != wanted); \
	} \
}

__forceinline void create_object(s_miniport *miniport, dword handle, dword instance, dword kind, dword mode)
{
	s_registers *registers = miniport->registers;
	REGISTER(registers, (instance + 0x70000) * 16) = kind;
	REGISTER(registers, 0x700004 + instance * 16) = mode;
	REGISTER(registers, 0x700008 + instance * 16) = 0;
	REGISTER(registers, 0x70000c + instance * 16) = 0;
	dword channel = miniport->channel_number;
	dword entry = miniport->field_130 + handle * 8;
	registers = miniport->registers;
	REGISTER(registers, entry) = handle;
	REGISTER(registers, entry + 4) = channel << 24 | instance & 0xffff | 0x80010000;
}

__forceinline void create_next_object(s_miniport *miniport, dword handle, dword kind, dword mode)
{
	dword instance = miniport->next_instance++;
	create_object(miniport, handle, instance, kind, mode);
}

__forceinline void create_context(s_miniport *miniport, dword handle)
{
	dword instance = miniport->next_instance;
	miniport->next_instance = instance + 0x33;
	miniport->contexts[miniport->channel_number] = instance;
	miniport->function_402898();
	create_object(miniport, handle, instance, 0x97, 0xa00);
}

struct s_debug_data
{
	dword *flip_count;
	dword *swap_count;
	s_surface *front_buffer;
	s_miniport *miniport;
	dword field_10;
	volatile dword *command;
	dword *arguments;
	void *question;
	dword signature;
};

__forceinline dword current_processor()
{
	__asm mov eax, fs:[20h]
}

__forceinline s_debug_data *debug_data()
{
	dword data = *(dword *)(current_processor() + 0x250);
	return data != 0 ? *(s_debug_data **)(data + 0x20) : 0;
}

extern dword data_408630, data_40863c;

HRESULT __cdecl function_3f8d20(dword question, dword *answer);
void __stdcall function_3f7060(dword handle);
void __stdcall function_3f8c30(dword value);
void __stdcall function_3fb910();
void __stdcall function_3fba30();
HRESULT __stdcall function_3fa5e0(s_device *device);

__forceinline int channel_busy()
{
	s_registers *registers = data_407488->registers;
	dword a = registers->field_3240;
	dword b = registers->field_3244;
	if (a != b)
		return 1;
	dword c = registers->field_400700;
	return c != 0;
}

HRESULT __stdcall function_3fbc10(s_device *device, const s_parameters *parameters)
{
	device->notifiers = XMemAllocDefault(0x60, 0xac800000);
	if (device->notifiers == 0)
		return 0x8007000e;
	device->gpu_time = (dword *)device->notifiers;
	device->field_2490 = (dword *)device->notifiers + 8;
	device->field_248c = device->field_2490 + 8;
	memset(device->field_2490, 0, 0x40);
	HRESULT hr = function_3fa5e0(device);
	if (FAILED(hr))
		return hr;
	data_407490 |= 0xff7f7f;
	device->depth_pitch = 0x40;
	device->miniport.function_3fe005();
	s_channel *channel;
	s_graphics_object object_9, object_10, object_6, object_11, object_12, object_4, object_5, object_7, object_3, object_2, object_8;
	device->miniport.function_3fe374(3, 0x3d, 0, 0x7ffafff, &object_3);
	device->miniport.function_3fe374(5, 2, 0, 0x7ffafff, &object_5);
	device->miniport.function_3fe374(4, 3, 0, 0x7ffafff, &object_4);
	device->miniport.function_3fe374(9, 0x3d, 0, 0x7ffafff, &object_9);
	device->field_247c = object_9.instance;
	device->miniport.function_3fe374(10, 0x3d, 0, 0x7ffafff, &object_10);
	device->field_2480 = object_10.instance;
	device->miniport.function_3fe374(11, 0x3d, 0, 0x7ffafff, &object_11);
	device->field_2484 = object_11.instance;
	device->miniport.function_3fe374(2, 3, (dword)device->field_2490, 0x1f, &object_2);
	device->miniport.function_3fe374(7, 0x3d, (dword)device->field_248c, 0x1f, &object_7);
	device->miniport.function_3fe374(12, 0x3d, 0x80000000, 0x10000000, &object_12);
	device->miniport.function_3fe374(8, 0x3d, (dword)device->gpu_time, 0x20, &object_8);
	device->miniport.function_3fe374(6, 2, 0, 0x7ffafff, &object_6);
	device->miniport.function_3fe43d(&object_6, &channel);
	device->miniport.function_3fe49b(&object_6);
	device->miniport.function_3fe49b(&object_12);
	device->miniport.function_3fe49b(&object_2);
	device->miniport.function_3fe49b(&object_7);
	device->miniport.function_3fe49b(&object_4);
	device->miniport.function_3fe49b(&object_5);
	device->miniport.function_3fe49b(&object_3);
	device->miniport.function_3fe49b(&object_9);
	device->miniport.function_3fe49b(&object_10);
	device->miniport.function_3fe49b(&object_11);
	device->miniport.function_3fe49b(&object_8);
	dword instance = device->miniport.next_instance;
	device->miniport.next_instance = instance + 0x33;
	device->miniport.contexts[device->miniport.channel_number] = instance;
	device->miniport.function_402898();
	create_object(&device->miniport, 13, instance, 0x97, 0xa00);
	create_next_object(&device->miniport, 14, 0x1000039, 0);
	create_next_object(&device->miniport, 16, 0x9f, 0);
	create_next_object(&device->miniport, 17, 0x62, 0);
	create_next_object(&device->miniport, 18, 0x44, 0x201);
	create_next_object(&device->miniport, 19, 0x57, 0xb00);
	create_next_object(&device->miniport, 20, 0x43, 0);
	create_next_object(&device->miniport, 21, 0x12, 0);
	create_next_object(&device->miniport, 22, 0x72, 0);
	create_next_object(&device->miniport, 24, 0x19, 0);
	create_next_object(&device->miniport, 25, 0x30, 0);
	s_registers *registers = device->miniport.registers;
	device->registers = registers;
	device->channel = channel;
	data_407498[166] = (dword)registers;
	*(volatile dword *)0x80000000 = ((dword)device->push_start & 0xfffffff) + 1;
	__asm wbinvd
	function_3fac30(device);
	WAIT_UNTIL_READ(device, *(push_dword *volatile *)&device->put)
	*(volatile dword *)0x80000000 = 0xdeadbeef;
	function_3fb910();
	hr = function_3fc930(parameters, device);
	if (FAILED(hr))
		return hr;
	hr = device->miniport.function_3ff6b1(parameters->width, parameters->height, parameters->refresh, parameters->flags, parameters->format,
		function_3f7600(device->front_buffer));
	if (FAILED(hr))
		return hr;
	function_3fa680(0);
	while (channel_busy())
		;
	device->vertex_shader = &data_408340;
	function_3f7060(4);
	function_3f7060(2);
	memset(&data_408518, 0, 0x118);
	data_408518.flags = 0x10;
	function_3f7870(device->back_buffer, device->field_1a20);
	function_3fba30();
	function_3f9fc0(0, 0, 3, 0, 1.0f, 0);
	s_debug_data *debug = debug_data();
	if (debug != 0)
	{
		debug->flip_count = &device->miniport.flip_count;
		debug->swap_count = &device->field_2478;
		debug->front_buffer = device->front_buffer;
		debug->miniport = &device->miniport;
		debug->command = &device->field_8d4;
		debug->arguments = (dword *)device->unknown_8dc;
		debug->question = (void *)function_3f8d20;
		debug->signature = 0xabcdef00;
	}
	function_3f8c30(5);
	s_device *current = data_407488;
	if (data_40863c == 0 || data_408630 != 0)
	{
		AvSendTVEncoderOption(current->miniport.registers, 0xe, 0, 0);
		data_40863c = 1;
		data_408630 = 0;
	}
	return 0;
}

void s_device::function_3fc530()
{
	s_device *device = this;
	if (device->put != 0)
	{
		function_3fa970(data_407488->time, 2);
		*device->put = ((dword)device->push_start & 0xfffffff) + 1;
		device->put = device->push_start;
		function_3fac30(device);
		WAIT_UNTIL_READ(device, *(push_dword *volatile *)&device->push_start)
	}
	s_miniport *miniport = &device->miniport;
	dword index = miniport->flip_count & 1;
	while (miniport->flips[index].pending != 0)
		;
	function_3fc720(device);
	if (device->push_start != 0)
		XMemFreeDefault(device->push_start, 0xa1800000);
	if (device->segments != 0)
		function_0122c0(device->segments, 0x24800000);
	if (device->field_7a0 != 0)
		release_internal_reference(device->field_7a0);
	for (dword i = 0; i < 4; i++)
	{
		if (device->textures[i] != 0)
			release_internal_reference(device->textures[i]);
		if (device->palettes[i] != 0)
			release_internal_reference(device->palettes[i]);
	}
	for (dword i = 0; i < 16; i++)
	{
		if (data_408458[i].buffer != 0)
			release_internal_reference(data_408458[i].buffer);
	}
	for (dword i = 0; i < 64; i++)
	{
		if (device->reports[i] != 0)
			XMemFreeDefault(device->reports[i], 0xa1800000);
	}
	if (device->notifiers != 0)
		XMemFreeDefault(device->notifiers, 0xa1800000);
	if (device->field_7a4 != 0)
		XMemFreeDefault(device->field_7a4, 0x24800000);
	if (miniport->registers != 0)
	{
		((dword *)miniport->registers)[0x50] = 0;
		miniport->function_3fe4cb();
	}
	memset(data_408458, 0, sizeof(data_408458));
}

// the loop of one pass keeps the address in a value of its own
__forceinline void free_tiled_memory(void *memory)
{
	for (int i = 0; i < 1; i++)
		XMemFreeDefault(memory, 0xa1800000);
}

void __stdcall function_3fc720(s_device *device)
{
	if (AvGetSavedDataAddress() == 0)
		AvSendTVEncoderOption(device->miniport.registers, 9, 1, 0);
	if (device->render_target != 0)
	{
		touch(device, device->render_target);
		function_3fb5a0(device->render_target);
		device->render_target = 0;
	}
	if (device->depth_buffer != 0)
	{
		touch(device, device->depth_buffer);
		function_3fb5a0(device->depth_buffer);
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
	if (device->field_1a20 != 0)
	{
		release_reference(device->field_1a20);
		device->field_1a20 = 0;
	}
	if (device->depth_memory != 0)
	{
		clear_tile(1);
		free_tiled_memory(device->depth_memory);
		device->depth_memory = 0;
	}
	if (device->buffer_memory != 0)
	{
		clear_tile(0);
		free_tiled_memory(device->buffer_memory);
		device->buffer_memory = 0;
	}
	if (device->extra_memory != 0)
	{
		XMemFreeDefault(device->extra_memory, 0xa1800000);
		device->extra_memory = 0;
	}
}

__forceinline void make_surface(s_surface *surface, dword address, dword format, dword size)
{
	surface->common = 0x1050001;
	surface->data = address & 0xfffffff;
	surface->format = format;
	surface->size = size;
	surface->parent = 0;
	surface->lock = 0;
}

__forceinline dword round_to_pages(dword size, dword pitch)
{
	size = (size + pitch - 1) / pitch * pitch;
	while (size & 0x3fff)
		size += pitch;
	return size;
}

HRESULT __stdcall function_3fc930(const s_parameters *parameters, s_device *device)
{
	dword extra = parameters->buffer_count < 1 ? 1 : parameters->buffer_count;
	dword color_format = function_3fd780(parameters->format);
	dword depth_format = function_3fd780(parameters->depth_format);
	dword width = parameters->width;
	dword height = parameters->height;
	data_407498[127] = parameters->interval;
	device->field_1970 = parameters->swap_effect;
	dword count = extra + 1;
	device->buffer_count = count;
	device->flags &= ~0x4000;
	dword separate = 0;
	if ((parameters->multisample & 0x3000) || parameters->swap_effect == 3)
	{
		separate = 1;
		device->flags |= 0x4000;
	}
	dword samples = parameters->multisample;
	if (samples == 0)
		samples = 0x11;
	dword samples_x = (samples >> 4) & 0xf;
	dword samples_y = samples & 0xf;
	device->field_196c = samples;
	device->field_96c = (float)samples_x;
	device->field_970 = (float)samples_y;
	dword mode = 0;
	if (samples & 0x1000)
	{
		mode = 2;
		if ((byte)samples == 0x21)
			mode = 1;
	}
	dword filter = 2;
	if (samples & 0x100)
		filter = 4;
	else if (samples & 0x200)
		filter = 5;
	data_407700 = mode;
	data_407498[126] = filter;
	if (parameters->buffers[0] != 0)
	{
		for (dword i = 0; i < count; i++)
		{
			device->buffer_headers[i] = *parameters->buffers[i];
			(&device->back_buffer)[i] = &device->buffer_headers[i];
		}
		if (parameters->depth != 0)
		{
			device->depth_header = *parameters->depth;
			device->field_1a20 = &device->depth_header;
		}
	}
	else
	{
		dword format = color_format;
		dword surface_format, surface_size;
		switch (parameters->multisample & 0xf0000)
		{
		case 0x10000:
			format = 0x1c;
			break;
		case 0x20000:
			format = 0x11;
			break;
		case 0x30000:
			format = 0x1e;
			break;
		case 0x40000:
			format = 0x12;
			break;
		}
		dword full_width = width * samples_x;
		dword full_height = height * samples_y;
		dword pitch = function_3fd820(format, full_width);
		dword size = function_3fde00(full_width, full_height, 1, 1, format, pitch, 0, 0, &surface_format, &surface_size);
		dword pictures = separate ? 1 : count;
		dword total = round_to_pages(pictures * size, pitch);
		dword address = (dword)XMemAllocDefault(total, 0xbe800000);
		if (address == 0)
			return 0x8007000e;
		device->buffer_memory = (void *)address;
		for (dword i = 0; i < pictures; i++)
		{
			(&device->back_buffer)[i] = &device->buffer_headers[i];
			make_surface(&device->buffer_headers[i], address, surface_format, surface_size);
			address += size;
		}
		if (full_width != 1920)
		{
			s_tile tile;
			memset(&tile, 0, sizeof(tile));
			tile.memory = (dword)device->buffer_memory;
			tile.size = total;
			tile.pitch = function_3f7600(device->back_buffer);
			function_3f8690(0, &tile);
		}
		if (separate)
		{
			address = function_3fde00(width, height, 1, 1, color_format, 0, 0, 0, &surface_format, &surface_size);
			size = address;
			address = (dword)XMemAllocDefault(address * extra, 0xbe800000);
			if (address == 0)
				return 0x8007000e;
			device->extra_memory = (void *)address;
			for (dword i = 1; i <= extra; i++)
			{
				(&device->back_buffer)[i] = &device->buffer_headers[i];
				make_surface(&device->buffer_headers[i], address, surface_format, surface_size);
				address += size;
			}
		}
		if (parameters->has_depth != 0)
		{
			pitch = function_3fd820(depth_format, full_width);
			size = function_3fde00(full_width, full_height, 1, 1, depth_format, pitch, 0, 0, &surface_format, &surface_size);
			total = round_to_pages(size, pitch);
			address = (dword)XMemAllocDefault(total, 0xbe800000);
			if (address == 0)
				return 0x8007000e;
			device->depth_memory = (void *)address;
			device->field_1a20 = &device->depth_header;
			make_surface(&device->depth_header, address, surface_format, surface_size);
			if (full_width != 1920)
			{
				s_tile tile;
				memset(&tile, 0, sizeof(tile));
				tile.flags = 0x80000001;
				tile.memory = address;
				tile.size = total;
				tile.pitch = function_3f7600(device->field_1a20);
				if ((data_403a50[depth_format] & 0x3c) == 0x20)
					tile.flags = 0x84000001;
				function_3f8690(1, &tile);
			}
		}
	}
	for (dword i = 0; i < device->buffer_count; i++)
		add_reference((&device->back_buffer)[i]);
	if (device->field_1a20 != 0)
		add_reference(device->field_1a20);
	push_dword *push = begin_push(device);
	push_3(push, 0xc0120, 0, 1, device->buffer_count);
	device->put = push + 4;
	return 0;
}

// @asm 0x3fcf00
__declspec(naked) int __stdcall function_3fcf00(float value)
{
	__asm
	{
		cvttss2si eax, [esp + 4]
		ret 4
	}
}

// e to the power of `value`
// @asm 0x3fcf10
__declspec(naked) float __stdcall function_3fcf10(float value)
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

// natural logarithm
// @asm 0x3fcf70
__declspec(naked) float __stdcall function_3fcf70(float value)
{
	__asm
	{
		fldln2
		fld dword ptr [esp + 4]
		fyl2x
		ret 4
	}
}

extern float data_475d40, data_475d44;     // 0.47, 1.47

// one through the square root. The first step is hand-written: `mov eax, 0xbe800000; sub eax, [value]` and `mov; and; mov` on one stack slot
// are not what this compiler makes of C at /O2 (it loads the value first and masks in memory), and the products are paired with an fxch
// @asm 0x3fcf80
float __stdcall function_3fcf80(float value)
{
	float guess;
	__asm
	{
		mov eax, 0be800000h
		sub eax, value
		sar eax, 1
		mov guess, eax
		fld data_475d40
		fmul value
		fld guess
		fld st(0)
		fmul st(0), st(1)
		fld data_475d44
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
