// The converters of the movie player for surfaces with 32 bits for each pixel, with transparency in the upper 8.
// @flags /O2
#define PIXEL u32
#define GRAY(from, alpha) g_gray_32[*from++] | *alpha++ << 24
#define LUMA_TYPE u32 *
#define LUMA(from) g_light_32[*from++]
#define COLOR(y, b, g, r, alpha) ((*alpha++ << 8 | y[r]) << 8 | y[g]) << 8 | y[b]
#define COLOR_ONCE(y, b, g, r, alpha) ((*alpha << 8 | y[r]) << 8 | y[g]) << 8 | y[b]
#define NEXT_ALPHA(alpha) alpha++;
#include "convert_body.h"

#pragma code_seg("BINK32A")

// One row without colors, doubled in width.
// @retail 0x3ee160
static void rgba32_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Two rows without colors, doubled in width.
// @retail 0x3ee1d0
static u32 rgba32_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// One row without colors, doubled in height.
// @retail 0x3ee290
static void rgba32_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Two rows without colors, doubled in height.
// @retail 0x3ee300
static u32 rgba32_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// One row without colors, doubled in width and height.
// @retail 0x3ee3c0
static void rgba32_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Two rows without colors, doubled in width and height.
// @retail 0x3ee450
static u32 rgba32_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// One row with colors, doubled in width.
// @retail 0x3ee550
static void rgba32_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Two rows with colors, doubled in width.
// @retail 0x3ee630
static u32 rgba32_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// One row with colors, doubled in height.
// @retail 0x3ee760
static void rgba32_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Two rows with colors, doubled in height.
// @retail 0x3ee850
static u32 rgba32_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// One row with colors, doubled in width and height.
// @retail 0x3ee990
static void rgba32_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Two rows with colors, doubled in width and height.
// @retail 0x3eea90
static u32 rgba32_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// One row without colors.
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

// Two rows without colors.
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

// One row with colors.
// @retail 0x3eed30
static void rgba32_color_row(u32 x, u32 count)
{
	COLOR_ROW_ONCE
}

// Two rows with colors.
// @retail 0x3eee10
static u32 rgba32_color_rows(u32 count, u32 x)
{
	COLOR_ROWS_ONCE
}

// in assembly, see the .asm files
// @retail 0x3eeff0
void __stdcall rgba32_mmx(u32 count);
// @retail 0x3ef290
void __stdcall rgba32_odd_mmx(u32 count);
// @retail 0x3f4980
void __stdcall wide_gray_32_mmx(u32 count);
// @retail 0x3f4b40
void __stdcall wide_32_mmx(u32 count);
// @retail 0x3f4dc0
void __stdcall wide_odd_32_mmx(u32 count);
// @retail 0x3f50e0
void __stdcall gray_32_mmx(u32 count);

#pragma data_seg("BINKDATA")
static s_converter g_rgba32_converter =
{
	sizeof(PIXEL),
	{ 2, rgba32_mmx },
	{ 2, rgba32_odd_mmx },
	{ 3, gray_32_mmx },
	{ 2, wide_32_mmx },
	{ 2, wide_odd_32_mmx },
	{ 3, wide_gray_32_mmx },
	{ 0 },
	{ rgba32_color_row, rgba32_color_rows, rgba32_gray_row, rgba32_gray_rows },
	{ rgba32_color_row_wide, rgba32_color_rows_wide, rgba32_gray_row_wide, rgba32_gray_rows_wide },
	{ rgba32_color_row_high, rgba32_color_rows_high, rgba32_gray_row_high, rgba32_gray_rows_high },
	{ rgba32_color_row_both, rgba32_color_rows_both, rgba32_gray_row_both, rgba32_gray_rows_both },
};
#pragma data_seg()

// Copies a part of a picture to a surface of this format: 32 bits a pixel, transparency in the upper 8.
// @retail 0x3eef40
void __stdcall movie_copy_picture_rgba32(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgba32_converter)
}

// Copies the changed blocks of a part of a picture to a surface of this format: 32 bits a pixel, transparency in the upper
// 8.
// @retail 0x3eef90
void __stdcall movie_copy_blocks_rgba32(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgba32_converter)
}
