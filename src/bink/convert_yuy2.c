// The converters of the movie player for surfaces of the kind YUY2: two pixels share four bytes, the brightness of the first, U,
// the brightness of the second, V. No color is computed: the bytes of the picture are put into this order, and U and V are 128 for
// gray. A pair cannot be divided: movie_copy_picture_yuy2, at the end, makes all columns and widths even; movie_copy_blocks_yuy2
// expects even columns and width. movie_copy_part (movie.c) scales and clips the part without aligning it.
// @flags /O2
#define PIXEL u32                  // two pixels
#include "convert_body.h"

#pragma code_seg("BINKYUY2")

#define k_colors 0xff00ff00          // the bits of U and V in a pair
#define k_no_colors 0x80008000       // U and V of gray: 128 each

// BOTH_PIXELS repeats a brightness. The gray and color macros take one brightness for a wide pixel or two for a pair.
// PAIR_LIKE takes the colors from another pair.
#define BOTH_PIXELS(y) ((y) << 16 | (y))
#define GRAY_WIDE_PAIR(y) (BOTH_PIXELS(y) | k_no_colors)
#define GRAY_PAIR(y, next_y) ((next_y) << 16 | (y) | k_no_colors)
#define WIDE_PAIR(y, u, v) (((v) << 8 | (y)) << 8 | (u)) << 8 | (y)
#define PAIR(y, u, next_y, v) (((next_y) | (v) << 8) << 8 | (u)) << 8 | (y)
#define PAIR_LIKE(pair, y, next_y) (next_y) << 16 | ((pair) & k_colors) | (y)

// Writes four pixels, and once more in the row below.
#define PUT_PAIRS(to, a, b) \
	*(PIXEL *)(to) = (a); \
	*(PIXEL *)((to) + 4) = (b); \
	*(PIXEL *)((to) + PITCH) = (a); \
	*(PIXEL *)((to) + PITCH + 4) = (b);

// Writes one gray row at twice the width and height with U and V set to 128.
// @retail 0x3f3220
static void yuy2_gray_row_both(u32 x, u32 count)
{
	u32 pair, next;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		pair = GRAY_WIDE_PAIR(FROM[0]);
		next = GRAY_WIDE_PAIR(FROM[1]);
		PUT_PAIRS(TO, pair, next)
		FROM += 2;
		TO += 8;
	}
}

// Writes two gray rows at twice the width and height with U and V set to 128.
// @retail 0x3f32b0
static u32 yuy2_gray_rows_both(u32 count, u32 x)
{
	u32 pair, next;
	s32 left = count;

	do
	{
		pair = GRAY_WIDE_PAIR(FROM[0]);
		next = GRAY_WIDE_PAIR(FROM[1]);
		PUT_PAIRS(TO, pair, next)
		pair = GRAY_WIDE_PAIR(FROM_2[0]);
		next = GRAY_WIDE_PAIR(FROM_2[1]);
		PUT_PAIRS(TO_2, pair, next)
		FROM += 2;
		FROM_2 += 2;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

// Writes one gray row at double width with U and V set to 128.
// @retail 0x3f33c0
static void yuy2_gray_row_wide(u32 x, u32 count)
{
	u32 value;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		value = GRAY_WIDE_PAIR(FROM[0]);
		*(PIXEL *)TO = value;
		value = GRAY_WIDE_PAIR(FROM[1]);
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		TO += 8;
	}
}

// Writes two gray rows at double width with U and V set to 128.
// @retail 0x3f3430
static u32 yuy2_gray_rows_wide(u32 count, u32 x)
{
	u32 value;
	s32 left = count;

	do
	{
		value = GRAY_WIDE_PAIR(FROM[0]);
		*(PIXEL *)TO = value;
		value = GRAY_WIDE_PAIR(FROM[1]);
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		value = GRAY_WIDE_PAIR(FROM_2[0]);
		*(PIXEL *)TO_2 = value;
		value = GRAY_WIDE_PAIR(FROM_2[1]);
		FROM_2 += 2;
		*(PIXEL *)(TO_2 + 4) = value;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

// Convert a row whose width is not doubled. PUT writes once, or once more in the row below.
#define GRAY_PAIR_ROW(PUT) \
	u32 value; \
	s32 left = count; \
\
	while ((left -= 2) >= 0) \
	{ \
		value = GRAY_PAIR(FROM[0], FROM[1]); \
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
		value = GRAY_PAIR(FROM[0], FROM[1]); \
		FROM += 2; \
		PUT(TO, value) \
		value = GRAY_PAIR(FROM_2[0], FROM_2[1]); \
		FROM_2 += 2; \
		PUT(TO_2, value) \
		TO += 4; \
		TO_2 += 4; \
	} while ((left -= 2) > 0); \
	return x + count;

// Writes one gray row at double height with U and V set to 128.
// @retail 0x3f3500
static void yuy2_gray_row_high(u32 x, u32 count)
{
	GRAY_PAIR_ROW(PUT_HIGH)
}

// Writes two gray rows at double height with U and V set to 128.
// @retail 0x3f3560
static u32 yuy2_gray_rows_high(u32 count, u32 x)
{
	GRAY_PAIR_ROWS(PUT_HIGH)
}

// Makes four pixels with colors out of two and writes them, once more in the row below: `pair` from the first, `next` from the second.
#define PUT_TWO_WIDE(pair, next) \
	pair = WIDE_PAIR(FROM[0], *FROM_U, *FROM_V); \
	FROM_V++; \
	FROM_U++; \
	next = PAIR_LIKE(pair, FROM[1], FROM[1]); \
	PUT_PAIRS(TO, pair, next)

// Writes one color row at twice the width and height in whole YUY2 pairs.
// @retail 0x3f3610
static void yuy2_color_row_both(u32 x, u32 count)
{
	u32 pair, next;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		PUT_TWO_WIDE(pair, next)
		FROM += 2;
		TO += 8;
	}
}

// Writes two color rows at twice the width and height in whole YUY2 pairs.
// @retail 0x3f36d0
static u32 yuy2_color_rows_both(u32 count, u32 x)
{
	u32 pair, next, pair_2, next_2;
	s32 left = count;

	do
	{
		PUT_TWO_WIDE(pair, next)
		pair_2 = PAIR_LIKE(pair, FROM_2[0], FROM_2[0]);
		next_2 = PAIR_LIKE(next, FROM_2[1], FROM_2[1]);
		PUT_PAIRS(TO_2, pair_2, next_2)
		FROM += 2;
		FROM_2 += 2;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

// Writes one color row at double width in whole YUY2 pairs.
// @retail 0x3f3800
static void yuy2_color_row_wide(u32 x, u32 count)
{
	u32 value;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		value = WIDE_PAIR(FROM[0], *FROM_U, *FROM_V);
		FROM_V++;
		FROM_U++;
		*(PIXEL *)TO = value;
		value = PAIR_LIKE(value, FROM[1], FROM[1]);
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		TO += 8;
	}
}

// Writes two color rows at double width in whole YUY2 pairs.
// @retail 0x3f38a0
static u32 yuy2_color_rows_wide(u32 count, u32 x)
{
	u32 value;
	s32 left = count;

	do
	{
		value = WIDE_PAIR(FROM[0], *FROM_U, *FROM_V);
		FROM_V++;
		FROM_U++;
		*(PIXEL *)TO = value;
		value = PAIR_LIKE(value, FROM[1], FROM[1]);
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		value = PAIR_LIKE(value, FROM_2[0], FROM_2[0]);
		*(PIXEL *)TO_2 = value;
		value = PAIR_LIKE(value, FROM_2[1], FROM_2[1]);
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
		value = PAIR(FROM[0], *FROM_U, FROM[1], *FROM_V); \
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
		value = PAIR(FROM[0], *FROM_U, FROM[1], *FROM_V); \
		FROM_V++; \
		FROM_U++; \
		FROM += 2; \
		PUT(TO, value) \
		value = PAIR_LIKE(value, FROM_2[0], FROM_2[1]); \
		FROM_2 += 2; \
		PUT(TO_2, value) \
		TO += 4; \
		TO_2 += 4; \
	} while ((left -= 2) > 0); \
	return x + count;

// Writes one color row at double height in whole YUY2 pairs.
// @retail 0x3f39a0
static void yuy2_color_row_high(u32 x, u32 count)
{
	COLOR_PAIR_ROW(PUT_HIGH)
}

// Writes two color rows at double height in whole YUY2 pairs.
// @retail 0x3f3a20
static u32 yuy2_color_rows_high(u32 count, u32 x)
{
	COLOR_PAIR_ROWS(PUT_HIGH)
}

// Converts a grayscale row to YUY2 pixel pairs.
// @retail 0x3f3b00
static void yuy2_gray_row(u32 x, u32 count)
{
	GRAY_PAIR_ROW(PUT)
}

// Writes two gray rows with U and V set to 128.
// @retail 0x3f3b50
static u32 yuy2_gray_rows(u32 count, u32 x)
{
	GRAY_PAIR_ROWS(PUT)
}

// Converts one color row to YUY2 pixel pairs.
// @retail 0x3f3be0
static void yuy2_color_row(u32 x, u32 count)
{
	COLOR_PAIR_ROW(PUT)
}

// Converts two color rows to YUY2 pixel pairs.
// @retail 0x3f3c50
static u32 yuy2_color_rows(u32 count, u32 x)
{
	COLOR_PAIR_ROWS(PUT)
}

// The fast converters, with MMX (convert_yuy2_mmx.asm).

// Converts two rows with colors, 8 pixels at a time.
// @retail 0x3f3df0
void __stdcall yuy2_mmx(u32 fours);

// Converts two rows without colors, doubled in width, 4 pixels at a time.
// @retail 0x3f3ee0
void __stdcall yuy2_wide_gray_mmx(u32 fours);

// Converts two rows with colors, doubled in width, 4 pixels at a time.
// @retail 0x3f3f80
void __stdcall yuy2_wide_mmx(u32 fours);

// Converts two rows without colors, 4 pixels at a time.
// @retail 0x3f4040
void __stdcall yuy2_gray_mmx(u32 fours);

#pragma data_seg("BINKDATA")
static s_converter g_yuy2_converter =
{
	sizeof(PIXEL) / 2,                         // pixel_size
	{ k_eight_pixels, yuy2_mmx },              // color
	{ k_eight_pixels, yuy2_mmx },              // color_odd: the same, because a pair is not divided
	{ k_four_pixels, yuy2_gray_mmx },          // gray
	{ k_eight_pixels, yuy2_wide_mmx },         // wide: groups of eight, though it could take four
	{ k_eight_pixels, yuy2_wide_mmx },         // wide_odd
	{ k_four_pixels, yuy2_wide_gray_mmx },     // wide_gray
	{ 0 },                                     // trials
	{ yuy2_color_row, yuy2_color_rows, yuy2_gray_row, yuy2_gray_rows },  // plain
	{ yuy2_color_row_wide, yuy2_color_rows_wide, yuy2_gray_row_wide, yuy2_gray_rows_wide },  // twice_wide
	{ yuy2_color_row_high, yuy2_color_rows_high, yuy2_gray_row_high, yuy2_gray_rows_high },  // twice_high
	{ yuy2_color_row_both, yuy2_color_rows_both, yuy2_gray_row_both, yuy2_gray_rows_both },  // twice_both
};
#pragma data_seg()

// Copies YUY2 pixel pairs after aligning the destination base. Advances odd starting columns,
// shortens the span once if either start is odd and rounds the remaining width down to even.
// @retail 0x3f3d10
void __stdcall movie_copy_picture_yuy2(PICTURE_PARAMETERS)
{
	// as in convert_picture: the start of the surface goes back to a multiple of four bytes, where a pair begins
	if (ADDRESS_BITS(to, 3) == 2)
	{
		x++;
		to = (u8 *)((size_t)to & ~(size_t)3);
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
	COPY_PICTURE(g_yuy2_converter)
}

// Converts changed blocks and uncovered edges to YUY2.
// Both starting columns and the width must be even.
// @retail 0x3f3d90
void __stdcall movie_copy_blocks_yuy2(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_yuy2_converter)
}
