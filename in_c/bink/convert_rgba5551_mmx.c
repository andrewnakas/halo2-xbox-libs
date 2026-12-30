// The fast converters with colors for pixels with one bit of transparency and 5 bits for each of red, green and blue.
//
// The C version of src/bink/convert_rgba5551_mmx.asm.
#include "convert_mmx.h"

// Puts a pixel together. Of the transparency only its highest bit is left.
static u32 make_pixel_5551(s_parts parts, u8 alpha)
{
	return parts.blue >> 3 | parts.green >> 3 << 5 | parts.red >> 3 << 10 | (u32)alpha >> 7 << 15;
}

static const s_color_format k_format = { make_pixel_5551, 2, 1, 1 };

// Converts two rows.
// Stands for 0x3f2cd0.
void rgba5551_mmx(u32 fours)
{
	convert_color_rows(&k_format, fours, 0);
}

// Converts two rows that begin with an odd column. As in the original the second row does not take the transparency at alpha_2 but goes on with
// that of the first row; `alpha` then stays where it was, and alpha_2 becomes the place after both rows.
// Stands for 0x3f2f30.
void rgba5551_odd_mmx(u32 fours)
{
	u8 *alpha = g_place.alpha;

	g_place.alpha_2 = alpha + fours * 4;
	convert_color_rows(&k_format, fours, 1);
	g_place.alpha = alpha;
}
