// Public functions that the executable has only in line in the game's functions, so they have no address and no "@retail" line. They set single
// things of the device, make textures and palettes, and give the title the address of a resource's memory: begin with open_level. At the end are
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
extern const dword g_palette_sizes[4];   // the bytes of a palette by its size in `common`, see k_palette_size_shift: four for each color

s_surface *__stdcall d3d_create_level_surface(dword data, s_resource *parent, dword format, dword size);    // push_buffer.cpp
void __stdcall d3d_describe_level(const s_surface *surface, dword level, s_description *description);    // formats.cpp
void __stdcall d3d_find_level(const s_surface *surface, dword face, dword level, dword *out_data, dword *out_pitch, dword *out_bytes,
	dword *out_format, dword *out_size);
void __stdcall d3d_set_direct_streams(dword handle, dword count, const s_stream *streams);    // shaders_and_targets.cpp
void __stdcall d3d_send_changes_and_streams(s_device *device, dword base);                    // state_changes.cpp

extern "C"
{

// Sets the size of the push buffer and of its segments, in bytes. It is meant for the next device: one that is there keeps its push buffer, but
// reckons with the new numbers at once.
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

// Unless stopped, the chip may read up to the current write position or, during recording, the position saved at its start.
void __stdcall D3DDevice_KickPushBuffer()
{
	d3d_kick(g_current_device);
}

// Returns 1 while the chip still has commands in its queue or draws, else 0. Does not wait.
dword __stdcall D3DDevice_IsBusy()
{
	return channel_busy();
}

// Ends what D3DDevice_BeginPush has begun: `push` is the place behind the last dword that the title has written.
void __stdcall D3DDevice_EndPush(dword *push)
{
	g_current_device->put = push;
}

// Makes the chip read the vertices from memory again instead of taking them from its cache. The title calls it when it writes to them.
void __stdcall D3DDevice_FlushVertexCache()
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_BREAK_VERTEX_BUFFER_CACHE);
	push[1] = 0;
	device->put = push + 2;
}

// Gives the title the viewport in use.
void __stdcall D3DDevice_GetViewport(s_viewport *viewport)
{
	*viewport = *(const s_viewport *)&g_current_device->viewport_x;
}

// Sets the function called at each counted retrace, or null for none. The driver normally calls it from the deferred interrupt handler.
void __stdcall D3DDevice_SetVerticalBlankCallback(void (__cdecl *callback)(void *))
{
	g_current_device->miniport.retrace_callback = callback;
}

// Sets the index buffer, or none with null. The device holds a reference. The base shifts ordinary vertex streams for indexed draws.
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
		device->own_shader.unused_0 = 1;
		device->own_shader.unused_4 = 0;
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
// most 16, and each needs a buffer. `slots` always has 16 entries, however many streams there are: one for each input of the chip, which says from
// which stream that input comes. Each must name one of the streams, even that of an input which is not used: see d3d_set_direct_streams.
void __stdcall D3DDevice_SetVertexShaderInputDirect(const s_shader::s_slot *slots, dword count, const s_stream *streams)
{
	if (slots != 0)
	{
		memcpy(g_direct_shader.slots, slots, sizeof(g_direct_shader.slots));
		d3d_set_direct_streams(SHORT_ADDRESS(&g_direct_shader) | 1, count, streams);      // the handle of a shader: its address + 1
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
void __stdcall D3DDevice_InsertCallback(dword type, title_callback callback, dword context)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_2(push, METHOD(2, NV097_SET_ZSTENCIL_CLEAR_VALUE), SHORT_ADDRESS((const void *)callback), context);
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
	set_flicker_filter(value);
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
	add_reference(surface);
	*result = surface;
	return 0;
}

// Returns the depth buffer with a new reference, or null if there is none.
s_surface *__stdcall d3d_take_depth_buffer()
{
	s_surface *surface = g_current_device->depth_buffer;
	if (surface == 0)
		return 0;
	add_reference(surface);
	return surface;
}

// Returns a buffer with a new reference: the front buffer for k_front_buffer, for all other numbers the first back buffer.
__forceinline s_surface *take_buffer(int index)
{
	s_surface *surface = index == k_front_buffer ? g_current_device->front_buffer : g_current_device->back_buffer;
	add_reference(surface);
	return surface;
}

// Gives the title a buffer with a new reference, see take_buffer. `type` is not looked at.
void __stdcall D3DDevice_GetBackBuffer(int index, dword type, s_surface **result)
{
	*result = take_buffer(index);
}

// Returns a buffer with a new reference, see take_buffer.
s_surface *__stdcall D3DDevice_GetBackBuffer2(int index)
{
	return take_buffer(index);
}

// Makes a palette of 256, 128, 64 or 32 colors; `size` is the number of the size, from 0 to 3. The caller gets the one reference. Returns null
// without memory.
s_resource *__stdcall D3DDevice_CreatePalette2(dword size)
{
	s_resource *palette = (s_resource *)allocate_memory(sizeof(s_resource), _memory_header);
	if (palette == 0)
		return 0;
	dword bytes = g_palette_sizes[size];
	void *memory = allocate_memory(bytes, _memory_palette);
	if (memory == 0)
	{
		free_memory(palette, _memory_header);
		return 0;
	}
	palette->common = size << k_palette_size_shift | k_resource_allocated | k_type_palette | 1;
	palette->data = SHORT_ADDRESS(memory) & k_physical_bits;
	return palette;
}

// Makes a texture of any type with its memory; the caller gets the one reference. Returns null if there is not enough memory.
s_surface *__stdcall D3DDevice_CreateTexture2(dword width, dword height, dword depth, dword levels, dword usage, dword format, dword type)
{
	dword format_bits, size;
	dword bytes = d3d_make_format(width, height, depth, levels, format, 0, type == _rtype_cube_texture, type == _rtype_volume_texture,
		&format_bits, &size);
	if (usage & k_usage_border_color)
		format_bits &= ~k_header_no_border;
	s_surface *texture = (s_surface *)allocate_memory(offsetof(s_surface, parent), _memory_header);      // a texture has no parent
	if (texture == 0)
		return 0;
	void *memory = allocate_memory(bytes, _memory_texture);
	if (memory == 0)
	{
		free_memory(texture, _memory_header);
		return 0;
	}
	texture->common = k_resource_allocated | k_type_texture | 1;
	texture->data = SHORT_ADDRESS(memory) & k_physical_bits;
	texture->format = format_bits;
	texture->size = size;
	texture->lock = 0;
	return texture;
}

// Makes the header of a resource that was loaded from a file ready for use: `data` is counted from `base` in it, and becomes the address of the
// memory, as the chip wants it. Recorded commands keep the processor's address.
void __stdcall D3DResource_Register(s_resource *resource, void *base)
{
	dword data = resource->data + SHORT_ADDRESS(base);
	if ((resource->common & k_resource_type) != k_type_push_buffer)
		data &= k_physical_bits;
	resource->data = data;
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

// Returns the address of one level for the title, after waiting for the chip unless k_lock_no_wait is set. `pitch` becomes the bytes from one line of
// pixels to the next, for a compressed format from one line of blocks to the next, and `bytes` the size of the level, of a volume that of one slice.
__forceinline void *open_level(s_surface *surface, dword face, dword level, dword flags, dword *pitch, dword *bytes)
{
	if (!(flags & k_lock_no_wait))
		D3DResource_BlockUntilNotBusy(surface);
	dword format, size;
	dword bits;
	d3d_find_level(surface, face, level, &bits, pitch, bytes, &format, &size);
	if (flags & k_lock_uncached)
		bits |= k_uncached_address;
	return FROM_SHORT_ADDRESS(void, bits);
}

// Gives the title the address and the pitch of one level, see open_level. The callers do not look at their `rectangle`: the address is always that of
// the level's first pixel.
__forceinline void lock_level(s_surface *surface, dword face, dword level, s_locked *locked, dword flags)
{
	dword pitch, bytes;
	locked->bits = open_level(surface, face, level, flags, &pitch, &bytes);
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

// Gives the title the address of one level of a volume, its pitch and the bytes from one slice to the next, see open_level. `box` is not looked at.
void __stdcall D3DVolumeTexture_LockBox(s_surface *texture, dword level, s_locked_box *locked, const s_box *box, dword flags)
{
	dword pitch, bytes;
	locked->bits = open_level(texture, 0, level, flags, &pitch, &bytes);
	locked->row_pitch = pitch;
	locked->slice_pitch = bytes;
}

// Does nothing, see D3DSurface_UnlockRect.
void __stdcall D3DVolumeTexture_UnlockBox(s_surface *texture, dword level)
{
}

// Makes a surface for one level of a texture; it uses the texture's memory and holds a reference to the texture. Returns null without memory for its
// header.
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
	palette->common = 1 | k_type_palette | size << k_palette_size_shift;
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

// Begins a new segment of the push buffer, `size` bytes or what is left at the end if that is at least `wanted`, and returns the write position. A
// fence may take a part of these bytes, and while commands are recorded no room is promised: see d3d_make_space. D3D::MakeRequestedSpace has the two
// parameters the other way round.
dword *__stdcall MakeRequestedSpace(dword size, dword wanted)
{
	return (dword *)d3d_make_space(wanted, size);
}

// Sends all changed states to the chip but the streams of vertices, which the next draw sends.
void __cdecl LazySetState()
{
	d3d_send_changes();
}
