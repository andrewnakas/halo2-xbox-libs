// The common source of the converters. A converter copies one row of the picture, or two rows at once, which share their row
// of color differences; it can double the picture in width, in height, or both, and it can leave the colors out. Each pixel
// format has a source file of its own, which defines the macros below, includes this file and makes its converters from the
// macros at the end; they and the format's MMX functions stand in its s_converter, from which convert.c chooses. These
// macros are to be defined:
//
//   PIXEL                          type of a pixel in the surface
//   GRAY(from, alpha)              the pixel of a picture without colors; moves both pointers
//   LUMA_TYPE, LUMA(from)          the brightness of a pixel as the tables want it; moves the pointer
//   COLOR(y, b, g, r, alpha)       the pixel, from its brightness and the row's color differences; moves the alpha pointer
//   COLOR_ONCE(y, b, g, r, alpha), NEXT_ALPHA(alpha)    the same in two steps, for the converters that do not double anything
#pragma once
#include "bink_lib.h"
#include "layout_checks.h"

// ---- where the converters read and write; every converter leaves the pointers behind its last pixel

typedef struct s_convert_place     // 0x28 bytes
{
	u8 *to;                        // 0x0: the first row
	u8 *to_2;                      // 0x4: and the second
	u8 *from;                      // 0x8: brightness, first row
	u8 *from_2;                    // 0xc: second row
	u8 *from_u;                    // 0x10: color differences, a byte for two pixels
	u8 *from_v;                    // 0x14
	u8 *alpha;                     // 0x18: transparency, first row
	u8 *alpha_2;                   // 0x1c: second row
	s32 pitch;                     // 0x20: from a row to the copy of it when the height is doubled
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
extern u32 g_blue_16[];            // the parts of a 16-bit pixel in their places
extern u32 g_green_16[];
extern u32 g_red_16[];
extern u32 g_alpha_4444[256];      // transparency in its place in a 16-bit pixel; as in the original nothing fills it
extern u32 *g_light_32[256];       // brightness: where in a table of 8-bit parts the differences are counted from
extern u32 g_gray_16[256];         // gray pixels of 16 bits
extern u32 g_gray_32[256];         // and of 32 bits
extern s32 g_u_blue[256];          // what the color differences add to blue, green and red
extern s32 g_v_green[256];
extern s32 g_u_green[256];
extern s32 g_v_red[256];

// ---- the converters of a format

// One or two rows of `count` pixels; `x` is the column of the first one in the picture. The second gives back the column
// behind them; its `count` must not be 0.
typedef void (*convert_row)(u32 x, u32 count);
typedef u32 (*convert_rows)(u32 count, u32 x);

// two rows, count * 4 pixels
typedef struct s_convert_fast
{
	u32 shift;                     // 1 << shift pixels at a time, so count must be a multiple of that
	void (__stdcall *convert)(u32 count);
} s_convert_fast;
CHECK_SIZE(s_convert_fast, 0x8);

typedef struct s_convert_set
{
	convert_row color_row;         // 0x0
	convert_rows color_rows;       // 0x4: two rows
	convert_row gray_row;          // 0x8
	convert_rows gray_rows;        // 0xc
} s_convert_set;
CHECK_SIZE(s_convert_set, 0x10);

typedef struct s_converter         // 0xb4 bytes
{
	u32 pixel_size;                // 0x0: bytes
	s_convert_fast color;          // 0x4: MMX
	s_convert_fast color_odd;      // 0xc: the same for rows that begin with an odd pixel
	s_convert_fast gray;           // 0x14
	s_convert_fast wide;           // 0x1c: and doubled in width
	s_convert_fast wide_odd;       // 0x24
	s_convert_fast wide_gray;      // 0x2c
	u32 times[16];                 // 0x34: what was measured, see convert_prepare; those with an even index are not used
	s_convert_set plain;           // 0x74
	s_convert_set twice_wide;      // 0x84
	s_convert_set twice_high;      // 0x94
	s_convert_set twice_both;      // 0xa4
} s_converter;
CHECK_SIZE(s_converter, 0xb4);

void __cdecl convert_picture(u8 *to, u32 x, u32 y, s32 pitch, void *planes, u32 from_x, u32 from_y, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u32 flags, void *alpha, s_converter *converter);
void __cdecl convert_blocks(u8 *to, u32 x, u32 y, s32 pitch, u8 *mask, u32 mask_pitch, void *planes, u32 from_x, u32 from_y,
	u32 width, u32 height, u32 plane_width, u32 plane_height, u32 flags, void *alpha, s_converter *converter);

// ---- how a pixel is written: once, to the right again, in the row below again, or as a square of four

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

// ---- the converters; `width` is the number of pixels that PUT writes side by side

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

#define COLOR_ROW_WITH(PUT, width, COLOR, NEXT) \
	PIXEL value; \
	LUMA_TYPE y; \
	s32 b, g, r; \
	u32 at = x; \
\
	while (count) \
	{ \
		b = g_u_blue[*FROM_U]; \
		g = g_u_green[*FROM_U] + g_v_green[*FROM_V]; \
		r = g_v_red[*FROM_V]; \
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
		b = g_u_blue[*FROM_U]; \
		g = g_u_green[*FROM_U] + g_v_green[*FROM_V]; \
		r = g_v_red[*FROM_V]; \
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

#define NOTHING(alpha)
#define COLOR_ROW(PUT, width) COLOR_ROW_WITH(PUT, width, COLOR, NOTHING)
#define COLOR_ROWS(PUT, width) COLOR_ROWS_WITH(PUT, width, COLOR, NOTHING)
#define COLOR_ROW_ONCE COLOR_ROW_WITH(PUT, 1, COLOR_ONCE, NEXT_ALPHA)
#define COLOR_ROWS_ONCE COLOR_ROWS_WITH(PUT, 1, COLOR_ONCE, NEXT_ALPHA)

// ---- what the player calls: a whole picture, or only the blocks of 16x16 that the mask names

#define COPY_PICTURE(converter) \
	convert_picture(to, x, y, pitch, planes, from_x, from_y, width, height, plane_width, plane_height, flags, alpha, &converter);
#define COPY_BLOCKS(converter) \
	convert_blocks(to, x, y, pitch, mask, mask_pitch, planes, from_x, from_y, width, height, plane_width, plane_height, flags, alpha, \
		&converter);
