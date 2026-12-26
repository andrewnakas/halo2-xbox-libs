// Colour converters of the movie player for surfaces with 16 bits for each pixel, without transparency.
// @flags /O2
#define PIXEL u16
#define GRAY(from, alpha) (u16)data_5773f0[*from++]
#define LUMA_TYPE s32
#define LUMA(from) data_571350[*from++]
#define COLOR(y, b, g, r, alpha) (u16)(data_573380[y + r] | data_572770[y + g] | data_571b60[y + b])
#include "convert_body.h"

#pragma code_seg("BINK16")

GRAY_ROW(function_3ef5c0, PUT_HIGH, 1)
GRAY_ROWS(function_3ef620, PUT_HIGH, 1)
GRAY_ROW(function_3ef6c0, PUT_WIDE, 2)
GRAY_ROWS(function_3ef710, PUT_WIDE, 2)
GRAY_ROW(function_3ef7a0, PUT_BOTH, 2)
GRAY_ROWS(function_3ef810, PUT_BOTH, 2)
COLOR_ROW(function_3ef8f0, PUT_HIGH, 1)
COLOR_ROWS(function_3ef9d0, PUT_HIGH, 1)
COLOR_ROW(function_3efb00, PUT_WIDE, 2)
COLOR_ROWS(function_3efbe0, PUT_WIDE, 2)
COLOR_ROW(function_3efd10, PUT_BOTH, 2)
COLOR_ROWS(function_3efe10, PUT_BOTH, 2)
GRAY_ROW(function_3eff80, PUT, 1)
GRAY_ROWS(function_3effd0, PUT, 1)
COLOR_ROW(function_3f0050, PUT, 1)
COLOR_ROWS(function_3f0120, PUT, 1)

void __stdcall function_3f02e0(u32 count);
void __stdcall function_3f0530(u32 count);
void __stdcall function_3f40e0(u32 count);
void __stdcall function_3f4220(u32 count);
void __stdcall function_3f4480(u32 count);
void __stdcall function_3f4780(u32 count);

#pragma data_seg("BINKDATA")
static s_converter data_57a200 =
{
	sizeof(PIXEL),
	{ 2, function_3f02e0 },
	{ 2, function_3f0530 },
	{ 3, function_3f4780 },
	{ 2, function_3f4220 },
	{ 2, function_3f4480 },
	{ 3, function_3f40e0 },
	{ 0 },
	{ function_3f0050, function_3f0120, function_3eff80, function_3effd0 },
	{ function_3efb00, function_3efbe0, function_3ef6c0, function_3ef710 },
	{ function_3ef8f0, function_3ef9d0, function_3ef5c0, function_3ef620 },
	{ function_3efd10, function_3efe10, function_3ef7a0, function_3ef810 },
};
#pragma data_seg()

COPY_PICTURE(function_3f0230, data_57a200)
COPY_BLOCKS(function_3f0280, data_57a200)
