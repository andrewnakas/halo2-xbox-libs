// Direct3D: setting up and shutting down the device, its buffers, small float functions.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#undef min
#undef max

void __stdcall function_3fe4cb(s_miniport *miniport);

// spins until the graphics chip reads at the write position
__forceinline void wait_until_read(s_device *device, dword *position)
{
	s_channel *channel = device->channel;
	if ((channel->get ^ (dword)position) & 0xfffffff)
	{
		dword target = (dword)position & 0xfffffff;
		do
		{
			volatile dword count = 400;
			while (--count != 0)
				;
		}
		while ((channel->get & 0xfffffff) != target);
	}
}

void __stdcall function_3fc530(s_device *device)
{
	if (device->put != 0)
	{
		function_3fa970(data_407488->time, 2);
		*device->put = ((dword)device->push_start & 0xfffffff) + 1;
		device->put = device->push_start;
		function_3fac30(device);
		wait_until_read(device, device->push_start);
	}
	s_miniport *miniport = &device->miniport;
	while (((volatile dword *)miniport)[(miniport->flip_count & 1) * 3 + 0x5d] != 0)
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
		function_3fe4cb(miniport);
	}
	memset(data_408458, 0, sizeof(data_408458));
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
		XMemFreeDefault(device->depth_memory, 0xa1800000);
		device->depth_memory = 0;
	}
	if (device->buffer_memory != 0)
	{
		clear_tile(0);
		XMemFreeDefault(device->buffer_memory, 0xa1800000);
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
		if (separate)
			count = 1;
		dword total = round_to_pages(count * size, pitch);
		void *memory = XMemAllocDefault(total, 0xbe800000);
		if (memory == 0)
			return 0x8007000e;
		device->buffer_memory = memory;
		dword address = (dword)memory;
		for (dword i = 0; i < count; i++)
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
			size = function_3fde00(width, height, 1, 1, color_format, 0, 0, 0, &surface_format, &surface_size);
			memory = XMemAllocDefault(size * extra, 0xbe800000);
			if (memory == 0)
				return 0x8007000e;
			device->extra_memory = memory;
			address = (dword)memory;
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
			memory = XMemAllocDefault(total, 0xbe800000);
			if (memory == 0)
				return 0x8007000e;
			device->depth_memory = memory;
			device->field_1a20 = &device->depth_header;
			make_surface(&device->depth_header, (dword)memory, surface_format, surface_size);
			if (full_width != 1920)
			{
				s_tile tile;
				memset(&tile, 0, sizeof(tile));
				tile.flags = 0x80000001;
				tile.memory = (dword)memory;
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

// one through the square root
float __stdcall function_3fcf80(float value)
{
	int half = (int)(0xbe800000 - *(dword *)&value) >> 1;
	float guess = *(float *)&half;
	guess = guess * (data_475d44 - data_475d40 * value * (guess * guess));
	dword bits = *(dword *)&guess & 0x7fffffff;
	guess = *(float *)&bits;
	return guess * (3.0f - guess * guess * value) * 0.5f;
}
