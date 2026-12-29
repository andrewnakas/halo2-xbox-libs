// The converters of the movie player for surfaces with 4 bits for each of transparency, red, green and blue.
//
// As in the original only the fast converters with colors in the width of the picture bring the transparency along. The slow ones
// look it up in g_alpha_4444, and those with colors the brightness in g_light_16: nothing fills these two tables, so both are 0.
// The other fast ones are shared with rgb16 and write 0 for the transparency.
// @flags /O2
#define PIXEL u16
#define GRAY(from, alpha) (u16)(g_gray_16[*from++] | g_alpha_4444[*alpha++])
#define LUMA_TYPE s32
#define LUMA(from) g_light_16[*from++]
#define COLOR_ONCE(y, b, g, r, alpha) (u16)(g_red_16[y + r] | g_green_16[y + g] | g_blue_16[y + b] | g_alpha_4444[*alpha])
#define NEXT_ALPHA(alpha) alpha++;
#define COLOR(y, b, g, r, alpha) COLOR_ONCE(y, b, g, r, alpha++)
#include "convert_body.h"

#pragma code_seg("BINK4444")

// One row without colors, doubled in height.
// @retail 0x3f0820
static void rgba4444_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Two rows without colors, doubled in height.
// @retail 0x3f0890
static u32 rgba4444_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// One row without colors, doubled in width.
// @retail 0x3f0970
static void rgba4444_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Two rows without colors, doubled in width.
// @retail 0x3f09e0
static u32 rgba4444_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// One row without colors, doubled in width and height.
// @retail 0x3f0ab0
static void rgba4444_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Two rows without colors, doubled in width and height.
// @retail 0x3f0b40
static u32 rgba4444_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// One row with colors, doubled in height.
// @retail 0x3f0c50
static void rgba4444_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Two rows with colors, doubled in height.
// @retail 0x3f0d40
static u32 rgba4444_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// One row with colors, doubled in width.
// @retail 0x3f0ea0
static void rgba4444_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Two rows with colors, doubled in width.
// @retail 0x3f0f90
static u32 rgba4444_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// One row with colors, doubled in width and height.
// @retail 0x3f10f0
static void rgba4444_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Two rows with colors, doubled in width and height.
// @retail 0x3f1200
static u32 rgba4444_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// One row without colors.
// @retail 0x3f13a0
static void rgba4444_gray_row(u32 x, u32 count)
{
	GRAY_ROW(PUT, 1)
}

// Two rows without colors.
// @retail 0x3f1400
static u32 rgba4444_gray_rows(u32 count, u32 x)
{
	GRAY_ROWS(PUT, 1)
}

// One row with colors.
// @retail 0x3f14c0
static void rgba4444_color_row(u32 x, u32 count)
{
	COLOR_ROW_ONCE
}

// Two rows with colors.
// @retail 0x3f15b0
static u32 rgba4444_color_rows(u32 count, u32 x)
{
	COLOR_ROWS_ONCE
}

// The fast converters, with MMX: the first two in convert_rgba4444_mmx.asm, the others, which all formats with 16 bits share, in
// convert_shared16_mmx.asm.

// Two rows with colors, 4 pixels at a time.
// @retail 0x3f17b0
void __stdcall rgba4444_mmx(u32 fours);

// The same for rows that begin with an odd column.
// @retail 0x3f1a10
void __stdcall rgba4444_odd_mmx(u32 fours);

// Two rows without colors, doubled in width, 8 pixels at a time.
// @retail 0x3f40e0
void __stdcall wide_gray_16_mmx(u32 fours);

// Two rows with colors, doubled in width, 4 pixels at a time.
// @retail 0x3f4220
void __stdcall wide_16_mmx(u32 fours);

// The same for rows that begin with an odd column.
// @retail 0x3f4480
void __stdcall wide_odd_16_mmx(u32 fours);

// Two rows without colors, 8 pixels at a time.
// @retail 0x3f4780
void __stdcall gray_16_mmx(u32 fours);

#pragma data_seg("BINKDATA")
static s_converter g_rgba4444_converter =
{
	sizeof(PIXEL),                             // pixel_size
	{ k_four_pixels, rgba4444_mmx },           // color
	{ k_four_pixels, rgba4444_odd_mmx },       // color_odd
	{ k_eight_pixels, gray_16_mmx },           // gray
	{ k_four_pixels, wide_16_mmx },            // wide
	{ k_four_pixels, wide_odd_16_mmx },        // wide_odd
	{ k_eight_pixels, wide_gray_16_mmx },      // wide_gray
	{ 0 },                                     // trials
	{ rgba4444_color_row, rgba4444_color_rows, rgba4444_gray_row, rgba4444_gray_rows },  // plain
	{ rgba4444_color_row_wide, rgba4444_color_rows_wide, rgba4444_gray_row_wide, rgba4444_gray_rows_wide },  // twice_wide
	{ rgba4444_color_row_high, rgba4444_color_rows_high, rgba4444_gray_row_high, rgba4444_gray_rows_high },  // twice_high
	{ rgba4444_color_row_both, rgba4444_color_rows_both, rgba4444_gray_row_both, rgba4444_gray_rows_both },  // twice_both
};
#pragma data_seg()

// Copies a part of a picture to a surface of this format.
// @retail 0x3f1700
void __stdcall movie_copy_picture_rgba4444(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgba4444_converter)
}

// Copies the blocks that changed in a part of a picture to a surface of this format, and the edges that whole blocks do not cover,
// see convert_blocks.
// @retail 0x3f1750
void __stdcall movie_copy_blocks_rgba4444(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgba4444_converter)
}
