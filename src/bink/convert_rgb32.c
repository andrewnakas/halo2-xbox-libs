// The converters of the movie player for surfaces with 32 bits for each pixel, without transparency.
// @flags /O2
#define PIXEL u32
#define GRAY(from, alpha) g_gray_32[*from++]
#define LUMA_TYPE u32 *
#define LUMA(from) g_light_32[*from++]
#define COLOR(y, b, g, r, alpha) (y[r] << 8 | y[g]) << 8 | y[b]
#include "convert_body.h"

#pragma code_seg("BINK32")

// One row without colors, doubled in width.
// @retail 0x3ecfc0
static void rgb32_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Two rows without colors, doubled in width.
// @retail 0x3ed010
static u32 rgb32_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// One row without colors, doubled in height.
// @retail 0x3ed0a0
static void rgb32_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Two rows without colors, doubled in height.
// @retail 0x3ed100
static u32 rgb32_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// One row without colors, doubled in width and height.
// @retail 0x3ed1a0
static void rgb32_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Two rows without colors, doubled in width and height.
// @retail 0x3ed210
static u32 rgb32_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// One row with colors, doubled in width.
// @retail 0x3ed2e0
static void rgb32_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Two rows with colors, doubled in width.
// @retail 0x3ed3b0
static u32 rgb32_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// One row with colors, doubled in height.
// @retail 0x3ed4b0
static void rgb32_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Two rows with colors, doubled in height.
// @retail 0x3ed580
static u32 rgb32_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// One row with colors, doubled in width and height.
// @retail 0x3ed6a0
static void rgb32_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Two rows with colors, doubled in width and height.
// @retail 0x3ed790
static u32 rgb32_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// One row without colors.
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

// Two rows without colors.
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

// One row with colors.
// @retail 0x3ed9c0
static void rgb32_color_row(u32 x, u32 count)
{
	COLOR_ROW(PUT, 1)
}

// Two rows with colors.
// @retail 0x3eda80
static u32 rgb32_color_rows(u32 count, u32 x)
{
	COLOR_ROWS(PUT, 1)
}

// in assembly, see the .asm files
// @retail 0x3edc20
void __stdcall rgb32_mmx(u32 count);
// @retail 0x3ede70
void __stdcall rgb32_odd_mmx(u32 count);
// @retail 0x3f4980
void __stdcall wide_gray_32_mmx(u32 count);
// @retail 0x3f4b40
void __stdcall wide_32_mmx(u32 count);
// @retail 0x3f4dc0
void __stdcall wide_odd_32_mmx(u32 count);
// @retail 0x3f50e0
void __stdcall gray_32_mmx(u32 count);

#pragma data_seg("BINKDATA")
static s_converter g_rgb32_converter =
{
	sizeof(PIXEL),
	{ 2, rgb32_mmx },
	{ 2, rgb32_odd_mmx },
	{ 3, gray_32_mmx },
	{ 2, wide_32_mmx },
	{ 2, wide_odd_32_mmx },
	{ 3, wide_gray_32_mmx },
	{ 0 },
	{ rgb32_color_row, rgb32_color_rows, rgb32_gray_row, rgb32_gray_rows },
	{ rgb32_color_row_wide, rgb32_color_rows_wide, rgb32_gray_row_wide, rgb32_gray_rows_wide },
	{ rgb32_color_row_high, rgb32_color_rows_high, rgb32_gray_row_high, rgb32_gray_rows_high },
	{ rgb32_color_row_both, rgb32_color_rows_both, rgb32_gray_row_both, rgb32_gray_rows_both },
};
#pragma data_seg()

// Copies a part of a picture to a surface of this format: 32 bits a pixel.
// @retail 0x3edb70
void __stdcall movie_copy_picture_rgb32(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgb32_converter)
}

// Copies the changed blocks of a part of a picture to a surface of this format: 32 bits a pixel.
// @retail 0x3edbc0
void __stdcall movie_copy_blocks_rgb32(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgb32_converter)
}
