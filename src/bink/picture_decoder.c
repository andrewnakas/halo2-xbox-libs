// The decoder of a picture: calls the plane decoder for transparency, brightness and the two color planes. It includes the
// plane decoder, because that is static and takes the data and the mask in registers.
// @flags /O2
#include "plane_decoder.c"

// a multiple of 8
#define EIGHTS(size) (((size) + 7) & ~7)

// Decodes the picture of a frame: transparency, brightness, and the two planes of color differences. Marks the blocks that change
// in `mask`, which the planes share; so the last plane gives the number for all of them. Returns how many blocks of 16x16 did not
// change. There is no result for bad data. `key_frame` is not used.
// @retail 0x3e89b0
u32 __stdcall picture_decode(u8 *picture, u8 *old_picture, u8 *alpha, u8 *old_alpha, u8 *mask, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u8 *data, s32 key_frame, void *const *lists, u32 flags, u32 file_flags)
{
	u32 unchanged, result;
	const u8 *next;

	if (file_flags & k_movie_alpha)
	{
		if (flags & k_movie_alpha)
			plane_decode(alpha, old_alpha, mask, EIGHTS(width), EIGHTS(height), plane_width, 1, lists, data + 4, flags, &unchanged);
		data += *(u32 *)data;
	}
	// the size of the brightness stands in front of it, except in old files
	unchanged = 0;
	if (!(flags & k_movie_old))
		data += 4;
	next = plane_decode(picture, old_picture, mask, EIGHTS(width), EIGHTS(height), plane_width, 1, lists, data, flags, &unchanged);
	if (!(flags & k_movie_old))
		next = data - 4 + ((u32 *)data)[-1];
	result = unchanged >> 2;          // from blocks of 8x8
	if (!(flags & k_movie_gray))
	{
		picture += plane_width * plane_height;
		old_picture += plane_width * plane_height;
		width = EIGHTS((width + 1) >> 1);
		plane_height >>= 1;
		height = EIGHTS((height + 1) >> 1);
		plane_width >>= 1;
		next = plane_decode(picture, old_picture, mask, width, height, plane_width, 2, lists, next, flags, &unchanged);
		unchanged = 0;
		plane_decode(picture + plane_width * plane_height, old_picture + plane_width * plane_height, mask, width, height,
			plane_width, 2, lists, next, flags, &unchanged);
		result = unchanged;
	}
	if (g_movie_uses_mmx)
		__asm emms
	return result;
}
