// The converters of the movie player for surfaces with 4 bits for each of transparency, red, green and blue.
// movie_copy_part (movie.c) calls the last two functions here if the surface has this format and transparency was decoded.
//
// Most of them lose the transparency, as in the original: only the fast converters with colors that do not double the width bring
// it along. The other fast ones are shared with rgb16 and write 0, which is fully transparent. The slow ones look it up in
// g_alpha_4444, and those with colors the brightness in g_light_16: nothing fills these two tables, so both are 0. The slow ones
// without colors use g_gray_16, which is filled only once, for the first format: if that was another one with 16 bits, bits of
// its red are where this one has the transparency.
// @flags /O2
#define PIXEL u16
#define GRAY(from, alpha) (u16)(g_gray_16[*from++] | g_alpha_4444[*alpha++])
#define LUMA_TYPE s32
#define LUMA(from) g_light_16[*from++]
#define COLOR_ONCE(y, b, g, r, alpha) (u16)(RED_16(y + r) | GREEN_16(y + g) | BLUE_16(y + b) | g_alpha_4444[*alpha])
#define NEXT_ALPHA(alpha) alpha++;
#define COLOR(y, b, g, r, alpha) COLOR_ONCE(y, b, g, r, alpha++)
#include "convert_body.h"

#pragma code_seg("BINK4444")

// Writes one gray row at double height without source alpha.
// @retail 0x3f0820
static void rgba4444_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Writes two gray rows at double height without source alpha.
// @retail 0x3f0890
static u32 rgba4444_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// Writes one gray row at double width without source alpha.
// @retail 0x3f0970
static void rgba4444_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Writes two gray rows at double width without source alpha.
// @retail 0x3f09e0
static u32 rgba4444_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// Writes one gray row at twice the width and height without source alpha.
// @retail 0x3f0ab0
static void rgba4444_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Writes two gray rows at twice the width and height without source alpha.
// @retail 0x3f0b40
static u32 rgba4444_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// Writes one color row at double height with zero luma and no source alpha.
// @retail 0x3f0c50
static void rgba4444_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Writes two color rows at double height with zero luma and no source alpha.
// @retail 0x3f0d40
static u32 rgba4444_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// Writes one color row at double width with zero luma and no source alpha.
// @retail 0x3f0ea0
static void rgba4444_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Writes two color rows at double width with zero luma and no source alpha.
// @retail 0x3f0f90
static u32 rgba4444_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// Writes one color row at twice the width and height with zero luma and no source alpha.
// @retail 0x3f10f0
static void rgba4444_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Writes two color rows at twice the width and height with zero luma and no source alpha.
// @retail 0x3f1200
static u32 rgba4444_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// Writes one gray row without source alpha.
// @retail 0x3f13a0
static void rgba4444_gray_row(u32 x, u32 count)
{
	GRAY_ROW(PUT, 1)
}

// Writes two gray rows without source alpha.
// @retail 0x3f1400
static u32 rgba4444_gray_rows(u32 count, u32 x)
{
	GRAY_ROWS(PUT, 1)
}

// Writes one color row with zero luma and no source alpha.
// @retail 0x3f14c0
static void rgba4444_color_row(u32 x, u32 count)
{
	COLOR_ROW_ONCE
}

// Writes two color rows with zero luma and no source alpha.
// @retail 0x3f15b0
static u32 rgba4444_color_rows(u32 count, u32 x)
{
	COLOR_ROWS_ONCE
}

// The first two fast converters, with MMX, in convert_rgba4444_mmx.asm. The others are those that all formats with 16 bits share, see
// convert_body.h.

// Converts two rows with colors, 4 pixels at a time.
// @retail 0x3f17b0
void __stdcall rgba4444_mmx(u32 fours);

// Converts two rows with colors that begin with an odd column, 4 pixels at a time.
// @retail 0x3f1a10
void __stdcall rgba4444_odd_mmx(u32 fours);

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

// Copies a rectangle to RGBA4444, retaining source alpha only in MMX color conversions at normal width.
// @retail 0x3f1700
void __stdcall movie_copy_picture_rgba4444(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgba4444_converter)
}

// Copies changed blocks and edges to RGBA4444, retaining
// source alpha only in MMX color conversions at normal width.
// @retail 0x3f1750
void __stdcall movie_copy_blocks_rgba4444(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgba4444_converter)
}
