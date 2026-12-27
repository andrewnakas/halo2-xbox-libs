// The converters of the movie player for surfaces with 16 bits for each pixel, without transparency.
// @flags /O2
#define PIXEL u16
#define GRAY(from, alpha) (u16)g_gray_16[*from++]
#define LUMA_TYPE s32
#define LUMA(from) g_light_16[*from++]
#define COLOR(y, b, g, r, alpha) (u16)(g_red_16[y + r] | g_green_16[y + g] | g_blue_16[y + b])
#include "convert_body.h"

#pragma code_seg("BINK16")

// One row without colors, doubled in height.
// @retail 0x3ef5c0
static void rgb16_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Two rows without colors, doubled in height.
// @retail 0x3ef620
static u32 rgb16_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// One row without colors, doubled in width.
// @retail 0x3ef6c0
static void rgb16_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Two rows without colors, doubled in width.
// @retail 0x3ef710
static u32 rgb16_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// One row without colors, doubled in width and height.
// @retail 0x3ef7a0
static void rgb16_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Two rows without colors, doubled in width and height.
// @retail 0x3ef810
static u32 rgb16_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// One row with colors, doubled in height.
// @retail 0x3ef8f0
static void rgb16_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Two rows with colors, doubled in height.
// @retail 0x3ef9d0
static u32 rgb16_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// One row with colors, doubled in width.
// @retail 0x3efb00
static void rgb16_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Two rows with colors, doubled in width.
// @retail 0x3efbe0
static u32 rgb16_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// One row with colors, doubled in width and height.
// @retail 0x3efd10
static void rgb16_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Two rows with colors, doubled in width and height.
// @retail 0x3efe10
static u32 rgb16_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// One row without colors.
// @retail 0x3eff80
static void rgb16_gray_row(u32 x, u32 count)
{
	GRAY_ROW(PUT, 1)
}

// Two rows without colors.
// @retail 0x3effd0
static u32 rgb16_gray_rows(u32 count, u32 x)
{
	GRAY_ROWS(PUT, 1)
}

// One row with colors.
// @retail 0x3f0050
static void rgb16_color_row(u32 x, u32 count)
{
	COLOR_ROW(PUT, 1)
}

// Two rows with colors.
// @retail 0x3f0120
static u32 rgb16_color_rows(u32 count, u32 x)
{
	COLOR_ROWS(PUT, 1)
}

// in assembly, see the .asm files
// @retail 0x3f02e0
void __stdcall rgb16_mmx(u32 count);
// @retail 0x3f0530
void __stdcall rgb16_odd_mmx(u32 count);
// @retail 0x3f40e0
void __stdcall wide_gray_16_mmx(u32 count);
// @retail 0x3f4220
void __stdcall wide_16_mmx(u32 count);
// @retail 0x3f4480
void __stdcall wide_odd_16_mmx(u32 count);
// @retail 0x3f4780
void __stdcall gray_16_mmx(u32 count);
// @retail 0x3f4890
void __stdcall gray_16_table(u32 count);      // nothing calls it

#pragma data_seg("BINKDATA")
static s_converter g_rgb16_converter =
{
	sizeof(PIXEL),
	{ 2, rgb16_mmx },
	{ 2, rgb16_odd_mmx },
	{ 3, gray_16_mmx },
	{ 2, wide_16_mmx },
	{ 2, wide_odd_16_mmx },
	{ 3, wide_gray_16_mmx },
	{ 0 },
	{ rgb16_color_row, rgb16_color_rows, rgb16_gray_row, rgb16_gray_rows },
	{ rgb16_color_row_wide, rgb16_color_rows_wide, rgb16_gray_row_wide, rgb16_gray_rows_wide },
	{ rgb16_color_row_high, rgb16_color_rows_high, rgb16_gray_row_high, rgb16_gray_rows_high },
	{ rgb16_color_row_both, rgb16_color_rows_both, rgb16_gray_row_both, rgb16_gray_rows_both },
};
#pragma data_seg()

// Copies a part of a picture to a surface of this format: 16 bits a pixel, in any of the five orders.
// @retail 0x3f0230
void __stdcall movie_copy_picture_rgb16(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgb16_converter)
}

// Copies the changed blocks of a part of a picture to a surface of this format: 16 bits a pixel, in any of the five orders.
// @retail 0x3f0280
void __stdcall movie_copy_blocks_rgb16(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgb16_converter)
}
