// The converters of the movie player for surfaces of the kind YUY2: two pixels share four bytes, brightness, color
// difference, brightness, color difference. Nothing is computed, only the order of the bytes changes; all counts are even.
// @flags /O2
#define PIXEL u32                  // two pixels
#include "convert_body.h"

#pragma code_seg("BINKYUY2")

#define k_colors 0xff00ff00          // the color differences in two pixels
#define k_no_colors 0x80008000       // and their values for gray

#define BOTH_PIXELS(y) ((y) << 16 | (y))   // the same brightness for both pixels

#define PUT_PAIRS(to, a, b) \
	*(PIXEL *)(to) = (a); \
	*(PIXEL *)((to) + 4) = (b); \
	*(PIXEL *)((to) + PITCH) = (a); \
	*(PIXEL *)((to) + PITCH + 4) = (b);

// One row without colors, doubled in width and height.
// @retail 0x3f3220
static void yuy2_gray_row_both(u32 x, u32 count)
{
	u32 a, b;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		a = BOTH_PIXELS(FROM[0]) | k_no_colors;
		b = BOTH_PIXELS(FROM[1]) | k_no_colors;
		PUT_PAIRS(TO, a, b)
		FROM += 2;
		TO += 8;
	}
}

// Two rows without colors, doubled in width and height.
// @retail 0x3f32b0
static u32 yuy2_gray_rows_both(u32 count, u32 x)
{
	u32 a, b;
	s32 left = count;

	do
	{
		a = BOTH_PIXELS(FROM[0]) | k_no_colors;
		b = BOTH_PIXELS(FROM[1]) | k_no_colors;
		PUT_PAIRS(TO, a, b)
		a = BOTH_PIXELS(FROM_2[0]) | k_no_colors;
		b = BOTH_PIXELS(FROM_2[1]) | k_no_colors;
		PUT_PAIRS(TO_2, a, b)
		FROM += 2;
		FROM_2 += 2;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

// One row without colors, doubled in width.
// @retail 0x3f33c0
static void yuy2_gray_row_wide(u32 x, u32 count)
{
	u32 value;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		value = BOTH_PIXELS(FROM[0]) | k_no_colors;
		*(PIXEL *)TO = value;
		value = BOTH_PIXELS(FROM[1]) | k_no_colors;
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		TO += 8;
	}
}

// Two rows without colors, doubled in width.
// @retail 0x3f3430
static u32 yuy2_gray_rows_wide(u32 count, u32 x)
{
	u32 value;
	s32 left = count;

	do
	{
		value = BOTH_PIXELS(FROM[0]) | k_no_colors;
		*(PIXEL *)TO = value;
		value = BOTH_PIXELS(FROM[1]) | k_no_colors;
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		value = BOTH_PIXELS(FROM_2[0]) | k_no_colors;
		*(PIXEL *)TO_2 = value;
		value = BOTH_PIXELS(FROM_2[1]) | k_no_colors;
		FROM_2 += 2;
		*(PIXEL *)(TO_2 + 4) = value;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

#define GRAY_PAIR_ROW(PUT) \
	u32 value; \
	s32 left = count; \
\
	while ((left -= 2) >= 0) \
	{ \
		value = FROM[1] << 16 | FROM[0] | k_no_colors; \
		FROM += 2; \
		PUT(TO, value) \
		TO += 4; \
	}

#define GRAY_PAIR_ROWS(PUT) \
	u32 value; \
	s32 left = count; \
\
	do \
	{ \
		value = FROM[1] << 16 | FROM[0] | k_no_colors; \
		FROM += 2; \
		PUT(TO, value) \
		value = FROM_2[1] << 16 | FROM_2[0] | k_no_colors; \
		FROM_2 += 2; \
		PUT(TO_2, value) \
		TO += 4; \
		TO_2 += 4; \
	} while ((left -= 2) > 0); \
	return x + count;

// One row without colors, doubled in height.
// @retail 0x3f3500
static void yuy2_gray_row_high(u32 x, u32 count)
{
	GRAY_PAIR_ROW(PUT_HIGH)
}

// Two rows without colors, doubled in height.
// @retail 0x3f3560
static u32 yuy2_gray_rows_high(u32 count, u32 x)
{
	GRAY_PAIR_ROWS(PUT_HIGH)
}

// One row with colors, doubled in width and height.
// @retail 0x3f3610
static void yuy2_color_row_both(u32 x, u32 count)
{
	u32 a, b;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		a = ((*FROM_V << 8 | FROM[0]) << 8 | *FROM_U) << 8 | FROM[0];
		FROM_V++;
		FROM_U++;
		b = FROM[1] << 16 | (a & k_colors) | FROM[1];
		PUT_PAIRS(TO, a, b)
		FROM += 2;
		TO += 8;
	}
}

// Two rows with colors, doubled in width and height.
// @retail 0x3f36d0
static u32 yuy2_color_rows_both(u32 count, u32 x)
{
	u32 a, b, c, d;
	s32 left = count;

	do
	{
		a = ((*FROM_V << 8 | FROM[0]) << 8 | *FROM_U) << 8 | FROM[0];
		FROM_V++;
		FROM_U++;
		b = FROM[1] << 16 | (a & k_colors) | FROM[1];
		PUT_PAIRS(TO, a, b)
		c = FROM_2[0] << 16 | (a & k_colors) | FROM_2[0];
		d = FROM_2[1] << 16 | (b & k_colors) | FROM_2[1];
		PUT_PAIRS(TO_2, c, d)
		FROM += 2;
		FROM_2 += 2;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

// One row with colors, doubled in width.
// @retail 0x3f3800
static void yuy2_color_row_wide(u32 x, u32 count)
{
	u32 value;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		value = ((*FROM_V << 8 | FROM[0]) << 8 | *FROM_U) << 8 | FROM[0];
		FROM_V++;
		FROM_U++;
		*(PIXEL *)TO = value;
		value = FROM[1] << 16 | (value & k_colors) | FROM[1];
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		TO += 8;
	}
}

// Two rows with colors, doubled in width.
// @retail 0x3f38a0
static u32 yuy2_color_rows_wide(u32 count, u32 x)
{
	u32 value;
	s32 left = count;

	do
	{
		value = ((*FROM_V << 8 | FROM[0]) << 8 | *FROM_U) << 8 | FROM[0];
		FROM_V++;
		FROM_U++;
		*(PIXEL *)TO = value;
		value = FROM[1] << 16 | (value & k_colors) | FROM[1];
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		value = FROM_2[0] << 16 | (value & k_colors) | FROM_2[0];
		*(PIXEL *)TO_2 = value;
		value = FROM_2[1] << 16 | (value & k_colors) | FROM_2[1];
		FROM_2 += 2;
		*(PIXEL *)(TO_2 + 4) = value;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

#define COLOR_PAIR_ROW(PUT) \
	u32 value; \
	s32 left = count; \
\
	while ((left -= 2) >= 0) \
	{ \
		value = ((FROM[1] | *FROM_V << 8) << 8 | *FROM_U) << 8 | FROM[0]; \
		FROM_V++; \
		FROM_U++; \
		FROM += 2; \
		PUT(TO, value) \
		TO += 4; \
	}

#define COLOR_PAIR_ROWS(PUT) \
	u32 value; \
	s32 left = count; \
\
	do \
	{ \
		value = ((FROM[1] | *FROM_V << 8) << 8 | *FROM_U) << 8 | FROM[0]; \
		FROM_V++; \
		FROM_U++; \
		FROM += 2; \
		PUT(TO, value) \
		value = FROM_2[1] << 16 | (value & k_colors) | FROM_2[0]; \
		FROM_2 += 2; \
		PUT(TO_2, value) \
		TO += 4; \
		TO_2 += 4; \
	} while ((left -= 2) > 0); \
	return x + count;

// One row with colors, doubled in height.
// @retail 0x3f39a0
static void yuy2_color_row_high(u32 x, u32 count)
{
	COLOR_PAIR_ROW(PUT_HIGH)
}

// Two rows with colors, doubled in height.
// @retail 0x3f3a20
static u32 yuy2_color_rows_high(u32 count, u32 x)
{
	COLOR_PAIR_ROWS(PUT_HIGH)
}

// One row without colors.
// @retail 0x3f3b00
static void yuy2_gray_row(u32 x, u32 count)
{
	GRAY_PAIR_ROW(PUT)
}

// Two rows without colors.
// @retail 0x3f3b50
static u32 yuy2_gray_rows(u32 count, u32 x)
{
	GRAY_PAIR_ROWS(PUT)
}

// One row with colors.
// @retail 0x3f3be0
static void yuy2_color_row(u32 x, u32 count)
{
	COLOR_PAIR_ROW(PUT)
}

// Two rows with colors.
// @retail 0x3f3c50
static u32 yuy2_color_rows(u32 count, u32 x)
{
	COLOR_PAIR_ROWS(PUT)
}

// in assembly, see the .asm files
// @retail 0x3f3df0
void __stdcall yuy2_mmx(u32 count);
// @retail 0x3f3ee0
void __stdcall yuy2_wide_gray_mmx(u32 count);
// @retail 0x3f3f80
void __stdcall yuy2_wide_mmx(u32 count);
// @retail 0x3f4040
void __stdcall yuy2_gray_mmx(u32 count);

#pragma data_seg("BINKDATA")
static s_converter g_yuy2_converter =
{
	2,
	{ 3, yuy2_mmx },
	{ 3, yuy2_mmx },
	{ 2, yuy2_gray_mmx },
	{ 3, yuy2_wide_mmx },
	{ 3, yuy2_wide_mmx },
	{ 2, yuy2_wide_gray_mmx },
	{ 0 },
	{ yuy2_color_row, yuy2_color_rows, yuy2_gray_row, yuy2_gray_rows },
	{ yuy2_color_row_wide, yuy2_color_rows_wide, yuy2_gray_row_wide, yuy2_gray_rows_wide },
	{ yuy2_color_row_high, yuy2_color_rows_high, yuy2_gray_row_high, yuy2_gray_rows_high },
	{ yuy2_color_row_both, yuy2_color_rows_both, yuy2_gray_row_both, yuy2_gray_rows_both },
};
#pragma data_seg()

// Copies a part of a picture to a surface of this format: YUY2. The picture has to start at a whole pair of pixels: an odd
// column is left out.
// @retail 0x3f3d10
void __stdcall movie_copy_picture_yuy2(u8 *to, u32 x, u32 y, s32 pitch, void *planes, u32 from_x, u32 from_y, u32 width, u32 height,
	u32 plane_width, u32 plane_height, void *alpha, u32 flags)
{
	if (((u32)to & 3) == 2)
	{
		x++;
		to = (u8 *)((u32)to & ~3);
	}
	if (x & 1)
	{
		if (from_x & 1)
			from_x++;
		x++;
		width--;
	}
	else if (from_x & 1)
	{
		from_x++;
		width--;
	}
	if (width & 1)
		width--;
	convert_picture(to, x, y, pitch, planes, from_x, from_y, width, height, plane_width, plane_height, flags, alpha, &g_yuy2_converter);
}

// Copies the changed blocks of a part of a picture to a surface of this format: YUY2.
// @retail 0x3f3d90
void __stdcall movie_copy_blocks_yuy2(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_yuy2_converter)
}
