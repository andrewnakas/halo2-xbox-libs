// The fast converters with colors for 32 bits for each pixel with transparency.
//
// The C version of src/bink/convert_rgba32_mmx.asm.
#include "convert_32.h"

static const s_color_format k_format = { make_pixel_32, 4, 1, 1 };

// Converts two rows.
// Stands for 0x3eeff0.
void rgba32_mmx(u32 fours)
{
	convert_color_rows(&k_format, fours, 0);
}

// Converts two rows that begin with an odd column.
// Stands for 0x3ef290.
void rgba32_odd_mmx(u32 fours)
{
	convert_color_rows(&k_format, fours, 1);
}
