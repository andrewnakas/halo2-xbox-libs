// Direct3D runtime: public functions that retail holds only in line in the game's functions, so they have no address of their own. They matter to
// the link with the game (tools/gamelink.py): their bodies give the library's inner functions the callers and the register conventions of retail.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

struct s_locked { dword pitch; void *bits; };
struct s_locked_box { dword row_pitch, slice_pitch; void *bits; };
struct s_box { dword left, top, right, bottom, front, back; };
struct s_description;

extern dword data_408338;            // base of the indices of the next draw
extern dword data_408630;
extern dword data_408638;
extern dword data_40863c;
extern dword data_408640;
extern const dword data_404050[4];   // bytes of a palette of each size

extern "C" __declspec(dllimport) void __stdcall AvSendTVEncoderOption(void *registers, dword option, dword value, dword *result);

void __stdcall function_3fc530(s_device *device);
s_surface *__stdcall function_3fb7a0(dword data, s_resource *parent, dword format, dword size);
void __stdcall function_3fdb20(const s_surface *surface, dword level, s_description *description);
void __stdcall function_3fdbc0(const s_surface *surface, dword face, dword level, dword *out_data, dword *out_pitch, dword *out_bytes, dword *out_format, dword *out_size);
void __stdcall function_3f7440(dword handle, dword count, const s_stream *streams);
void __stdcall function_401030(s_device *device, dword base);
void __stdcall function_400fa0();

extern "C"
{

void __stdcall Direct3D_SetPushBufferSize(dword size, dword segment)
{
	data_40864c = size;
	data_408648 = segment;
}

__forceinline dword __stdcall D3DDevice_Release()
{
	s_device *device = data_407488;
	dword count = device->field_938;
	if (count == 1)
	{
		function_3fc530(device);
		memset(device, 0, sizeof(*device));
		data_407488 = 0;
		return 0;
	}
	device->field_938 = --count;
	return count;
}

void __stdcall D3DDevice_KickPushBuffer()
{
	function_3fac30(data_407488);
}

dword __stdcall D3DDevice_IsBusy()
{
	s_registers *registers = data_407488->registers;
	dword get = registers->field_3240;
	if (get != registers->field_3244)
		return 1;
	return registers->field_400700 != 0;
}

void __stdcall D3DDevice_SetIndices(s_resource *indices, dword base)
{
	s_device *device = data_407488;
	data_408338 = indices != 0 ? indices->data : 0;
	if (indices != 0)
		indices->common += 0x80000;
	s_resource *old = device->field_7a0;
	if (old != 0)
		release_internal_reference(old);
	device->field_7a0 = indices;
	device->field_1c = base;
}

void __stdcall D3DDevice_SetPixelShaderProgram(const dword *definition)
{
	s_device *device = data_407488;
	if (definition != 0)
	{
		s_pixel_shader *shader = (s_pixel_shader *)((byte *)device + 0x924);
		shader->field_0 = 1;
		shader->field_4 = 0;
		shader->definition = definition;
		function_3fa3d0(shader);
	}
	else
		function_3fa3d0(0);
}

void __stdcall D3DDevice_SetRenderStateNotInline(int state, dword value)
{
	set_render_state(state, value);
}

void __stdcall D3DDevice_SetVertexShaderInputDirect(const s_shader::s_slot *slots, dword count, const s_stream *streams)
{
	if (slots != 0)
	{
		memcpy(data_408518.slots, slots, sizeof(data_408518.slots));
		function_3f7440((dword)&data_408518 | 1, count, streams);
	}
	else
		function_3f7440(0, count, streams);
}

void __stdcall D3DDevice_SetDepthClipPlanes(float near_z, float far_z, dword flags)
{
	s_device *device = data_407488;
	if (flags & 1)
	{
		device->field_1c10 = near_z;
		device->field_1c14 = far_z;
		*(dword *)&device->field_1c18 |= 2;
	}
	else
		*(dword *)&device->field_1c18 &= ~2;
	push_dword *push = begin_push(device);
	device->put = function_3f6190(device, push);
}

void __stdcall D3DDevice_InsertCallback(dword type, void (__cdecl *callback)(dword), dword context)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_2(push, 0x81d8c, (dword)callback, context);
	if (type == 1)
	{
		push_1(push + 3, 0x40110, 0);
		push_1(push + 5, 0x40100, 7);
		device->put = push + 7;
	}
	else
		device->put = push + 3;
}

__forceinline void __stdcall D3DDevice_SetFlickerFilter(dword value)
{
	if (data_408640 == 0 || data_408638 != value)
	{
		AvSendTVEncoderOption(data_407488->miniport.registers, 0xb, value, 0);
		data_408640 = 1;
		data_408638 = value;
	}
}

__forceinline void __stdcall D3DDevice_SetGammaRamp(dword flags, const byte *ramp)
{
	s_device *device = data_407488;
	s_miniport *miniport = &device->miniport;
	dword next = device->field_2478 & 1;
	if (memcmp(miniport->gamma[device->miniport.gamma_index], ramp, 0x300))
	{
		byte *gamma = miniport->gamma[next];
		memcpy(gamma, ramp, 0x300);
		miniport->gamma_index = next;
		miniport->function_3ff5c6(gamma);
	}
}

__forceinline HRESULT __stdcall D3DDevice_GetDepthStencilSurface(s_surface **result)
{
	s_surface *surface = data_407488->depth_buffer;
	if (surface == 0)
	{
		*result = 0;
		return 0x88760866;
	}
	function_3fb600(surface);
	*result = surface;
	return 0;
}

__forceinline void __stdcall D3DDevice_GetBackBuffer(int index, dword type, s_surface **result)
{
	s_surface *surface = index == -1 ? data_407488->front_buffer : data_407488->back_buffer;
	function_3fb600(surface);
	*result = surface;
}

__forceinline s_surface *__stdcall D3DDevice_GetBackBuffer2(int index)
{
	s_surface *surface = index == -1 ? data_407488->front_buffer : data_407488->back_buffer;
	function_3fb600(surface);
	return surface;
}

__forceinline s_resource *__stdcall D3DDevice_CreatePalette2(dword size)
{
	s_resource *palette = (s_resource *)XMemAllocDefault(sizeof(s_resource), 0x64800000);
	if (palette == 0)
		return 0;
	dword bytes = data_404050[size];
	void *memory = XMemAllocDefault(bytes, 0xb6800000);
	if (memory == 0)
	{
		XMemFreeDefault(palette, 0x24800000);
		return 0;
	}
	palette->common = size << 30 | 0x1030001;
	palette->data = (dword)memory & 0xfffffff;
	return palette;
}

__forceinline s_surface *__stdcall D3DDevice_CreateTexture2(dword width, dword height, dword depth, dword levels, dword usage, dword format, dword type)
{
	dword format_bits, size;
	dword bytes = function_3fde00(width, height, depth, levels, format, 0, type == 5, type == 4, &format_bits, &size);
	if (usage & 0x10000)
		format_bits &= ~8;
	s_surface *texture = (s_surface *)XMemAllocDefault(0x14, 0x64800000);
	if (texture == 0)
		return 0;
	void *memory = XMemAllocDefault(bytes, 0xb7800000);
	if (memory == 0)
	{
		XMemFreeDefault(texture, 0x24800000);
		return 0;
	}
	texture->common = 0x1040001;
	texture->data = (dword)memory & 0xfffffff;
	texture->format = format_bits;
	texture->size = size;
	texture->lock = 0;
	return texture;
}

void __stdcall D3DResource_BlockUntilNotBusy(s_resource *resource)
{
	function_3fad50(resource);
}

__forceinline void __stdcall D3DSurface_GetDesc(s_surface *surface, s_description *description)
{
	function_3fdb20(surface, 0, description);
}

__forceinline void lock_level(s_surface *surface, dword face, dword level, s_locked *locked, dword flags)
{
	if (!(flags & 0x20))
		D3DResource_BlockUntilNotBusy(surface);
	dword pitch, bytes, format, size;
	dword bits;
	function_3fdbc0(surface, face, level, &bits, &pitch, &bytes, &format, &size);
	if (flags & 0x40)
		bits |= 0xf0000000;
	locked->bits = (void *)bits;
	locked->pitch = pitch;
}

__forceinline void __stdcall D3DSurface_LockRect(s_surface *surface, s_locked *locked, const s_rectangle *rectangle, dword flags)
{
	lock_level(surface, 0, 0, locked, flags);
}

void __stdcall D3DSurface_UnlockRect(s_surface *surface)
{
}

__forceinline void __stdcall D3DTexture_LockRect(s_surface *texture, dword level, s_locked *locked, const s_rectangle *rectangle, dword flags)
{
	lock_level(texture, 0, level, locked, flags);
}

void __stdcall D3DTexture_UnlockRect(s_surface *texture, dword level)
{
}

__forceinline void __stdcall D3DCubeTexture_LockRect(s_surface *texture, dword face, dword level, s_locked *locked, const s_rectangle *rectangle, dword flags)
{
	lock_level(texture, face, level, locked, flags);
}

void __stdcall D3DCubeTexture_UnlockRect(s_surface *texture, dword face, dword level)
{
}

__forceinline void __stdcall D3DVolumeTexture_LockBox(s_surface *texture, dword level, s_locked_box *locked, const s_box *box, dword flags)
{
	if (!(flags & 0x20))
		D3DResource_BlockUntilNotBusy(texture);
	dword pitch, bytes, format, size;
	dword bits;
	function_3fdbc0(texture, 0, level, &bits, &pitch, &bytes, &format, &size);
	if (flags & 0x40)
		bits |= 0xf0000000;
	locked->bits = (void *)bits;
	locked->row_pitch = pitch;
	locked->slice_pitch = bytes;
}

void __stdcall D3DVolumeTexture_UnlockBox(s_surface *texture, dword level)
{
}

__forceinline s_surface *__stdcall D3DTexture_GetSurfaceLevel2(s_surface *texture, dword level)
{
	dword bits, pitch, bytes, format, size;
	function_3fdbc0(texture, 0, level, &bits, &pitch, &bytes, &format, &size);
	return function_3fb7a0(bits, texture, format, size);
}

void __stdcall XGSetPaletteHeader(dword size, s_resource *palette, dword data)
{
	palette->common = 1 | 0x30000 | size << 30;
	palette->data = data;
	palette->lock = 0;
}

}

// the C++ names that the game's sources use for inner functions
struct D3DResource;
struct D3DPixelContainer;
enum _D3DCUBEMAP_FACES;

namespace D3D
{
	struct CDevice { void LazySetStateVB(dword base); };

	__forceinline volatile dword *__stdcall MakeRequestedSpace(dword wanted, dword size)
	{
		return function_3faae0(wanted, size);
	}

	__forceinline dword __stdcall SetFence(dword flags)
	{
		return function_3fa680(flags);
	}

	__forceinline void __stdcall BlockOnResource(D3DResource *resource)
	{
		function_3fad50((s_resource *)resource);
	}

	__forceinline void CDevice::LazySetStateVB(dword base)
	{
		function_401030((s_device *)this, base);
	}

	namespace PixelJar
	{
		__forceinline void __stdcall FindSurfaceWithinTexture(D3DPixelContainer *surface, _D3DCUBEMAP_FACES face, unsigned level, byte **bits, dword *pitch, dword *bytes, dword *format, dword *size)
		{
			function_3fdbc0((const s_surface *)surface, face, level, (dword *)bits, pitch, bytes, format, size);
		}
	}
}

__forceinline dword *__stdcall MakeRequestedSpace(dword size, dword wanted)
{
	return (dword *)function_3faae0(wanted, size);
}

__forceinline void __cdecl LazySetState()
{
	function_400fa0();
}

// The linker starts its walk through the calls at the last function of the last object. It has to reach the wait for a time (3fa970) before the
// other two functions of the push buffer's call cycle, as in retail: this function stands last.
extern "C" void __stdcall D3DPalette_Unlock(s_resource *palette)
{
}

extern "C" dword *__stdcall D3DPalette_Lock2(s_resource *palette, dword flags)
{
	if (!(flags & 0x20))
	{
		s_device *device = data_407488;
		if (device != 0)
		{
			if (palette->common & 0x780000)
				function_3fa970(device->time, 2);
			else if (palette->lock != 0)
				function_3fa970(palette->lock, 0x10);
		}
	}
	return (dword *)(palette->data | 0x80000000);
}
