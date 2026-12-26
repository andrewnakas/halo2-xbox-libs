// Colour converters of the movie player for surfaces with 4 bits for each of transparency, red, green and blue.
// @flags /O2
#define PIXEL u16
#define GRAY(from, alpha) (u16)(data_5773f0[*from++] | data_573b90[*alpha++])
#define LUMA_TYPE s32
#define LUMA(from) data_571350[*from++]
#define COLOR(y, r, g, b, alpha) (u16)(data_573380[y + b] | data_572770[y + g] | data_571b60[y + r] | data_573b90[*alpha++])
#define COLOR_ONCE(y, r, g, b, alpha) (u16)(data_573380[y + b] | data_572770[y + g] | data_571b60[y + r] | data_573b90[*alpha])
#define NEXT_ALPHA(alpha) alpha++;
#include "convert_body.h"

#pragma code_seg("BINK4444")

GRAY_ROW(function_3f0820, PUT_HIGH, 1)
GRAY_ROWS(function_3f0890, PUT_HIGH, 1)
GRAY_ROW(function_3f0970, PUT_WIDE, 2)
GRAY_ROWS(function_3f09e0, PUT_WIDE, 2)
GRAY_ROW(function_3f0ab0, PUT_BOTH, 2)
GRAY_ROWS(function_3f0b40, PUT_BOTH, 2)
COLOR_ROW(function_3f0c50, PUT_HIGH, 1)
COLOR_ROWS(function_3f0d40, PUT_HIGH, 1)
COLOR_ROW(function_3f0ea0, PUT_WIDE, 2)
COLOR_ROWS(function_3f0f90, PUT_WIDE, 2)
COLOR_ROW(function_3f10f0, PUT_BOTH, 2)
COLOR_ROWS(function_3f1200, PUT_BOTH, 2)
GRAY_ROW(function_3f13a0, PUT, 1)
GRAY_ROWS(function_3f1400, PUT, 1)
COLOR_ROW_ONCE(function_3f14c0)
COLOR_ROWS_ONCE(function_3f15b0)

void __stdcall function_3f17b0(u32 count);
void __stdcall function_3f1a10(u32 count);
void __stdcall function_3f40e0(u32 count);
void __stdcall function_3f4220(u32 count);
void __stdcall function_3f4480(u32 count);
void __stdcall function_3f4780(u32 count);

#pragma data_seg("BINKDATA")
static s_converter data_57a2c0 =
{
	sizeof(PIXEL),
	{ 2, function_3f17b0 },
	{ 2, function_3f1a10 },
	{ 3, function_3f4780 },
	{ 2, function_3f4220 },
	{ 2, function_3f4480 },
	{ 3, function_3f40e0 },
	{ 0 },
	{ function_3f14c0, function_3f15b0, function_3f13a0, function_3f1400 },
	{ function_3f0ea0, function_3f0f90, function_3f0970, function_3f09e0 },
	{ function_3f0c50, function_3f0d40, function_3f0820, function_3f0890 },
	{ function_3f10f0, function_3f1200, function_3f0ab0, function_3f0b40 },
};
#pragma data_seg()

COPY_PICTURE(function_3f1700, data_57a2c0)
COPY_BLOCKS(function_3f1750, data_57a2c0)
