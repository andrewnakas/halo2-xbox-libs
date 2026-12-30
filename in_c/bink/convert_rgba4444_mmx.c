// The fast converters with colors for pixels with 4 bits for each of transparency, red, green and blue.
//
// The C version of src/bink/convert_rgba4444_mmx.asm.
#include "convert_mmx.h"

// Puts a pixel together, from the lowest bits: blue, green, red, transparency.
static u32 make_pixel_4444(s_parts parts, u8 alpha)
{
	return parts.blue >> 4 | parts.green >> 4 << 4 | parts.red >> 4 << 8 | (u32)alpha >> 4 << 12;
}

static const s_color_format k_format = { make_pixel_4444, 2, 1, 1 };

// Converts two rows.
// Stands for 0x3f17b0.
void rgba4444_mmx(u32 fours)
{
	convert_color_rows(&k_format, fours, 0);
}

// Converts two rows that begin with an odd column.
// Stands for 0x3f1a10.
void rgba4444_odd_mmx(u32 fours)
{
	convert_color_rows(&k_format, fours, 1);
}
