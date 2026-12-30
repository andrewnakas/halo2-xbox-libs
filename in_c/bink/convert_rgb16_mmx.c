// The fast converters with colors for 16 bits for each pixel without transparency.
//
// The C version of src/bink/convert_rgb16_mmx.asm.
#include "convert_16.h"

static const s_color_format k_format = { make_pixel_16, 2, 1, 0 };

// Converts two rows.
// Stands for 0x3f02e0.
void rgb16_mmx(u32 fours)
{
	convert_color_rows(&k_format, fours, 0);
}

// Converts two rows that begin with an odd column.
// Stands for 0x3f0530.
void rgb16_odd_mmx(u32 fours)
{
	convert_color_rows(&k_format, fours, 1);
}
