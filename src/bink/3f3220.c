// Colour converters of the movie player for surfaces of the kind YUY2: two pixels share four bytes, brightness, colour difference,
// brightness, colour difference. Nothing is computed, only the order of the bytes changes; all counts are even.
// @flags /O2
#define PIXEL u32                  // two pixels
#include "convert_body.h"

#pragma code_seg("BINKYUY2")

#define COLORS 0xff00ff00          // the colour differences in two pixels
#define NO_COLORS 0x80008000       // and their values for gray

#define ONE(y) ((y) << 16 | (y))   // the same brightness for both pixels

#define PUT_PAIRS(to, a, b) \
	*(PIXEL *)(to) = (a); \
	*(PIXEL *)((to) + 4) = (b); \
	*(PIXEL *)((to) + PITCH) = (a); \
	*(PIXEL *)((to) + PITCH + 4) = (b);

static void function_3f3220(u32 x, u32 count)
{
	u32 a, b;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		a = ONE(FROM[0]) | NO_COLORS;
		b = ONE(FROM[1]) | NO_COLORS;
		PUT_PAIRS(TO, a, b)
		FROM += 2;
		TO += 8;
	}
}

static u32 function_3f32b0(u32 count, u32 x)
{
	u32 a, b;
	s32 left = count;

	do
	{
		a = ONE(FROM[0]) | NO_COLORS;
		b = ONE(FROM[1]) | NO_COLORS;
		PUT_PAIRS(TO, a, b)
		a = ONE(FROM_2[0]) | NO_COLORS;
		b = ONE(FROM_2[1]) | NO_COLORS;
		PUT_PAIRS(TO_2, a, b)
		FROM += 2;
		FROM_2 += 2;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

static void function_3f33c0(u32 x, u32 count)
{
	u32 value;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		value = ONE(FROM[0]) | NO_COLORS;
		*(PIXEL *)TO = value;
		value = ONE(FROM[1]) | NO_COLORS;
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		TO += 8;
	}
}

static u32 function_3f3430(u32 count, u32 x)
{
	u32 value;
	s32 left = count;

	do
	{
		value = ONE(FROM[0]) | NO_COLORS;
		*(PIXEL *)TO = value;
		value = ONE(FROM[1]) | NO_COLORS;
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		value = ONE(FROM_2[0]) | NO_COLORS;
		*(PIXEL *)TO_2 = value;
		value = ONE(FROM_2[1]) | NO_COLORS;
		FROM_2 += 2;
		*(PIXEL *)(TO_2 + 4) = value;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

#define GRAY_PAIR_ROW(name, PUT) \
static void name(u32 x, u32 count) \
{ \
	u32 value; \
	s32 left = count; \
\
	while ((left -= 2) >= 0) \
	{ \
		value = FROM[1] << 16 | FROM[0] | NO_COLORS; \
		FROM += 2; \
		PUT(TO, value) \
		TO += 4; \
	} \
}

#define GRAY_PAIR_ROWS(name, PUT) \
static u32 name(u32 count, u32 x) \
{ \
	u32 value; \
	s32 left = count; \
\
	do \
	{ \
		value = FROM[1] << 16 | FROM[0] | NO_COLORS; \
		FROM += 2; \
		PUT(TO, value) \
		value = FROM_2[1] << 16 | FROM_2[0] | NO_COLORS; \
		FROM_2 += 2; \
		PUT(TO_2, value) \
		TO += 4; \
		TO_2 += 4; \
	} while ((left -= 2) > 0); \
	return x + count; \
}

GRAY_PAIR_ROW(function_3f3500, PUT_HIGH)
GRAY_PAIR_ROWS(function_3f3560, PUT_HIGH)

static void function_3f3610(u32 x, u32 count)
{
	u32 a, b;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		a = ((*FROM_V << 8 | FROM[0]) << 8 | *FROM_U) << 8 | FROM[0];
		FROM_V++;
		FROM_U++;
		b = FROM[1] << 16 | (a & COLORS) | FROM[1];
		PUT_PAIRS(TO, a, b)
		FROM += 2;
		TO += 8;
	}
}

static u32 function_3f36d0(u32 count, u32 x)
{
	u32 a, b, c, d;
	s32 left = count;

	do
	{
		a = ((*FROM_V << 8 | FROM[0]) << 8 | *FROM_U) << 8 | FROM[0];
		FROM_V++;
		FROM_U++;
		b = FROM[1] << 16 | (a & COLORS) | FROM[1];
		PUT_PAIRS(TO, a, b)
		c = FROM_2[0] << 16 | (a & COLORS) | FROM_2[0];
		d = FROM_2[1] << 16 | (b & COLORS) | FROM_2[1];
		PUT_PAIRS(TO_2, c, d)
		FROM += 2;
		FROM_2 += 2;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

static void function_3f3800(u32 x, u32 count)
{
	u32 value;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		value = ((*FROM_V << 8 | FROM[0]) << 8 | *FROM_U) << 8 | FROM[0];
		FROM_V++;
		FROM_U++;
		*(PIXEL *)TO = value;
		value = FROM[1] << 16 | (value & COLORS) | FROM[1];
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		TO += 8;
	}
}

static u32 function_3f38a0(u32 count, u32 x)
{
	u32 value;
	s32 left = count;

	do
	{
		value = ((*FROM_V << 8 | FROM[0]) << 8 | *FROM_U) << 8 | FROM[0];
		FROM_V++;
		FROM_U++;
		*(PIXEL *)TO = value;
		value = FROM[1] << 16 | (value & COLORS) | FROM[1];
		FROM += 2;
		*(PIXEL *)(TO + 4) = value;
		value = FROM_2[0] << 16 | (value & COLORS) | FROM_2[0];
		*(PIXEL *)TO_2 = value;
		value = FROM_2[1] << 16 | (value & COLORS) | FROM_2[1];
		FROM_2 += 2;
		*(PIXEL *)(TO_2 + 4) = value;
		TO += 8;
		TO_2 += 8;
	} while ((left -= 2) > 0);
	return x + count;
}

#define COLOR_PAIR_ROW(name, PUT) \
static void name(u32 x, u32 count) \
{ \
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
	} \
}

#define COLOR_PAIR_ROWS(name, PUT) \
static u32 name(u32 count, u32 x) \
{ \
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
		value = FROM_2[1] << 16 | (value & COLORS) | FROM_2[0]; \
		FROM_2 += 2; \
		PUT(TO_2, value) \
		TO += 4; \
		TO_2 += 4; \
	} while ((left -= 2) > 0); \
	return x + count; \
}

COLOR_PAIR_ROW(function_3f39a0, PUT_HIGH)
COLOR_PAIR_ROWS(function_3f3a20, PUT_HIGH)
GRAY_PAIR_ROW(function_3f3b00, PUT)
GRAY_PAIR_ROWS(function_3f3b50, PUT)
COLOR_PAIR_ROW(function_3f3be0, PUT)
COLOR_PAIR_ROWS(function_3f3c50, PUT)

void __stdcall function_3f3df0(u32 count);
void __stdcall function_3f3ee0(u32 count);
void __stdcall function_3f3f80(u32 count);
void __stdcall function_3f4040(u32 count);

#pragma data_seg("BINKDATA")
static s_converter data_57a440 =
{
	2,
	{ 3, function_3f3df0 },
	{ 3, function_3f3df0 },
	{ 2, function_3f4040 },
	{ 3, function_3f3f80 },
	{ 3, function_3f3f80 },
	{ 2, function_3f3ee0 },
	{ 0 },
	{ function_3f3be0, function_3f3c50, function_3f3b00, function_3f3b50 },
	{ function_3f3800, function_3f38a0, function_3f33c0, function_3f3430 },
	{ function_3f39a0, function_3f3a20, function_3f3500, function_3f3560 },
	{ function_3f3610, function_3f36d0, function_3f3220, function_3f32b0 },
};
#pragma data_seg()

// the picture has to start at a whole pair of pixels
void __stdcall function_3f3d10(u8 *to, u32 x, u32 y, s32 pitch, void *planes, u32 from_x, u32 from_y, u32 width, u32 height,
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
	function_3e9c70(to, x, y, pitch, planes, from_x, from_y, width, height, plane_width, plane_height, flags, alpha, &data_57a440);
}

COPY_BLOCKS(function_3f3d90, data_57a440)
