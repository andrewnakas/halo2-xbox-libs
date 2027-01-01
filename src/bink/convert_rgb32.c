// The converters of the movie player for surfaces with 32 bits for each pixel, without transparency: red, green and blue have 8
// bits each, the upper 8 are 0. convert_body.h explains the two kinds of converters, slow and fast, and has their common parts.
// movie_copy_part (movie.c) calls the last two functions here, also for a surface with transparency if none was decoded.
// @flags /O2
#define PIXEL u32
#define GRAY(from, alpha) g_gray_32[*from++]
#define LUMA_TYPE u32 *
#define LUMA(from) g_light_32[*from++]
#define COLOR(y, b, g, r, alpha) (y[r] << 8 | y[g]) << 8 | y[b]
#include "convert_body.h"

#pragma code_seg("BINK32")

// Writes one gray row at double width with a zero high byte.
// @retail 0x3ecfc0
static void rgb32_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Writes two gray rows at double width with a zero high byte.
// @retail 0x3ed010
static u32 rgb32_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// Writes one gray row at double height with a zero high byte.
// @retail 0x3ed0a0
static void rgb32_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Writes two gray rows at double height with a zero high byte.
// @retail 0x3ed100
static u32 rgb32_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// Writes one gray row at twice the width and height with a zero high byte.
// @retail 0x3ed1a0
static void rgb32_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Writes two gray rows at twice the width and height with a zero high byte.
// @retail 0x3ed210
static u32 rgb32_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// Writes one color row at double width with a zero high byte.
// @retail 0x3ed2e0
static void rgb32_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Writes two color rows at double width with a zero high byte.
// @retail 0x3ed3b0
static u32 rgb32_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// Writes one color row at double height with a zero high byte.
// @retail 0x3ed4b0
static void rgb32_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Writes two color rows at double height with a zero high byte.
// @retail 0x3ed580
static u32 rgb32_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// Writes one color row at twice the width and height with a zero high byte.
// @retail 0x3ed6a0
static void rgb32_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Writes two color rows at twice the width and height with a zero high byte.
// @retail 0x3ed790
static u32 rgb32_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// Converts a grayscale row to 32-bit RGB. The pointers advance after each store.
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

// Writes two gray rows with a zero high byte.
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

// Writes one color row with a zero high byte.
// @retail 0x3ed9c0
static void rgb32_color_row(u32 x, u32 count)
{
	COLOR_ROW(PUT, 1)
}

// Writes two color rows with a zero high byte.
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

// Converts a rectangle of the movie to 32-bit RGB with a zero high byte.
// @retail 0x3edb70
void __stdcall movie_copy_picture_rgb32(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgb32_converter)
}

// Converts changed 16 by 16 blocks and uncovered edges to
// 32-bit RGB with a zero high byte. See convert_blocks.
// @retail 0x3edbc0
void __stdcall movie_copy_blocks_rgb32(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgb32_converter)
}
