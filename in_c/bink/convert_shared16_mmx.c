// The fast converters for all formats with 16 bits for each pixel that have no transparency, or drop it: those without colors, and those that
// double the width of the picture.
//
// The C version of src/bink/convert_shared16_mmx.asm.
#include "convert_16.h"

// convert_set_surface repeats each MMX parameter in four 16-bit words. The masks below select the first copy.
extern u32 g_mmx_gray_to_16[2];    // puts a level into red, green and blue: for 5 bits each it has the bits 0, 5 and 10
extern u32 g_mmx_scale_16[2];      // 65536 times what a brightness counts, so that 235 becomes 31, or 15 for formats with 4 bits
extern u32 g_mmx_top_16[2];        // 0x7fff (largest signed word) minus the highest level
extern u32 g_gray_16[256];         // the pixel of each brightness, for gray_16_table

static const s_color_format k_wide_format = { make_pixel_16, 2, 2, 0 };

// Scale with 16 fractional bits, clamp to the format's maximum, then copy the level into all three colors.
static u32 gray_pixel(u8 brightness)
{
	u32 level = level_of(brightness, g_mmx_scale_16[0] & 0xffff, 16), highest = 0x7fff - (g_mmx_top_16[0] & 0xffff);

	return (level > highest ? highest : level) * (g_mmx_gray_to_16[0] & 0xffff);
}

static u32 gray_pixel_from_table(u8 brightness)
{
	return g_gray_16[brightness];
}

// Converts two rows without colors. The original takes 8 pixels at a time, so `fours` is even there.
// Stands for 0x3f4780.
void gray_16_mmx(u32 fours)
{
	convert_gray_rows(gray_pixel, 2, 1, fours);
}

// Doubles each gray pixel in two rows. The original needs an even number of groups of four.
// Stands for 0x3f40e0.
void wide_gray_16_mmx(u32 fours)
{
	convert_gray_rows(gray_pixel, 2, 2, fours);
}

// Converts two rows with colors, doubled in width.
// Stands for 0x3f4220.
void wide_16_mmx(u32 fours)
{
	convert_color_rows(&k_wide_format, fours, 0);
}

// Doubles each color pixel in two rows starting at an odd column.
// Stands for 0x3f4480.
void wide_odd_16_mmx(u32 fours)
{
	convert_color_rows(&k_wide_format, fours, 1);
}

// Converts two rows without colors, by the table g_gray_16. Only the tests call it.
// Stands for 0x3f4890.
void gray_16_table(u32 fours)
{
	convert_gray_rows(gray_pixel_from_table, 2, 1, fours);
}
