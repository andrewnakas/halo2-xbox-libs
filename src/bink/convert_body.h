// The common source of the converters. A converter copies one row of the picture, or two rows at once, which share their row
// of U and V; it can double the picture in width, in height, or both, and it can leave the colors out. Begin with s_converter, the
// set of converters of a pixel format, from which convert.c chooses; then COLOR_ROWS_WITH shows how two rows with colors are made.
//
// Each pixel format has a source file of its own, which defines the macros below, includes this file and makes its slow converters
// from the macros at the end. Only YUY2 is different: there two pixels are written as one number, so it defines nothing but PIXEL
// and has loops of its own. The macros to be defined:
//
//   PIXEL                          type of a pixel in the surface
//   GRAY(from, alpha)              the pixel of a picture without colors; moves `from` on
//   LUMA_TYPE, LUMA(from)          the brightness of a pixel as the tables want it; moves `from` on
//   COLOR(y, b, g, r, alpha)       the pixel, from its brightness and what the colors add to blue, green and red
//
// In a format with transparency GRAY and COLOR also move `alpha` on, and two more macros do the same as COLOR in two steps:
//
//   COLOR_ONCE(y, b, g, r, alpha)  the pixel
//   NEXT_ALPHA(alpha)              moves `alpha` on
#pragma once
#include "bink_lib.h"
#include "layout_checks.h"

// ---- where the converters read and write. A converter leaves the pointers of what it uses after its last pixel: without colors
//      those of U and V stay, and those of the transparency if it drops that (rgba5551_odd_mmx leaves them in a wrong place)

typedef struct s_convert_place     // 0x28 bytes
{
	u8 *to;                        // 0x0: the surface, first row
	u8 *to_2;                      // 0x4: second row of the picture; if the height is doubled that is the third one here
	u8 *from;                      // 0x8: brightness, first row
	u8 *from_2;                    // 0xc: second row
	u8 *from_u;                    // 0x10: U, a byte for two pixels of both rows
	u8 *from_v;                    // 0x14: V, the same
	u8 *alpha;                     // 0x18: transparency, first row
	u8 *alpha_2;                   // 0x1c: second row
	s32 pitch;                     // 0x20: bytes from a row of the surface to the next, where its copy goes if the height is doubled
	u8 *surface;                   // 0x24: nothing reads it
} s_convert_place;
CHECK_SIZE(s_convert_place, 0x28);

extern s_convert_place g_place;

#define TO g_place.to
#define TO_2 g_place.to_2
#define FROM g_place.from
#define FROM_2 g_place.from_2
#define FROM_U g_place.from_u
#define FROM_V g_place.from_v
#define ALPHA g_place.alpha
#define ALPHA_2 g_place.alpha_2
#define PITCH g_place.pitch

// ---- tables, filled by convert_set_surface when a picture is copied

extern u32 g_light_16[256];        // brightness, as an index for the next three; as in the original nothing fills it, so it stays 0
// The parts of a 16-bit pixel in their places. The index is brightness plus color difference, from -256 to 511. As in the original a U of 0
// gives -258 for blue, or a V of 0 for red if the two are exchanged. That is in front of the table, where this executable has zeros
extern u32 g_blue_16_table[768 + 4], g_green_16_table[768 + 4], g_red_16_table[768];
#define BLUE_16(i) g_blue_16_table[256 + (i)]
#define GREEN_16(i) g_green_16_table[256 + (i)]
#define RED_16(i) g_red_16_table[256 + (i)]
extern u32 g_alpha_4444[256];      // transparency in its place in a 16-bit pixel; as in the original nothing fills it, so it stays 0
extern u32 *g_light_32[256];       // for each brightness its place in a table of 8-bit parts; the color difference is the index there
extern u32 g_gray_16[256];         // the 16-bit pixel for each brightness without color
extern u32 g_gray_32[256];         // and the 32-bit pixel
// The eight tables of color differences: what a value of U or V adds to a part of a pixel. Those for MMX have the same number in
// both halves of an entry; convert_mmx.inc has their places, too.
enum e_difference_table
{
	_table_u_blue,
	_table_v_green,
	_table_u_green,
	_table_v_red,
	_table_mmx_u_blue,
	_table_mmx_v_green,
	_table_mmx_u_green,
	_table_mmx_v_red,
	k_difference_table_count
};
extern s32 g_difference_tables[k_difference_table_count][256];

// ---- the converters of a format

// The slow converters, in C: one or two rows of `count` pixels. `x` is the column of the first pixel in the picture; those with
// colors go on to the next U and V after each pixel with an odd column. The converter of two rows returns the column after the
// last pixel; its `count` must not be 0. Those for YUY2 take whole pairs of pixels: there `x` and `count` must be even.
typedef void (*convert_row)(u32 x, u32 count);
typedef u32 (*convert_rows)(u32 count, u32 x);

// The fast converters, with MMX: two rows of `fours` * 4 pixels.
typedef void (__stdcall *convert_fast)(u32 fours);
#define k_four_pixels 2              // 1 << 2
#define k_eight_pixels 3             // 1 << 3
typedef struct s_convert_fast
{
	u32 shift;                     // k_four_pixels or k_eight_pixels: it is only called for multiples of 1 << shift pixels
	convert_fast convert;
} s_convert_fast;
CHECK_SIZE(s_convert_fast, 0x8);

// The fast converters that formats share, in convert_shared16_mmx.asm and convert_shared32_mmx.asm; convert_rgb16.c and
// convert_rgb32.c say what each of them does.
void __stdcall gray_16_mmx(u32 fours);
void __stdcall wide_16_mmx(u32 fours);
void __stdcall wide_odd_16_mmx(u32 fours);
void __stdcall wide_gray_16_mmx(u32 fours);
void __stdcall gray_32_mmx(u32 fours);
void __stdcall wide_32_mmx(u32 fours);
void __stdcall wide_odd_32_mmx(u32 fours);
void __stdcall wide_gray_32_mmx(u32 fours);

// The slow converters of a format for one size.
typedef struct s_convert_set
{
	convert_row color_row;         // 0x0
	convert_rows color_rows;       // 0x4: two rows
	convert_row gray_row;          // 0x8
	convert_rows gray_rows;        // 0xc
} s_convert_set;
CHECK_SIZE(s_convert_set, 0x10);

// The entries of s_converter::trials. A trial finds out by measuring which of two ways is faster: how the height is doubled
// (compare_heights in convert.c), or where the pixels in front of the fast converter end (compare_starts). The even numbers are
// not used.
enum e_trial
{
	_trial_height_color = 1,
	_trial_height_gray = 3,
	_trial_height_wide_color = 5,  // the width is doubled, too
	_trial_height_wide_gray = 7,
	_trial_start_color = 9,
	_trial_start_gray = 11,
	_trial_start_wide_color = 13,
	_trial_start_wide_gray = 15,
	k_trial_count
};

typedef struct s_converter         // 0xb4 bytes
{
	u32 pixel_size;                // 0x0: bytes
	s_convert_fast color;          // 0x4: for rows that begin with an even column of the picture
	s_convert_fast color_odd;      // 0xc: for rows that begin with an odd one
	s_convert_fast gray;           // 0x14: without colors
	s_convert_fast wide;           // 0x1c: the same three with the width doubled
	s_convert_fast wide_odd;       // 0x24
	s_convert_fast wide_gray;      // 0x2c
	u32 trials[k_trial_count];     // 0x34: how far each trial is
	s_convert_set plain;           // 0x74
	s_convert_set twice_wide;      // 0x84: with the width doubled
	s_convert_set twice_high;      // 0x94: the height
	s_convert_set twice_both;      // 0xa4: both
} s_converter;
CHECK_SIZE(s_converter, 0xb4);

// src/bink/convert.c: convert_picture copies a part of a picture, convert_blocks only the blocks of it that are marked in the mask,
// and what is left of the part at the right and at the bottom
void __cdecl convert_picture(u8 *to, u32 x, u32 y, s32 pitch, u8 *planes, u32 from_x, s32 from_y, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u32 flags, u8 *alpha, s_converter *converter);
void __cdecl convert_blocks(u8 *to, u32 x, u32 y, s32 pitch, u8 *mask, u32 mask_pitch, void *planes, u32 from_x, u32 from_y,
	u32 width, u32 height, u32 plane_width, u32 plane_height, u32 flags, void *alpha, s_converter *converter);

// ---- how a pixel is written: once; twice side by side; twice, the second time in the row below; or as a square of four

#define PUT(to, value) \
	*(PIXEL *)(to) = (value);

#define PUT_WIDE(to, value) \
	*(PIXEL *)(to) = (value); \
	*(PIXEL *)((to) + sizeof(PIXEL)) = (value);

#define PUT_HIGH(to, value) \
	*(PIXEL *)(to) = (value); \
	*(PIXEL *)((to) + PITCH) = (value);

#define PUT_BOTH(to, value) \
	*(PIXEL *)(to) = (value); \
	*(PIXEL *)((to) + sizeof(PIXEL)) = (value); \
	*(PIXEL *)((to) + PITCH) = (value); \
	*(PIXEL *)((to) + PITCH + sizeof(PIXEL)) = (value);

// ---- the bodies of the slow converters; PUT is one of the four macros above, `width` how many pixels it writes side by side

#define GRAY_ROW(PUT, width) \
	PIXEL value; \
\
	while (count) \
	{ \
		value = GRAY(FROM, ALPHA); \
		PUT(TO, value) \
		TO += width * sizeof(PIXEL); \
		count--; \
	}

#define GRAY_ROWS(PUT, width) \
	PIXEL value; \
	u32 left = count; \
\
	do \
	{ \
		value = GRAY(FROM, ALPHA); \
		PUT(TO, value) \
		value = GRAY(FROM_2, ALPHA_2); \
		PUT(TO_2, value) \
		TO += width * sizeof(PIXEL); \
		TO_2 += width * sizeof(PIXEL); \
	} while (--left); \
	return x + count;

// what the colors of a pair of pixels add to blue, green and red
#define PAIR_COLORS \
	b = g_difference_tables[_table_u_blue][*FROM_U]; \
	g = g_difference_tables[_table_u_green][*FROM_U] + g_difference_tables[_table_v_green][*FROM_V]; \
	r = g_difference_tables[_table_v_red][*FROM_V];

#define COLOR_ROW_WITH(PUT, width, COLOR, NEXT) \
	PIXEL value; \
	LUMA_TYPE y; \
	s32 b, g, r; \
	u32 at = x; \
\
	while (count) \
	{ \
		PAIR_COLORS \
		y = LUMA(FROM); \
		value = COLOR(y, b, g, r, ALPHA); \
		PUT(TO, value) \
		NEXT(ALPHA) \
		TO += width * sizeof(PIXEL); \
		at++; \
		if ((at & 1) == 0) \
		{ \
			FROM_U++; \
			FROM_V++; \
		} \
		count--; \
	}

#define COLOR_ROWS_WITH(PUT, width, COLOR, NEXT) \
	PIXEL value; \
	LUMA_TYPE y; \
	s32 b, g, r; \
	u32 at = x; \
	u32 left = count; \
\
	do \
	{ \
		PAIR_COLORS \
		y = LUMA(FROM); \
		value = COLOR(y, b, g, r, ALPHA); \
		PUT(TO, value) \
		NEXT(ALPHA) \
		y = LUMA(FROM_2); \
		value = COLOR(y, b, g, r, ALPHA_2); \
		PUT(TO_2, value) \
		NEXT(ALPHA_2) \
		TO += width * sizeof(PIXEL); \
		TO_2 += width * sizeof(PIXEL); \
		at++; \
		if ((at & 1) == 0) \
		{ \
			FROM_U++; \
			FROM_V++; \
		} \
	} while (--left); \
	return at;

// Rows with colors. The ..._ONCE macros are for a format with transparency in the size as it is: they use COLOR_ONCE and
// NEXT_ALPHA. All others use COLOR.
#define NOTHING(alpha)
#define COLOR_ROW(PUT, width) COLOR_ROW_WITH(PUT, width, COLOR, NOTHING)
#define COLOR_ROWS(PUT, width) COLOR_ROWS_WITH(PUT, width, COLOR, NOTHING)
#define COLOR_ROW_ONCE COLOR_ROW_WITH(PUT, 1, COLOR_ONCE, NEXT_ALPHA)
#define COLOR_ROWS_ONCE COLOR_ROWS_WITH(PUT, 1, COLOR_ONCE, NEXT_ALPHA)

// ---- the bodies of the two functions that the player calls for a format

#define COPY_PICTURE(converter) \
	convert_picture(to, x, y, pitch, planes, from_x, from_y, width, height, plane_width, plane_height, flags, alpha, &converter);
#define COPY_BLOCKS(converter) \
	convert_blocks(to, x, y, pitch, mask, mask_pitch, planes, from_x, from_y, width, height, plane_width, plane_height, flags, alpha, \
		&converter);
