// The converters of the movie player for surfaces with 32 bits for each pixel, with transparency in the upper 8. Those "without
// colors" make a gray picture from the brightness alone. In the slow converters `x` is the place in the row and `count` the
// number of pixels; the fast ones take the number of groups of four pixels, `fours`. convert_body.h has their common parts.
// movie_copy_part (movie.c) calls the last two functions here if the surface has this format and transparency was decoded.
//
// Not all of them bring the transparency along, as in the original: the fast converters without colors and those that double the
// width are shared with rgb32. They write 0 for the transparency, which is fully transparent, and leave the pointers to it where
// they are, so that the slow pixels after them get the transparency of another place.
// @flags /O2
#define PIXEL u32
#define GRAY(from, alpha) g_gray_32[*from++] | *alpha++ << 24
#define LUMA_TYPE u32 *
#define LUMA(from) g_light_32[*from++]
#define COLOR_ONCE(y, b, g, r, alpha) ((*alpha << 8 | y[r]) << 8 | y[g]) << 8 | y[b]
#define NEXT_ALPHA(alpha) alpha++;
#define COLOR(y, b, g, r, alpha) COLOR_ONCE(y, b, g, r, alpha++)
#include "convert_body.h"

#pragma code_seg("BINK32A")

// Writes one gray row at double width with alpha in the high byte.
// @retail 0x3ee160
static void rgba32_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Writes two gray rows at double width with alpha in the high byte.
// @retail 0x3ee1d0
static u32 rgba32_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// Writes one gray row at double height with alpha in the high byte.
// @retail 0x3ee290
static void rgba32_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Writes two gray rows at double height with alpha in the high byte.
// @retail 0x3ee300
static u32 rgba32_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// Writes one gray row at twice the width and height with alpha in the high byte.
// @retail 0x3ee3c0
static void rgba32_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Writes two gray rows at twice the width and height with alpha in the high byte.
// @retail 0x3ee450
static u32 rgba32_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// Writes one color row at double width with alpha in the high byte.
// @retail 0x3ee550
static void rgba32_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Writes two color rows at double width with alpha in the high byte.
// @retail 0x3ee630
static u32 rgba32_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// Writes one color row at double height with alpha in the high byte.
// @retail 0x3ee760
static void rgba32_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Writes two color rows at double height with alpha in the high byte.
// @retail 0x3ee850
static u32 rgba32_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// Writes one color row at twice the width and height with alpha in the high byte.
// @retail 0x3ee990
static void rgba32_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Writes two color rows at twice the width and height with alpha in the high byte.
// @retail 0x3eea90
static u32 rgba32_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// Converts a grayscale row to 32-bit RGBA with alpha in the high byte. The pointers advance after each store.
// @retail 0x3eec00
static void rgba32_gray_row(u32 x, u32 count)
{
	while (count)
	{
		*(PIXEL *)TO = *ALPHA << 24 | g_gray_32[*FROM];
		ALPHA++;
		FROM++;
		TO += sizeof(PIXEL);
		count--;
	}
}

// Writes two gray rows with alpha in the high byte.
// @retail 0x3eec70
static u32 rgba32_gray_rows(u32 count, u32 x)
{
	u32 left = count;

	do
	{
		*(PIXEL *)TO = *ALPHA << 24 | g_gray_32[*FROM];
		ALPHA++;
		FROM++;
		*(PIXEL *)TO_2 = *ALPHA_2 << 24 | g_gray_32[*FROM_2];
		ALPHA_2++;
		FROM_2++;
		TO += sizeof(PIXEL);
		TO_2 += sizeof(PIXEL);
	} while (--left);
	return x + count;
}

// Writes one color row with alpha in the high byte.
// @retail 0x3eed30
static void rgba32_color_row(u32 x, u32 count)
{
	COLOR_ROW_ONCE
}

// Writes two color rows with alpha in the high byte.
// @retail 0x3eee10
static u32 rgba32_color_rows(u32 count, u32 x)
{
	COLOR_ROWS_ONCE
}

// The first two fast converters, with MMX, in convert_rgba32_mmx.asm. The others are those that both formats with 32 bits share, see
// convert_body.h.

// Converts two rows with colors, 4 pixels at a time.
// @retail 0x3eeff0
void __stdcall rgba32_mmx(u32 fours);

// Converts two rows with colors that begin with an odd column, 4 pixels at a time.
// @retail 0x3ef290
void __stdcall rgba32_odd_mmx(u32 fours);

#pragma data_seg("BINKDATA")
static s_converter g_rgba32_converter =
{
	sizeof(PIXEL),                             // pixel_size
	{ k_four_pixels, rgba32_mmx },             // color
	{ k_four_pixels, rgba32_odd_mmx },         // color_odd
	{ k_eight_pixels, gray_32_mmx },           // gray
	{ k_four_pixels, wide_32_mmx },            // wide
	{ k_four_pixels, wide_odd_32_mmx },        // wide_odd
	{ k_eight_pixels, wide_gray_32_mmx },      // wide_gray
	{ 0 },                                     // trials
	{ rgba32_color_row, rgba32_color_rows, rgba32_gray_row, rgba32_gray_rows },  // plain
	{ rgba32_color_row_wide, rgba32_color_rows_wide, rgba32_gray_row_wide, rgba32_gray_rows_wide },  // twice_wide
	{ rgba32_color_row_high, rgba32_color_rows_high, rgba32_gray_row_high, rgba32_gray_rows_high },  // twice_high
	{ rgba32_color_row_both, rgba32_color_rows_both, rgba32_gray_row_both, rgba32_gray_rows_both },  // twice_both
};
#pragma data_seg()

// Copies a rectangle to 32-bit RGBA, dropping source alpha in grayscale and double-width MMX conversions.
// @retail 0x3eef40
void __stdcall movie_copy_picture_rgba32(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgba32_converter)
}

// Copies changed blocks and edges to 32-bit RGBA, dropping
// source alpha in grayscale and double-width MMX conversions.
// @retail 0x3eef90
void __stdcall movie_copy_blocks_rgba32(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgba32_converter)
}
