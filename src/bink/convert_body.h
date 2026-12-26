// The common source of the colour converters: each pixel format has a source file of its own that defines the macros below,
// includes this file and lists its functions. A converter copies one row of the picture, or two rows at once (they share their
// row of colour differences); it can double the picture in width, in height, or both, and it can leave the colours out.
//
//   PIXEL                          type of a pixel in the surface
//   GRAY(from, alpha)              the pixel of a picture without colours; moves both pointers
//   LUMA_TYPE, LUMA(from)          the brightness of a pixel as the tables want it; moves the pointer
//   COLOR(y, b, g, r, alpha)       the pixel, from its brightness and the row's colour differences; moves the alpha pointer
//   COLOR_ONCE(y, b, g, r, alpha), NEXT_ALPHA(alpha)    the same in two steps, for the converters that do not double anything
#pragma once
#include "bink_lib.h"

// ---- where the converters read and write; every converter leaves the pointers behind its last pixel

typedef struct s_convert_place     // 0x28 bytes
{
	u8 *to;                        // 0x0: the first row
	u8 *to_2;                      // 0x4: and the second
	u8 *from;                      // 0x8: brightness, first row
	u8 *from_2;                    // 0xc: second row
	u8 *from_u;                    // 0x10: colour differences, a byte for two pixels
	u8 *from_v;                    // 0x14
	u8 *alpha;                     // 0x18: transparency, first row
	u8 *alpha_2;                   // 0x1c: second row
	s32 pitch;                     // 0x20: from a row to the copy of it when the height is doubled
	u8 *surface;                   // 0x24
} s_convert_place;

extern s_convert_place data_577ff0;

#define TO data_577ff0.to
#define TO_2 data_577ff0.to_2
#define FROM data_577ff0.from
#define FROM_2 data_577ff0.from_2
#define FROM_U data_577ff0.from_u
#define FROM_V data_577ff0.from_v
#define ALPHA data_577ff0.alpha
#define ALPHA_2 data_577ff0.alpha_2
#define PITCH data_577ff0.pitch

// ---- tables, filled when a movie is opened

extern u32 data_571350[256];       // brightness, in the index of the next three
extern u32 data_571b60[];          // red, green and blue in the place of a 16-bit pixel
extern u32 data_572770[];
extern u32 data_573380[];
extern u32 data_573b90[256];       // transparency, in the place of a 16-bit pixel
extern u32 *data_573fa0[256];      // brightness: where the row of its 32-bit parts starts
extern u32 data_5773f0[256];       // gray, 16 bits
extern u32 data_577bf0[256];       // gray, 32 bits
extern s32 data_578018[256];       // colour differences
extern s32 data_578418[256];
extern s32 data_578818[256];
extern s32 data_578c18[256];

// ---- the converters of a format

typedef void (*convert_row)(u32 x, u32 count);
typedef u32 (*convert_rows)(u32 count, u32 x);

typedef struct s_convert_fast
{
	u32 shift;                     // it converts 1 << shift pixels at a time
	void (__stdcall *convert)(u32 count);
} s_convert_fast;

typedef struct s_convert_set
{
	convert_row color_row;         // 0x0
	convert_rows color_rows;       // 0x4
	convert_row gray_row;          // 0x8
	convert_rows gray_rows;        // 0xc
} s_convert_set;

typedef struct s_converter         // 0xb4 bytes
{
	u32 pixel_size;                // 0x0: bytes
	s_convert_fast color;          // 0x4
	s_convert_fast color_smooth;   // 0xc: with colours between those of two pixels
	s_convert_fast gray;           // 0x14
	s_convert_fast wide;           // 0x1c: the same for the doubled width
	s_convert_fast wide_smooth;    // 0x24
	s_convert_fast wide_gray;      // 0x2c
	u32 times[16];                 // 0x34: how long the converters took
	s_convert_set plain;           // 0x74
	s_convert_set twice_wide;      // 0x84
	s_convert_set twice_high;      // 0x94
	s_convert_set twice_both;      // 0xa4
} s_converter;

void __cdecl function_3e9c70(u8 *to, u32 x, u32 y, s32 pitch, void *planes, u32 from_x, u32 from_y, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u32 flags, void *alpha, s_converter *converter);
void __cdecl function_3ea0f0(u8 *to, u32 x, u32 y, s32 pitch, u8 *mask, u32 mask_pitch, void *planes, u32 from_x, u32 from_y,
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

#define GRAY_ROW(name, PUT, width) \
static void name(u32 x, u32 count) \
{ \
	PIXEL value; \
\
	while (count) \
	{ \
		value = GRAY(FROM, ALPHA); \
		PUT(TO, value) \
		TO += width * sizeof(PIXEL); \
		count--; \
	} \
}

#define GRAY_ROWS(name, PUT, width) \
static u32 name(u32 count, u32 x) \
{ \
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
	return x + count; \
}

#define COLOR_ROW_WITH(name, PUT, width, COLOR, NEXT) \
static void name(u32 x, u32 count) \
{ \
	PIXEL value; \
	LUMA_TYPE y; \
	s32 b, g, r; \
	u32 at = x; \
\
	while (count) \
	{ \
		b = data_578018[*FROM_U]; \
		g = data_578818[*FROM_U] + data_578418[*FROM_V]; \
		r = data_578c18[*FROM_V]; \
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
	} \
}

#define COLOR_ROWS_WITH(name, PUT, width, COLOR, NEXT) \
static u32 name(u32 count, u32 x) \
{ \
	PIXEL value; \
	LUMA_TYPE y; \
	s32 b, g, r; \
	u32 at = x; \
	u32 left = count; \
\
	do \
	{ \
		b = data_578018[*FROM_U]; \
		g = data_578818[*FROM_U] + data_578418[*FROM_V]; \
		r = data_578c18[*FROM_V]; \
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
	return at; \
}

#define NOTHING(alpha)
#define COLOR_ROW(name, PUT, width) COLOR_ROW_WITH(name, PUT, width, COLOR, NOTHING)
#define COLOR_ROWS(name, PUT, width) COLOR_ROWS_WITH(name, PUT, width, COLOR, NOTHING)
#define COLOR_ROW_ONCE(name) COLOR_ROW_WITH(name, PUT, 1, COLOR_ONCE, NEXT_ALPHA)
#define COLOR_ROWS_ONCE(name) COLOR_ROWS_WITH(name, PUT, 1, COLOR_ONCE, NEXT_ALPHA)

// ---- what the player calls: a whole picture, or only the blocks of 16x16 that the mask names

#define COPY_PICTURE(name, converter) \
void __stdcall name(u8 *to, u32 x, u32 y, s32 pitch, void *planes, u32 from_x, u32 from_y, u32 width, u32 height, \
	u32 plane_width, u32 plane_height, void *alpha, u32 flags) \
{ \
	function_3e9c70(to, x, y, pitch, planes, from_x, from_y, width, height, plane_width, plane_height, flags, alpha, &converter); \
}

#define COPY_BLOCKS(name, converter) \
void __stdcall name(u8 *to, u32 x, u32 y, s32 pitch, u8 *mask, u32 mask_pitch, void *planes, u32 from_x, u32 from_y, \
	u32 width, u32 height, u32 plane_width, u32 plane_height, void *alpha, u32 flags) \
{ \
	function_3ea0f0(to, x, y, pitch, mask, mask_pitch, planes, from_x, from_y, width, height, plane_width, plane_height, flags, alpha, \
		&converter); \
}
