// Public functions that the executable has only in line in the game's functions, so they have no address and no "@retail" line. They set single
// things of the device, make textures and palettes, and give the title the address of a resource's memory: begin with lock_level. At the end stand
// functions that hand over to inner functions of the library, under the names by which the game's sources call these.
// The link with the game (tools/gamelink.py) needs all of them: they give the library's inner functions the callers, and with these the calling
// conventions, that they have in the executable.
// @flags /O2 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"

struct s_locked { dword pitch; void *bits; };
CHECK_SIZE(s_locked, 0x8);
struct s_locked_box { dword row_pitch, slice_pitch; void *bits; };
CHECK_SIZE(s_locked_box, 0xc);
struct s_box { dword left, top, right, bottom, front, back; };
CHECK_SIZE(s_box, 0x18);
struct s_description;

#define k_usage_border_color 0x10000            // `usage` of a texture: the color outside comes from the texture itself
#define k_callback_idle 1                       // `type` of a callback: only when the chip is idle
#define k_front_buffer -1                       // `index` of a back buffer

extern dword g_index_data;            // physical address of the indices for the next draws; nothing in the library reads it
extern dword g_soft_display_filter;
extern dword g_flicker_filter;
extern dword g_soft_display_filter_known;
extern dword g_flicker_filter_known;
extern const dword g_palette_sizes[4];   // bytes of a palette of each size

extern "C" __declspec(dllimport) void __stdcall AvSendTVEncoderOption(void *registers, dword option, dword value, dword *result);

s_surface *__stdcall d3d_create_level_surface(dword data, s_resource *parent, dword format, dword size);
void __stdcall d3d_describe_level(const s_surface *surface, dword level, s_description *description);
void __stdcall d3d_find_level(const s_surface *surface, dword face, dword level, dword *out_data, dword *out_pitch, dword *out_bytes,
	dword *out_format, dword *out_size);
void __stdcall d3d_set_direct_streams(dword handle, dword count, const s_stream *streams);
void __stdcall d3d_send_changes_and_streams(s_device *device, dword base);
void __stdcall d3d_send_changes();

extern "C"
{

// Sets the size of the push buffer and of its segments, in bytes. It counts for the next device that is made.
void __stdcall Direct3D_SetPushBufferSize(dword size, dword segment)
{
	g_push_buffer_size = size;
	g_segment_size = segment;
}

// Gives back a reference to the device; the last one closes it. Returns the references that are left.
dword __stdcall D3DDevice_Release()
{
	s_device *device = g_current_device;
	dword count = device->reference_count;
	if (count == 1)
	{
		device->close();
		g_current_device = 0;
		memset(device, 0, sizeof(*device));
		return 0;
	}
	device->reference_count = --count;
	return count;
}

// Lets the chip begin with everything that is in the push buffer.
void __stdcall D3DDevice_KickPushBuffer()
{
	d3d_kick(g_current_device);
}

// Returns 1 while the chip still has commands in its queue or draws, else 0. Does not wait.
dword __stdcall D3DDevice_IsBusy()
{
	s_registers *registers = g_current_device->registers;
	dword put = registers->queue_put;
	if (put != registers->queue_get)
		return 1;
	return registers->graphics_status != 0;
}

// Sets the buffer of indices for the next draws, or none with null, and a number that is added to each index. The device holds a reference to it.
void __stdcall D3DDevice_SetIndices(s_resource *indices, dword base)
{
	s_device *device = g_current_device;
	g_index_data = indices != 0 ? indices->data : 0;
	if (indices != 0)
		indices->common += k_resource_use;
	s_resource *old = device->indices;
	if (old != 0)
		release_internal_reference(old);
	device->indices = indices;
	device->base_index = base;
}

// Sets a pixel shader from its definition, without an object for it: the device has one of its own. Null for none. The definition is not copied: it
// must stay in memory as long as the shader is set.
void __stdcall D3DDevice_SetPixelShaderProgram(const dword *definition)
{
	s_device *device = g_current_device;
	if (definition != 0)
	{
		device->own_shader.field_0 = 1;
		device->own_shader.field_4 = 0;
		device->own_shader.definition = definition;
		D3DDevice_SetPixelShader(&device->own_shader);
	}
	else
		D3DDevice_SetPixelShader(0);
}

// Sets a render state whose number is known only at run time.
void __stdcall D3DDevice_SetRenderStateNotInline(int state, dword value)
{
	set_render_state(state, value);
}

// Lets the vertices come from these streams, past the usual ones; with null for `slots` it goes back to those. `count` is the number of streams, at
// most 16, and each needs a buffer. `slots` always has 16 of them, one for each input of the chip, and each must name one of the streams, even that
// of an input which is not used: see d3d_set_direct_streams.
void __stdcall D3DDevice_SetVertexShaderInputDirect(const s_shader::s_slot *slots, dword count, const s_stream *streams)
{
	if (slots != 0)
	{
		memcpy(g_direct_shader.slots, slots, sizeof(g_direct_shader.slots));
		d3d_set_direct_streams((dword)&g_direct_shader | 1, count, streams);
	}
	else
		d3d_set_direct_streams(0, count, streams);
}

// Sets the range of depth for vertices that a program makes or that are transformed already, or lets the library calculate it again.
void __stdcall D3DDevice_SetDepthClipPlanes(float near_z, float far_z, dword flags)
{
	s_device *device = g_current_device;
	if (flags & 1)      // 1 = this range, 0 = calculate it again
	{
		device->program_clip_near = near_z;
		device->program_clip_far = far_z;
		*(dword *)&device->clip_flags |= k_clip_program_given;
	}
	else
		*(dword *)&device->clip_flags &= ~k_clip_program_given;
	push_dword *push = begin_push(device);
	device->put = d3d_push_viewport(device, push);
}

// Puts a function and a number for it into the push buffer. With k_callback_idle the chip then waits until it is idle and has the
// function called; for another type only the two values are sent, and nothing here has it called.
void __stdcall D3DDevice_InsertCallback(dword type, void (__cdecl *callback)(dword), dword context)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_2(push, METHOD(2, NV097_SET_ZSTENCIL_CLEAR_VALUE), (dword)callback, context);
	if (type == k_callback_idle)
	{
		push_1(push + 3, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
		push_1(push + 5, METHOD(1, NV097_NO_OPERATION), k_command_callback_idle);
		device->put = push + 7;
	}
	else
		device->put = push + 3;
}

// Sets the video encoder's filter against flicker, if it does not have this value already.
void __stdcall D3DDevice_SetFlickerFilter(dword value)
{
	if (g_flicker_filter_known == 0 || g_flicker_filter != value)
	{
		AvSendTVEncoderOption(g_current_device->miniport.registers, k_encoder_flicker_filter, value, 0);
		g_flicker_filter_known = 1;
		g_flicker_filter = value;
	}
}

// Sets the gamma table, 256 values each for red, green and blue, unless the one in use is equal. The display gets it at once, without waiting for
// a retrace. `flags` is not looked at.
void __stdcall D3DDevice_SetGammaRamp(dword flags, const byte *ramp)
{
	s_device *device = g_current_device;
	s_miniport *miniport = &device->miniport;
	dword next = device->swap_count & 1;
	if (memcmp(miniport->gamma[device->miniport.gamma_index], ramp, k_gamma_bytes))
	{
		byte *gamma = miniport->gamma[next];
		memcpy(gamma, ramp, k_gamma_bytes);
		miniport->gamma_index = next;
		miniport->load_gamma(gamma);
	}
}

// Gives the title the depth buffer, with a new reference. If there is none, `*result` is null and k_error_not_found is returned.
HRESULT __stdcall D3DDevice_GetDepthStencilSurface(s_surface **result)
{
	s_surface *surface = g_current_device->depth_buffer;
	if (surface == 0)
	{
		*result = 0;
		return k_error_not_found;
	}
	d3d_add_reference(surface);
	*result = surface;
	return 0;
}

// Gives the title a buffer with a new reference: the front buffer for the index -1, for all others the first back buffer. `type` is not looked at.
void __stdcall D3DDevice_GetBackBuffer(int index, dword type, s_surface **result)
{
	s_surface *surface = index == k_front_buffer ? g_current_device->front_buffer : g_current_device->back_buffer;
	d3d_add_reference(surface);
	*result = surface;
}

// Returns a buffer with a new reference: the front buffer for the index -1, for all others the first back buffer.
s_surface *__stdcall D3DDevice_GetBackBuffer2(int index)
{
	s_surface *surface = index == k_front_buffer ? g_current_device->front_buffer : g_current_device->back_buffer;
	d3d_add_reference(surface);
	return surface;
}

// Makes a palette of 256, 128, 64 or 32 colors; `size` is the number of the size, from 0 to 3. The caller gets the one reference. Null without
// memory.
s_resource *__stdcall D3DDevice_CreatePalette2(dword size)
{
	s_resource *palette = (s_resource *)XMemAllocDefault(sizeof(s_resource), k_header_memory);
	if (palette == 0)
		return 0;
	dword bytes = g_palette_sizes[size];
	void *memory = XMemAllocDefault(bytes, k_palette_memory);
	if (memory == 0)
	{
		XMemFreeDefault(palette, k_header_memory_freed);
		return 0;
	}
	palette->common = size << 30 | k_resource_allocated | k_type_palette | 1;
	palette->data = (dword)memory & k_physical_bits;
	return palette;
}

// Makes a texture of any type with its memory; the caller gets the one reference. Null if there is not enough memory.
s_surface *__stdcall D3DDevice_CreateTexture2(dword width, dword height, dword depth, dword levels, dword usage, dword format, dword type)
{
	dword format_bits, size;
	dword bytes = d3d_make_format(width, height, depth, levels, format, 0, type == _rtype_cube_texture, type == _rtype_volume_texture,
		&format_bits, &size);
	if (usage & k_usage_border_color)
		format_bits &= ~k_header_no_border;
	s_surface *texture = (s_surface *)XMemAllocDefault(sizeof(s_surface), k_header_memory);
	if (texture == 0)
		return 0;
	void *memory = XMemAllocDefault(bytes, k_texture_memory);
	if (memory == 0)
	{
		XMemFreeDefault(texture, k_header_memory_freed);
		return 0;
	}
	texture->common = k_resource_allocated | k_type_texture | 1;
	texture->data = (dword)memory & k_physical_bits;
	texture->format = format_bits;
	texture->size = size;
	texture->lock = 0;
	return texture;
}

// Waits until the chip no longer uses the resource.
void __stdcall D3DResource_BlockUntilNotBusy(s_resource *resource)
{
	d3d_wait_for_resource(resource);
}

// Fills in the title's description of a surface, see d3d_describe_level.
void __stdcall D3DSurface_GetDesc(s_surface *surface, s_description *description)
{
	d3d_describe_level(surface, 0, description);
}

// Gives the title the address and the pitch (bytes from line to line) of one level, after waiting for the chip unless k_lock_no_wait is set. The
// callers do not look at their `rectangle`: the address is always that of the level's first pixel.
__forceinline void lock_level(s_surface *surface, dword face, dword level, s_locked *locked, dword flags)
{
	if (!(flags & k_lock_no_wait))
		D3DResource_BlockUntilNotBusy(surface);
	dword pitch, bytes, format, size;
	dword bits;
	d3d_find_level(surface, face, level, &bits, &pitch, &bytes, &format, &size);
	if (flags & k_lock_uncached)
		bits |= k_uncached_address;
	locked->bits = (void *)bits;
	locked->pitch = pitch;
}

// Gives the title the address and the pitch of a surface, see lock_level.
void __stdcall D3DSurface_LockRect(s_surface *surface, s_locked *locked, const s_rectangle *rectangle, dword flags)
{
	lock_level(surface, 0, 0, locked, flags);
}

// Does nothing, as do the other functions that unlock: the title has written into the memory itself.
void __stdcall D3DSurface_UnlockRect(s_surface *surface)
{
}

// Gives the title the address and the pitch of one level of a texture, see lock_level.
void __stdcall D3DTexture_LockRect(s_surface *texture, dword level, s_locked *locked, const s_rectangle *rectangle, dword flags)
{
	lock_level(texture, 0, level, locked, flags);
}

// Does nothing, see D3DSurface_UnlockRect.
void __stdcall D3DTexture_UnlockRect(s_surface *texture, dword level)
{
}

// Gives the title the address and the pitch of one level of one face of a cube, see lock_level.
void __stdcall D3DCubeTexture_LockRect(s_surface *texture, dword face, dword level, s_locked *locked, const s_rectangle *rectangle, dword flags)
{
	lock_level(texture, face, level, locked, flags);
}

// Does nothing, see D3DSurface_UnlockRect.
void __stdcall D3DCubeTexture_UnlockRect(s_surface *texture, dword face, dword level)
{
}

// Gives the title the address of one level of a volume, the bytes from line to line and those from slice to slice. `box` is not looked at.
void __stdcall D3DVolumeTexture_LockBox(s_surface *texture, dword level, s_locked_box *locked, const s_box *box, dword flags)
{
	if (!(flags & k_lock_no_wait))
		D3DResource_BlockUntilNotBusy(texture);
	dword pitch, bytes, format, size;
	dword bits;
	d3d_find_level(texture, 0, level, &bits, &pitch, &bytes, &format, &size);
	if (flags & k_lock_uncached)
		bits |= k_uncached_address;
	locked->bits = (void *)bits;
	locked->row_pitch = pitch;
	locked->slice_pitch = bytes;
}

// Does nothing, see D3DSurface_UnlockRect.
void __stdcall D3DVolumeTexture_UnlockBox(s_surface *texture, dword level)
{
}

// Makes a surface for one level of a texture; it uses the texture's memory and holds a reference to the texture. Null without memory for its header.
s_surface *__stdcall D3DTexture_GetSurfaceLevel2(s_surface *texture, dword level)
{
	dword bits, pitch, bytes, format, size;
	d3d_find_level(texture, 0, level, &bits, &pitch, &bytes, &format, &size);
	return d3d_create_level_surface(bits, texture, format, size);
}

// Fills in the header of a palette whose memory the title has allocated itself; `data` is its physical address, `size` a number as in
// D3DDevice_CreatePalette2.
void __stdcall XGSetPaletteHeader(dword size, s_resource *palette, dword data)
{
	palette->common = 1 | k_type_palette | size << 30;
	palette->data = data;
	palette->lock = 0;
}

}

// The names by which the game's sources call inner functions of the library. MakeRequestedSpace is d3d_make_space, SetFence d3d_set_fence,
// BlockOnResource d3d_wait_for_resource, LazySetStateVB d3d_send_changes_and_streams and FindSurfaceWithinTexture d3d_find_level: what they take and
// return is explained there.
struct D3DResource;
struct D3DPixelContainer;
enum _D3DCUBEMAP_FACES;

namespace D3D
{
	struct CDevice { void LazySetStateVB(dword base); };
	CHECK_SIZE(CDevice, 0x1);

	volatile dword *__stdcall MakeRequestedSpace(dword wanted, dword size)
	{
		return d3d_make_space(wanted, size);
	}

	dword __stdcall SetFence(dword flags)
	{
		return d3d_set_fence(flags);
	}

	void __stdcall BlockOnResource(D3DResource *resource)
	{
		d3d_wait_for_resource((s_resource *)resource);
	}

	void CDevice::LazySetStateVB(dword base)
	{
		d3d_send_changes_and_streams((s_device *)this, base);
	}

	namespace PixelJar
	{
		void __stdcall FindSurfaceWithinTexture(D3DPixelContainer *surface, _D3DCUBEMAP_FACES face, unsigned level, byte **bits, dword *pitch,
			dword *bytes, dword *format, dword *size)
		{
			d3d_find_level((const s_surface *)surface, face, level, (dword *)bits, pitch, bytes, format, size);
		}
	}
}

// Makes room in the push buffer, `size` bytes if possible and at least `wanted`, and returns the write position. D3D::MakeRequestedSpace has the
// two parameters the other way round.
dword *__stdcall MakeRequestedSpace(dword size, dword wanted)
{
	return (dword *)d3d_make_space(wanted, size);
}

// Sends all changed states to the chip.
void __cdecl LazySetState()
{
	d3d_send_changes();
}
