// The converters of the movie player for surfaces with 32 bits for each pixel, without transparency: red, green and blue have 8
// bits each, the upper 8 are 0. convert_body.h explains the two kinds of converters, slow and fast, and has their common parts.
// movie_copy_part (movie.c) calls the last two functions here, also for a surface with transparency if the movie has none.
// @flags /O2
#define PIXEL u32
#define GRAY(from, alpha) g_gray_32[*from++]
#define LUMA_TYPE u32 *
#define LUMA(from) g_light_32[*from++]
#define COLOR(y, b, g, r, alpha) (y[r] << 8 | y[g]) << 8 | y[b]
#include "convert_body.h"

#pragma code_seg("BINK32")

// Converts one row without colors, doubled in width.
// @retail 0x3ecfc0
static void rgb32_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Converts two rows without colors, doubled in width.
// @retail 0x3ed010
static u32 rgb32_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// Converts one row without colors, doubled in height.
// @retail 0x3ed0a0
static void rgb32_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Converts two rows without colors, doubled in height.
// @retail 0x3ed100
static u32 rgb32_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// Converts one row without colors, doubled in width and height.
// @retail 0x3ed1a0
static void rgb32_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Converts two rows without colors, doubled in width and height.
// @retail 0x3ed210
static u32 rgb32_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// Converts one row with colors, doubled in width.
// @retail 0x3ed2e0
static void rgb32_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Converts two rows with colors, doubled in width.
// @retail 0x3ed3b0
static u32 rgb32_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// Converts one row with colors, doubled in height.
// @retail 0x3ed4b0
static void rgb32_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Converts two rows with colors, doubled in height.
// @retail 0x3ed580
static u32 rgb32_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// Converts one row with colors, doubled in width and height.
// @retail 0x3ed6a0
static void rgb32_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Converts two rows with colors, doubled in width and height.
// @retail 0x3ed790
static u32 rgb32_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// Converts one row without colors. GRAY_ROW does not fit here, nor GRAY_ROWS in the next function: the pointers move after the store.
// @retail 0x3ed8e0
static void rgb32_gray_row(u32 x, u32 count)
{
	while (count)
	{
		*(PIXEL *)TO = g_gray_32[*FROM];
		FROM++;
		TO += sizeof(PIXEL);
		count--;
	}
}

// Converts two rows without colors.
// @retail 0x3ed930
static u32 rgb32_gray_rows(u32 count, u32 x)
{
	u32 left = count;

	do
	{
		*(PIXEL *)TO = g_gray_32[*FROM];
		FROM++;
		*(PIXEL *)TO_2 = g_gray_32[*FROM_2];
		FROM_2++;
		TO += sizeof(PIXEL);
		TO_2 += sizeof(PIXEL);
	} while (--left);
	return x + count;
}

// Converts one row with colors.
// @retail 0x3ed9c0
static void rgb32_color_row(u32 x, u32 count)
{
	COLOR_ROW(PUT, 1)
}

// Converts two rows with colors.
// @retail 0x3eda80
static u32 rgb32_color_rows(u32 count, u32 x)
{
	COLOR_ROWS(PUT, 1)
}

// The fast converters, with MMX: the first two in convert_rgb32_mmx.asm, the others, which both formats with 32 bits share, in
// convert_shared32_mmx.asm.

// Converts two rows with colors, 4 pixels at a time.
// @retail 0x3edc20
void __stdcall rgb32_mmx(u32 fours);

// Converts two rows with colors that begin with an odd column, 4 pixels at a time.
// @retail 0x3ede70
void __stdcall rgb32_odd_mmx(u32 fours);

// Converts two rows without colors, doubled in width, 8 pixels at a time.
// @retail 0x3f4980
void __stdcall wide_gray_32_mmx(u32 fours);

// Converts two rows with colors, doubled in width, 4 pixels at a time.
// @retail 0x3f4b40
void __stdcall wide_32_mmx(u32 fours);

// Converts two rows with colors that begin with an odd column, doubled in width, 4 pixels at a time.
// @retail 0x3f4dc0
void __stdcall wide_odd_32_mmx(u32 fours);

// Converts two rows without colors, 8 pixels at a time.
// @retail 0x3f50e0
void __stdcall gray_32_mmx(u32 fours);

#pragma data_seg("BINKDATA")
static s_converter g_rgb32_converter =
{
	sizeof(PIXEL),                             // pixel_size
	{ k_four_pixels, rgb32_mmx },              // color
	{ k_four_pixels, rgb32_odd_mmx },          // color_odd
	{ k_eight_pixels, gray_32_mmx },           // gray
	{ k_four_pixels, wide_32_mmx },            // wide
	{ k_four_pixels, wide_odd_32_mmx },        // wide_odd
	{ k_eight_pixels, wide_gray_32_mmx },      // wide_gray
	{ 0 },                                     // trials
	{ rgb32_color_row, rgb32_color_rows, rgb32_gray_row, rgb32_gray_rows },  // plain
	{ rgb32_color_row_wide, rgb32_color_rows_wide, rgb32_gray_row_wide, rgb32_gray_rows_wide },  // twice_wide
	{ rgb32_color_row_high, rgb32_color_rows_high, rgb32_gray_row_high, rgb32_gray_rows_high },  // twice_high
	{ rgb32_color_row_both, rgb32_color_rows_both, rgb32_gray_row_both, rgb32_gray_rows_both },  // twice_both
};
#pragma data_seg()

// Copies a part of a picture to a surface of this format.
// @retail 0x3edb70
void __stdcall movie_copy_picture_rgb32(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgb32_converter)
}

// Copies the blocks that changed in a part of a picture to a surface of this format, and the edges that whole blocks do not cover,
// see convert_blocks.
// @retail 0x3edbc0
void __stdcall movie_copy_blocks_rgb32(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgb32_converter)
}
