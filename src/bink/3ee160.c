// Colour converters of the movie player for surfaces with 32 bits for each pixel, with transparency in the upper 8.
// @flags /O2
#define PIXEL u32
#define GRAY(from, alpha) data_577bf0[*from++] | *alpha++ << 24
#define LUMA_TYPE u32 *
#define LUMA(from) data_573fa0[*from++]
#define COLOR(y, r, g, b, alpha) ((*alpha++ << 8 | y[b]) << 8 | y[g]) << 8 | y[r]
#define COLOR_ONCE(y, r, g, b, alpha) ((*alpha << 8 | y[b]) << 8 | y[g]) << 8 | y[r]
#define NEXT_ALPHA(alpha) alpha++;
#include "convert_body.h"

#pragma code_seg("BINK32A")

GRAY_ROW(function_3ee160, PUT_WIDE, 2)
GRAY_ROWS(function_3ee1d0, PUT_WIDE, 2)
GRAY_ROW(function_3ee290, PUT_HIGH, 1)
GRAY_ROWS(function_3ee300, PUT_HIGH, 1)
GRAY_ROW(function_3ee3c0, PUT_BOTH, 2)
GRAY_ROWS(function_3ee450, PUT_BOTH, 2)
COLOR_ROW(function_3ee550, PUT_WIDE, 2)
COLOR_ROWS(function_3ee630, PUT_WIDE, 2)
COLOR_ROW(function_3ee760, PUT_HIGH, 1)
COLOR_ROWS(function_3ee850, PUT_HIGH, 1)
COLOR_ROW(function_3ee990, PUT_BOTH, 2)
COLOR_ROWS(function_3eea90, PUT_BOTH, 2)

static void function_3eec00(u32 x, u32 count)
{
	while (count)
	{
		*(PIXEL *)TO = *ALPHA << 24 | data_577bf0[*FROM];
		ALPHA++;
		FROM++;
		TO += sizeof(PIXEL);
		count--;
	}
}

static u32 function_3eec70(u32 count, u32 x)
{
	u32 left = count;

	do
	{
		*(PIXEL *)TO = *ALPHA << 24 | data_577bf0[*FROM];
		ALPHA++;
		FROM++;
		*(PIXEL *)TO_2 = *ALPHA_2 << 24 | data_577bf0[*FROM_2];
		ALPHA_2++;
		FROM_2++;
		TO += sizeof(PIXEL);
		TO_2 += sizeof(PIXEL);
	} while (--left);
	return x + count;
}

COLOR_ROW_ONCE(function_3eed30)
COLOR_ROWS_ONCE(function_3eee10)

void __stdcall function_3eeff0(u32 count);
void __stdcall function_3ef290(u32 count);
void __stdcall function_3f4980(u32 count);
void __stdcall function_3f4b40(u32 count);
void __stdcall function_3f4dc0(u32 count);
void __stdcall function_3f50e0(u32 count);

#pragma data_seg("BINKDATA")
static s_converter data_57a140 =
{
	sizeof(PIXEL),
	{ 2, function_3eeff0 },
	{ 2, function_3ef290 },
	{ 3, function_3f50e0 },
	{ 2, function_3f4b40 },
	{ 2, function_3f4dc0 },
	{ 3, function_3f4980 },
	{ 0 },
	{ function_3eed30, function_3eee10, function_3eec00, function_3eec70 },
	{ function_3ee550, function_3ee630, function_3ee160, function_3ee1d0 },
	{ function_3ee760, function_3ee850, function_3ee290, function_3ee300 },
	{ function_3ee990, function_3eea90, function_3ee3c0, function_3ee450 },
};
#pragma data_seg()

COPY_PICTURE(function_3eef40, data_57a140)
COPY_BLOCKS(function_3eef90, data_57a140)
