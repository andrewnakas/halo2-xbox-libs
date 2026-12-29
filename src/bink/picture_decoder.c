// The decoder of a picture: calls the plane decoder for transparency, brightness and the two color planes. It includes that
// decoder's source only for the compiler: plane_decode is static and takes the data and the mask in registers.
// @flags /O2
#include "plane_decoder.c"

// Decodes the picture of a frame, `width` x `height` pixels, from `data`: transparency, brightness, and the two color planes.
// `picture` and `alpha` get it, `old_picture` and `old_alpha` are the last one. Marks in `mask` what changes; marks that are there
// already stay. Returns how many blocks of 16x16 pixels did not change. With colors these are the blocks that stayed the same in
// the last plane and were not marked by any plane. Without colors it is a quarter of the blocks of 8x8 that stayed the same in the
// brightness and were not marked at that moment. Bad data are not noticed. `key_frame` is not used.
// @retail 0x3e89b0
u32 __stdcall picture_decode(u8 *picture, u8 *old_picture, u8 *alpha, u8 *old_alpha, u8 *mask, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u8 *data, s32 key_frame, void *const *lists, u32 flags, u32 file_flags)
{
	u32 unchanged, result;
	const u8 *next;

	// the transparency, if the file has it: its size stands in front, so that it can be passed over
	if (file_flags & k_movie_alpha)
	{
		if (flags & k_movie_alpha)
			plane_decode(alpha, old_alpha, mask, ROUND_UP(width, 8), ROUND_UP(height, 8), plane_width, 1, lists, data + 4, flags,
				&unchanged);
		data += *(u32 *)data;
	}
	// the brightness; except in old files its size stands in front of it, too
	unchanged = 0;
	if (!(flags & k_movie_old))
		data += 4;
	next = plane_decode(picture, old_picture, mask, ROUND_UP(width, 8), ROUND_UP(height, 8), plane_width, 1, lists, data, flags,
		&unchanged);
	if (!(flags & k_movie_old))
		next = data - 4 + ((u32 *)data)[-1];
	result = unchanged >> 2;          // from blocks of 8x8
	// the two color planes, half as wide and half as high, in the memory behind the brightness
	if (!(flags & k_movie_gray))
	{
		picture += plane_width * plane_height;
		old_picture += plane_width * plane_height;
		width = ROUND_UP((width + 1) >> 1, 8);
		plane_height >>= 1;
		height = ROUND_UP((height + 1) >> 1, 8);
		plane_width >>= 1;
		next = plane_decode(picture, old_picture, mask, width, height, plane_width, 2, lists, next, flags, &unchanged);
		unchanged = 0;
		plane_decode(picture + plane_width * plane_height, old_picture + plane_width * plane_height, mask, width, height,
			plane_width, 2, lists, next, flags, &unchanged);
		result = unchanged;
	}
	// ends the use of MMX, as in the original, though nothing here uses it
	if (g_movie_uses_mmx)
		__asm emms
	return result;
}
