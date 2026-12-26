// Colour converters of the movie player for surfaces with 32 bits for each pixel, without transparency.
// @flags /O2
#define PIXEL u32
#define GRAY(from, alpha) data_577bf0[*from++]
#define LUMA_TYPE u32 *
#define LUMA(from) data_573fa0[*from++]
#define COLOR(y, r, g, b, alpha) (y[b] << 8 | y[g]) << 8 | y[r]
#include "convert_body.h"

#pragma code_seg("BINK32")

GRAY_ROW(function_3ecfc0, PUT_WIDE, 2)
GRAY_ROWS(function_3ed010, PUT_WIDE, 2)
GRAY_ROW(function_3ed0a0, PUT_HIGH, 1)
GRAY_ROWS(function_3ed100, PUT_HIGH, 1)
GRAY_ROW(function_3ed1a0, PUT_BOTH, 2)
GRAY_ROWS(function_3ed210, PUT_BOTH, 2)
COLOR_ROW(function_3ed2e0, PUT_WIDE, 2)
COLOR_ROWS(function_3ed3b0, PUT_WIDE, 2)
COLOR_ROW(function_3ed4b0, PUT_HIGH, 1)
COLOR_ROWS(function_3ed580, PUT_HIGH, 1)
COLOR_ROW(function_3ed6a0, PUT_BOTH, 2)
COLOR_ROWS(function_3ed790, PUT_BOTH, 2)

static void function_3ed8e0(u32 x, u32 count)
{
	while (count)
	{
		*(PIXEL *)TO = data_577bf0[*FROM];
		FROM++;
		TO += sizeof(PIXEL);
		count--;
	}
}

static u32 function_3ed930(u32 count, u32 x)
{
	u32 left = count;

	do
	{
		*(PIXEL *)TO = data_577bf0[*FROM];
		FROM++;
		*(PIXEL *)TO_2 = data_577bf0[*FROM_2];
		FROM_2++;
		TO += sizeof(PIXEL);
		TO_2 += sizeof(PIXEL);
	} while (--left);
	return x + count;
}

COLOR_ROW(function_3ed9c0, PUT, 1)
COLOR_ROWS(function_3eda80, PUT, 1)

void __stdcall function_3edc20(u32 count);
void __stdcall function_3ede70(u32 count);
void __stdcall function_3f4980(u32 count);
void __stdcall function_3f4b40(u32 count);
void __stdcall function_3f4dc0(u32 count);
void __stdcall function_3f50e0(u32 count);

#pragma data_seg("BINKDATA")
static s_converter data_57a080 =
{
	sizeof(PIXEL),
	{ 2, function_3edc20 },
	{ 2, function_3ede70 },
	{ 3, function_3f50e0 },
	{ 2, function_3f4b40 },
	{ 2, function_3f4dc0 },
	{ 3, function_3f4980 },
	{ 0 },
	{ function_3ed9c0, function_3eda80, function_3ed8e0, function_3ed930 },
	{ function_3ed2e0, function_3ed3b0, function_3ecfc0, function_3ed010 },
	{ function_3ed4b0, function_3ed580, function_3ed0a0, function_3ed100 },
	{ function_3ed6a0, function_3ed790, function_3ed1a0, function_3ed210 },
};
#pragma data_seg()

COPY_PICTURE(function_3edb70, data_57a080)
COPY_BLOCKS(function_3edbc0, data_57a080)
