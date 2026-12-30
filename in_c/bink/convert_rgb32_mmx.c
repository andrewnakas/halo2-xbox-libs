// The fast converters with colors for 32 bits for each pixel without transparency. The highest byte of a pixel is 0.
//
// The C version of src/bink/convert_rgb32_mmx.asm.
#include "convert_32.h"

static const s_color_format k_format = { make_pixel_32, 4, 1, 0 };

// Converts two rows.
// Stands for 0x3edc20.
void rgb32_mmx(u32 fours)
{
	convert_color_rows(&k_format, fours, 0);
}

// Converts two rows that begin with an odd column.
// Stands for 0x3ede70.
void rgb32_odd_mmx(u32 fours)
{
	convert_color_rows(&k_format, fours, 1);
}
