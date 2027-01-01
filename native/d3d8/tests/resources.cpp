// Memory for a few public graphics calls. Only headers are read by the CPU.
// Addresses in textures are offsets in a simulated bank of video memory.
#include "d3d8_lib.h"
#include <assert.h>

struct s_locked { dword pitch; void *bits; };
struct s_locked_box { dword row_pitch, slice_pitch; void *bits; };
struct s_description { dword format, type, usage, bytes, multisample, width, height; };
struct s_report { dword time_low, time_high, pixels, status; };
struct s_box;
struct s_point;
struct D3DResource;
struct D3DPixelContainer;
enum _D3DCUBEMAP_FACES { k_first_cube_face };
namespace D3D
{
	void BlockOnResource(D3DResource *);
	namespace PixelJar
	{
		void FindSurfaceWithinTexture(D3DPixelContainer *, _D3DCUBEMAP_FACES, unsigned, byte **, dword *, dword *, dword *, dword *);
	}
}
void d3d_copy_rectangles(s_surface *, const s_rectangle *, dword, s_surface *, const s_point *);
extern "C"
{
	s_surface *D3DDevice_CreateTexture2(dword, dword, dword, dword, dword, dword, dword);
	s_resource *D3DDevice_CreatePalette2(dword);
	s_surface *D3DTexture_GetSurfaceLevel2(s_surface *, dword);
	void D3DSurface_LockRect(s_surface *, s_locked *, const s_rectangle *, dword);
	void D3DSurface_UnlockRect(s_surface *);
	void XGSetPaletteHeader(dword, s_resource *, dword);
	void D3DResource_Register(s_resource *, void *);
	dword *D3DPalette_Lock2(s_resource *, dword);
	void D3DPalette_Unlock(s_resource *);
	void D3DSurface_GetDesc(s_surface *, s_description *);
	void D3DTexture_LockRect(s_surface *, dword, s_locked *, const s_rectangle *, dword);
	void D3DTexture_UnlockRect(s_surface *, dword);
	void D3DCubeTexture_LockRect(s_surface *, dword, dword, s_locked *, const s_rectangle *, dword);
	void D3DCubeTexture_UnlockRect(s_surface *, dword, dword);
	void D3DVolumeTexture_LockBox(s_surface *, dword, s_locked_box *, const s_box *, dword);
	void D3DVolumeTexture_UnlockBox(s_surface *, dword);
}

static void *image;
static unsigned live, requested;
static bool refuse_pixels;
extern "C" void *XMemAllocDefault(dword bytes, dword attributes)
{
	if (attributes == k_texture_memory || attributes == k_palette_memory)
	{
		if (refuse_pixels)
			return 0;
		requested = bytes;
	}
	void *p = calloc(1, bytes);
	assert(p);
	if (attributes == k_texture_memory || attributes == k_palette_memory)
	{
		assert(!image);
		image = p;
	}
	live++;
	return p;
}

extern "C" void XMemFreeDefault(void *p, dword flags)
{
	if (image && flags == k_physical_memory_freed)
	{
		// Chip addresses omit the high bits of the original allocation.
		assert(!(((size_t)p ^ (size_t)image) & k_physical_bits));
		p = image;
		image = 0;
	}
	assert(p && live);
	free(p);
	--live;
}

extern "C" void XMemFree(void *p, dword flags) { XMemFreeDefault(p, flags); }

#if __SIZEOF_POINTER__ == 8
// Keep the upper bits on the host. Give each allocation 64 KB of chip address space.
static const volatile void *banks[16];
unsigned int short_address(const volatile void *p)
{
	for (unsigned i = 1; i < 16; i++)
		if (!banks[i] || banks[i] == p)
		{
			banks[i] = p;
			return i << 16;
		}
	abort();
}

void *from_short_address(unsigned int address)
{
	dword bank = (address & k_physical_bits) >> 16;
	assert(bank < 16 && banks[bank]);
	return (byte *)banks[bank] + (address & 65535);
}
#endif

static void offset(s_surface *texture, void *bits, dword expected)
{
#if __SIZEOF_POINTER__ == 8
	assert(bits == (byte *)from_short_address(texture->data) + expected);
#else
	assert(((size_t)bits & k_physical_bits) == texture->data + expected);
#endif
}

// A 17-pixel row needs two 64-byte units. Each level holds a title reference to its parent.
static void linear()
{
	auto t = D3DDevice_CreateTexture2(17, 5, 1, 1, 0, k_format_linear_a8r8g8b8, _rtype_texture);
	assert(t && requested == 640);
	s_locked lock;
	D3DTexture_LockRect(t, 0, &lock, 0, 0);
	offset(t, lock.bits, 0);
	assert(lock.pitch == 128);
	D3DTexture_UnlockRect(t, 0);
	auto level = D3DTexture_GetSurfaceLevel2(t, 0);
	assert(level && level->parent == t && (t->common & k_resource_references) == 2);
	s_description info;
	D3DSurface_GetDesc(level, &info);
	D3DSurface_LockRect(level, &lock, 0, k_lock_no_wait);
	assert(lock.pitch == 128);
	offset(t, lock.bits, 0);
	D3DSurface_UnlockRect(level);
	assert(info.width == 17 && info.height == 5 && info.bytes == 640);
	assert(info.type == _rtype_surface && info.format == k_format_linear_a8r8g8b8);
	assert(!D3DResource_IsBusy(t));
	assert(d3d_add_reference(level) == 2 && D3DResource_Release(level) == 1);
	s_surface copy = *level;
	copy.data += 4096;
	copy.parent = 0;
	s_rectangle rect = { 2, 1, 7, 4 };
	d3d_copy_rectangles(level, &rect, 1, &copy, 0);
	assert(g_device.put[-3] == 0x10002 && g_device.put[-2] == 0x10002 && g_device.put[-1] == 0x30005);
	t->lock = 0;
	auto start = g_device.put;
	D3DDevice_SetTexture(2, t);
	assert(D3DResource_IsBusy(t) && D3DResource_IsBusy(level));
	assert(start[1] == t->data && start[2] == t->format);
	assert(start[4] == (128 << 16) && start[6] == (17 << 16 | 5));
	D3DDevice_SetTexture(2, 0);
	assert(!D3DResource_IsBusy(t) && D3DResource_Release(t) == 1);
	assert(!D3DResource_Release(level) && !live);
}

static void levels()
{
	auto texture = D3DDevice_CreateTexture2(8, 8, 1, 4, 0, k_format_a8r8g8b8, _rtype_texture);
	assert(texture && requested == (64 + 16 + 4 + 1) * 4);
	D3D::BlockOnResource((D3DResource *)texture);
	auto small = D3DTexture_GetSurfaceLevel2(texture, 1);
	byte *address = 0;
	dword pitch, bytes, format, size;
	D3D::PixelJar::FindSurfaceWithinTexture((D3DPixelContainer *)texture, k_first_cube_face, 1, &address, &pitch, &bytes, &format, &size);
	assert(((size_t)address & k_physical_bits) == texture->data + 256 && pitch == 16 && bytes == 64);
	assert(format == small->format && size == small->size);
	s_description info;
	D3DSurface_GetDesc(small, &info);
	assert(info.width == 4 && info.height == 4 && info.bytes == 64 && small->data == texture->data + 256);
	s_surface copy = *small;
	copy.data += 4096;
	copy.parent = 0;
	d3d_copy_rectangles(small, 0, 0, &copy, 0);
	assert(!g_device.put[-3] && !g_device.put[-2] && g_device.put[-1] == (1 << 16 | 64));
	texture->lock = 0;
	assert(!D3DResource_Release(small) && !D3DResource_Release(texture));

	// 8x8 DXT1 takes four blocks. Each smaller level takes one. Face starts are 128 bytes apart.
	auto cube = D3DDevice_CreateTexture2(8, 8, 1, 4, 0, k_format_dxt1, _rtype_cube_texture);
	assert(cube && requested == 6 * 128);
	const dword starts[] = { 0, 32, 40, 48 };
	for (int face = 0; face < 6; face++)
		for (int level = 0; level < 4; level++)
		{
			s_locked lock;
			D3DCubeTexture_LockRect(cube, face, level, &lock, 0, k_lock_no_wait);
			offset(cube, lock.bits, face * 128 + starts[level]);
			assert(lock.pitch == (level ? 8 : 16));
			D3DCubeTexture_UnlockRect(cube, face, level);
		}
	assert(!D3DResource_Release(cube));

	// Halve all three dimensions down to one. The slice pitch is the size of one XY plane.
	auto volume = D3DDevice_CreateTexture2(8, 4, 2, 0, 0, k_format_a8r8g8b8, _rtype_volume_texture);
	assert(volume && requested == 4 * (64 + 8 + 2 + 1));
	dword at = 0;
	for (int i = 0; i < 4; i++)
	{
		s_locked_box box;
		D3DVolumeTexture_LockBox(volume, i, &box, 0, 0);
		offset(volume, box.bits, at);
		dword row = 32 >> i, plane = row * (i < 2 ? 4 >> i : 1);
		assert(box.row_pitch == row && box.slice_pitch == plane);
		at += plane * (i ? 1 : 2);
		D3DVolumeTexture_UnlockBox(volume, i);
	}
	assert(!D3DResource_Release(volume) && !live);
}

static void reports()
{
	for (unsigned index = 255; index <= 256; index++)
	{
		assert(!D3DDevice_EndVisibilityTest(index));
		auto &slot = g_device.reports[index / 256][index % 256];
		assert(slot.status == 0xffffffff);
		// Complete the request as the chip would. Both halves of the time have significant bits.
		slot = { 17, 9, index * 2, 0 };
	}
	for (unsigned index = 255; index <= 256; index++)
	{
		dword pixels, when[2];
		assert(!D3DDevice_GetVisibilityTestResult(index, &pixels, when));
		assert(pixels == index * 2 && when[0] == 17 && when[1] == 9);
		assert(!D3DDevice_GetVisibilityTestResult(index, &pixels, 0));
		XMemFreeDefault(g_device.reports[index / 256], k_report_memory);
		g_device.reports[index / 256] = 0;
	}
}

void resources()
{
	linear();
	levels();
	for (int i = 0; i < 4; i++)
	{
		auto palette = D3DDevice_CreatePalette2(i);
		assert(palette && requested == (1024u >> i));
		s_resource header = {};
		XGSetPaletteHeader(i, &header, 64);
		D3DResource_Register(&header, image);
		assert(header.data == palette->data + 64 && !header.lock);
		assert(header.common == (palette->common & ~k_resource_allocated));
		dword *colors = D3DPalette_Lock2(palette, 0);
		assert(((size_t)colors & k_physical_bits) == ((size_t)image & k_physical_bits));
		D3DPalette_Unlock(palette);
		D3DDevice_SetPalette(1, palette);
		assert(D3DResource_IsBusy(palette));
		D3DDevice_SetPalette(1, 0);
		assert(!D3DResource_Release(palette));
	}
	refuse_pixels = true;
	assert(!D3DDevice_CreatePalette2(0));
	assert(!D3DDevice_CreateTexture2(8, 8, 1, 1, 0, k_format_a8r8g8b8, _rtype_texture));
	refuse_pixels = false;
	reports();
	assert(!live);
}
