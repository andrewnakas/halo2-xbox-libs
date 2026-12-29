// The converters of the movie player for surfaces with one bit of transparency and 5 for each of red, green and blue.
//
// As in the original not all of them bring the transparency along. The fast converters without colors and those that double the
// width are shared with rgb16: they write 0 for it, and leave the pointers to it where they are, so that the slow pixels behind
// them get the transparency of another place. The slow ones with colors take the brightness as 0, because nothing fills
// g_light_16.
// @flags /O2
#define PIXEL u16
#define GRAY(from, alpha) (u16)(g_gray_16[*from++] | (*alpha++ & 0x80) << 8)
#define LUMA_TYPE s32
#define LUMA(from) g_light_16[*from++]
#define COLOR_ONCE(y, b, g, r, alpha) (u16)(g_red_16[y + r] | g_green_16[y + g] | g_blue_16[y + b] | (*alpha & 0x80) << 8)
#define NEXT_ALPHA(alpha) alpha++;
#define COLOR(y, b, g, r, alpha) COLOR_ONCE(y, b, g, r, alpha++)
#include "convert_body.h"

#pragma code_seg("BINK5551")

// One row without colors, doubled in height.
// @retail 0x3f1d00
static void rgba5551_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Two rows without colors, doubled in height.
// @retail 0x3f1d70
static u32 rgba5551_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// One row without colors, doubled in width.
// @retail 0x3f1e50
static void rgba5551_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Two rows without colors, doubled in width.
// @retail 0x3f1ec0
static u32 rgba5551_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// One row without colors, doubled in width and height.
// @retail 0x3f1f90
static void rgba5551_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Two rows without colors, doubled in width and height.
// @retail 0x3f2020
static u32 rgba5551_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// One row with colors, doubled in height.
// @retail 0x3f2130
static void rgba5551_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Two rows with colors, doubled in height.
// @retail 0x3f2220
static u32 rgba5551_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// One row with colors, doubled in width.
// @retail 0x3f23a0
static void rgba5551_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Two rows with colors, doubled in width.
// @retail 0x3f2490
static u32 rgba5551_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// One row with colors, doubled in width and height.
// @retail 0x3f2600
static void rgba5551_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Two rows with colors, doubled in width and height.
// @retail 0x3f2710
static u32 rgba5551_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// One row without colors.
// @retail 0x3f28c0
static void rgba5551_gray_row(u32 x, u32 count)
{
	GRAY_ROW(PUT, 1)
}

// Two rows without colors.
// @retail 0x3f2920
static u32 rgba5551_gray_rows(u32 count, u32 x)
{
	GRAY_ROWS(PUT, 1)
}

// One row with colors.
// @retail 0x3f29d0
static void rgba5551_color_row(u32 x, u32 count)
{
	COLOR_ROW_ONCE
}

// Two rows with colors.
// @retail 0x3f2ac0
static u32 rgba5551_color_rows(u32 count, u32 x)
{
	COLOR_ROWS_ONCE
}

// The fast converters, with MMX: the first two in convert_rgba5551_mmx.asm, the others, which all formats with 16 bits share, in
// convert_shared16_mmx.asm.

// Two rows with colors, 4 pixels at a time.
// @retail 0x3f2cd0
void __stdcall rgba5551_mmx(u32 fours);

// The same for rows that begin with an odd column. As in the original the second row goes on with the transparency of the first
// one.
// @retail 0x3f2f30
void __stdcall rgba5551_odd_mmx(u32 fours);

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
static s_converter g_rgba5551_converter =
{
	sizeof(PIXEL),                             // pixel_size
	{ k_four_pixels, rgba5551_mmx },           // color
	{ k_four_pixels, rgba5551_odd_mmx },       // color_odd
	{ k_eight_pixels, gray_16_mmx },           // gray
	{ k_four_pixels, wide_16_mmx },            // wide
	{ k_four_pixels, wide_odd_16_mmx },        // wide_odd
	{ k_eight_pixels, wide_gray_16_mmx },      // wide_gray
	{ 0 },                                     // trials
	{ rgba5551_color_row, rgba5551_color_rows, rgba5551_gray_row, rgba5551_gray_rows },  // plain
	{ rgba5551_color_row_wide, rgba5551_color_rows_wide, rgba5551_gray_row_wide, rgba5551_gray_rows_wide },  // twice_wide
	{ rgba5551_color_row_high, rgba5551_color_rows_high, rgba5551_gray_row_high, rgba5551_gray_rows_high },  // twice_high
	{ rgba5551_color_row_both, rgba5551_color_rows_both, rgba5551_gray_row_both, rgba5551_gray_rows_both },  // twice_both
};
#pragma data_seg()

// Copies a part of a picture to a surface of this format.
// @retail 0x3f2c20
void __stdcall movie_copy_picture_rgba5551(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgba5551_converter)
}

// Copies the blocks that changed in a part of a picture to a surface of this format, and the edges that whole blocks do not cover,
// see convert_blocks.
// @retail 0x3f2c70
void __stdcall movie_copy_blocks_rgba5551(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgba5551_converter)
}
