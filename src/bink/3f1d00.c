// Colour converters of the movie player for surfaces with one bit of transparency and 5 for each of red, green and blue.
// @flags /O2
#define PIXEL u16
#define GRAY(from, alpha) (u16)(data_5773f0[*from++] | (*alpha++ & 0x80) << 8)
#define LUMA_TYPE s32
#define LUMA(from) data_571350[*from++]
#define COLOR(y, r, g, b, alpha) (u16)(data_573380[y + b] | data_572770[y + g] | data_571b60[y + r] | (*alpha++ & 0x80) << 8)
#define COLOR_ONCE(y, r, g, b, alpha) (u16)(data_573380[y + b] | data_572770[y + g] | data_571b60[y + r] | (*alpha & 0x80) << 8)
#define NEXT_ALPHA(alpha) alpha++;
#include "convert_body.h"

#pragma code_seg("BINK5551")

GRAY_ROW(function_3f1d00, PUT_HIGH, 1)
GRAY_ROWS(function_3f1d70, PUT_HIGH, 1)
GRAY_ROW(function_3f1e50, PUT_WIDE, 2)
GRAY_ROWS(function_3f1ec0, PUT_WIDE, 2)
GRAY_ROW(function_3f1f90, PUT_BOTH, 2)
GRAY_ROWS(function_3f2020, PUT_BOTH, 2)
COLOR_ROW(function_3f2130, PUT_HIGH, 1)
COLOR_ROWS(function_3f2220, PUT_HIGH, 1)
COLOR_ROW(function_3f23a0, PUT_WIDE, 2)
COLOR_ROWS(function_3f2490, PUT_WIDE, 2)
COLOR_ROW(function_3f2600, PUT_BOTH, 2)
COLOR_ROWS(function_3f2710, PUT_BOTH, 2)
GRAY_ROW(function_3f28c0, PUT, 1)
GRAY_ROWS(function_3f2920, PUT, 1)
COLOR_ROW_ONCE(function_3f29d0)
COLOR_ROWS_ONCE(function_3f2ac0)

void __stdcall function_3f2cd0(u32 count);
void __stdcall function_3f2f30(u32 count);
void __stdcall function_3f40e0(u32 count);
void __stdcall function_3f4220(u32 count);
void __stdcall function_3f4480(u32 count);
void __stdcall function_3f4780(u32 count);

#pragma data_seg("BINKDATA")
static s_converter data_57a380 =
{
	sizeof(PIXEL),
	{ 2, function_3f2cd0 },
	{ 2, function_3f2f30 },
	{ 3, function_3f4780 },
	{ 2, function_3f4220 },
	{ 2, function_3f4480 },
	{ 3, function_3f40e0 },
	{ 0 },
	{ function_3f29d0, function_3f2ac0, function_3f28c0, function_3f2920 },
	{ function_3f23a0, function_3f2490, function_3f1e50, function_3f1ec0 },
	{ function_3f2130, function_3f2220, function_3f1d00, function_3f1d70 },
	{ function_3f2600, function_3f2710, function_3f1f90, function_3f2020 },
};
#pragma data_seg()

COPY_PICTURE(function_3f2c20, data_57a380)
COPY_BLOCKS(function_3f2c70, data_57a380)
