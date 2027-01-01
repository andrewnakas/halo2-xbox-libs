// The fast converters for both formats with 32 bits for each pixel that write no transparency: those without colors, and those that double the
// width of the picture.
//
// The C version of src/bink/convert_shared32_mmx.asm.
#include "convert_32.h"

#define k_gray_to_32 0x010101    // puts a level into red, green and blue

static const s_color_format k_wide_format = { make_pixel_32, 4, 2, 0 };

// Gives the gray pixel of a brightness: its level in all three parts.
static u32 gray_pixel(u8 brightness)
{
	u32 level = level_of(brightness, k_scale, k_scale_point);

	return (level > k_highest_level ? k_highest_level : level) * k_gray_to_32;
}

// Converts two rows without colors. The original takes 8 pixels at a time, so `fours` is even there.
// Stands for 0x3f50e0.
void gray_32_mmx(u32 fours)
{
	convert_gray_rows(gray_pixel, 4, 1, fours);
}

// Doubles each gray pixel in two rows. The original needs an even number of groups of four.
// Stands for 0x3f4980.
void wide_gray_32_mmx(u32 fours)
{
	convert_gray_rows(gray_pixel, 4, 2, fours);
}

// Converts two rows with colors, doubled in width.
// Stands for 0x3f4b40.
void wide_32_mmx(u32 fours)
{
	convert_color_rows(&k_wide_format, fours, 0);
}

// Doubles each color pixel in two rows starting at an odd column.
// Stands for 0x3f4dc0.
void wide_odd_32_mmx(u32 fours)
{
	convert_color_rows(&k_wide_format, fours, 1);
}
