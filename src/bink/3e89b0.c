// The movie player's decoder of a whole frame. It stands in one source file with the decoder of a plane, a static function
// that takes the data and the mask in registers.
// @flags /O2
#include "3e5110.c"

#define EIGHTS(size) (((size) + 7) & ~7)

extern s32 data_5637dc;            // use MMX

// decodes a frame: transparency, brightness and the two planes of colour differences; returns how many blocks changed
u32 __stdcall function_3e89b0(u8 *plane, u8 *old_plane, u8 *alpha, u8 *old_alpha, u8 *mask, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u8 *data, s32 key_frame, void *tables, u32 flags, u32 file_flags)
{
	u32 changed, result;
	const u8 *next;

	if (file_flags & 0x100000)
	{
		if (flags & 0x100000)
			decode_plane_3e6ae0(alpha, old_alpha, mask, EIGHTS(width), EIGHTS(height), plane_width, 1, tables, data + 4, flags, &changed);
		data += *(u32 *)data;
	}
	changed = 0;
	if (!(flags & 0x8000))
		data += 4;
	next = decode_plane_3e6ae0(plane, old_plane, mask, EIGHTS(width), EIGHTS(height), plane_width, 1, tables, data, flags, &changed);
	if (!(flags & 0x8000))
		next = data - 4 + ((u32 *)data)[-1];
	result = changed >> 2;
	if (!(flags & 0x20000))
	{
		plane += plane_width * plane_height;
		old_plane += plane_width * plane_height;
		width = EIGHTS((width + 1) >> 1);
		plane_height >>= 1;
		height = EIGHTS((height + 1) >> 1);
		plane_width >>= 1;
		next = decode_plane_3e6ae0(plane, old_plane, mask, width, height, plane_width, 2, tables, next, flags, &changed);
		changed = 0;
		decode_plane_3e6ae0(plane + plane_width * plane_height, old_plane + plane_width * plane_height, mask, width, height,
			plane_width, 2, tables, next, flags, &changed);
		result = changed;
	}
	if (data_5637dc)
		__asm emms
	return result;
}
