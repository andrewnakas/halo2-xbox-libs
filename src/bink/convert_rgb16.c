// The converters of the movie player for surfaces with 16 bits for each pixel, without transparency. Which bits are red, green and
// blue is in the tables and numbers that convert_set_surface has filled for the format of the surface.
// movie_copy_part (movie.c) calls the last two functions here, also for a surface with transparency if none was decoded.
//
// The slow ones look up the brightness. As in the original nothing fills g_light_16, so that the slow converters with colors take
// the brightness of every pixel as 0: the edges of a picture that they write are black but for what the colors add. Those without
// colors use g_gray_16; convert_set_surface says what is wrong with it.
// @flags /O2
#define PIXEL u16
#define GRAY(from, alpha) (u16)g_gray_16[*from++]
#define LUMA_TYPE s32
#define LUMA(from) g_light_16[*from++]
#define COLOR(y, b, g, r, alpha) (u16)(RED_16(y + r) | GREEN_16(y + g) | BLUE_16(y + b))
#include "convert_body.h"

#pragma code_seg("BINK16")

// Writes one gray row at double height using the first format's gray table.
// @retail 0x3ef5c0
static void rgb16_gray_row_high(u32 x, u32 count)
{
	GRAY_ROW(PUT_HIGH, 1)
}

// Writes two gray rows at double height using the first format's gray table.
// @retail 0x3ef620
static u32 rgb16_gray_rows_high(u32 count, u32 x)
{
	GRAY_ROWS(PUT_HIGH, 1)
}

// Writes one gray row at double width using the first format's gray table.
// @retail 0x3ef6c0
static void rgb16_gray_row_wide(u32 x, u32 count)
{
	GRAY_ROW(PUT_WIDE, 2)
}

// Writes two gray rows at double width using the first format's gray table.
// @retail 0x3ef710
static u32 rgb16_gray_rows_wide(u32 count, u32 x)
{
	GRAY_ROWS(PUT_WIDE, 2)
}

// Writes one gray row at twice the width and height using the first format's gray table.
// @retail 0x3ef7a0
static void rgb16_gray_row_both(u32 x, u32 count)
{
	GRAY_ROW(PUT_BOTH, 2)
}

// Writes two gray rows at twice the width and height using the first format's gray table.
// @retail 0x3ef810
static u32 rgb16_gray_rows_both(u32 count, u32 x)
{
	GRAY_ROWS(PUT_BOTH, 2)
}

// Writes one color row at double height with zero brightness before color adjustment.
// @retail 0x3ef8f0
static void rgb16_color_row_high(u32 x, u32 count)
{
	COLOR_ROW(PUT_HIGH, 1)
}

// Writes two color rows at double height with zero brightness before color adjustment.
// @retail 0x3ef9d0
static u32 rgb16_color_rows_high(u32 count, u32 x)
{
	COLOR_ROWS(PUT_HIGH, 1)
}

// Writes one color row at double width with zero brightness before color adjustment.
// @retail 0x3efb00
static void rgb16_color_row_wide(u32 x, u32 count)
{
	COLOR_ROW(PUT_WIDE, 2)
}

// Writes two color rows at double width with zero brightness before color adjustment.
// @retail 0x3efbe0
static u32 rgb16_color_rows_wide(u32 count, u32 x)
{
	COLOR_ROWS(PUT_WIDE, 2)
}

// Writes one color row at twice the width and height with zero brightness before color adjustment.
// @retail 0x3efd10
static void rgb16_color_row_both(u32 x, u32 count)
{
	COLOR_ROW(PUT_BOTH, 2)
}

// Writes two color rows at twice the width and height with zero brightness before color adjustment.
// @retail 0x3efe10
static u32 rgb16_color_rows_both(u32 count, u32 x)
{
	COLOR_ROWS(PUT_BOTH, 2)
}

// Writes one gray row using the first format's gray table.
// @retail 0x3eff80
static void rgb16_gray_row(u32 x, u32 count)
{
	GRAY_ROW(PUT, 1)
}

// Writes two gray rows using the first format's gray table.
// @retail 0x3effd0
static u32 rgb16_gray_rows(u32 count, u32 x)
{
	GRAY_ROWS(PUT, 1)
}

// Writes one color row with zero brightness before color adjustment.
// @retail 0x3f0050
static void rgb16_color_row(u32 x, u32 count)
{
	COLOR_ROW(PUT, 1)
}

// Writes two color rows with zero brightness before color adjustment.
// @retail 0x3f0120
static u32 rgb16_color_rows(u32 count, u32 x)
{
	COLOR_ROWS(PUT, 1)
}

// The fast converters: the first two, with MMX, are in convert_rgb16_mmx.asm. The others are in convert_shared16_mmx.asm: those
// with MMX, which all formats with 16 bits share, and one that takes gray pixels from a table.

// Converts two rows with colors, 4 pixels at a time.
// @retail 0x3f02e0
void __stdcall rgb16_mmx(u32 fours);

// Converts two rows with colors that begin with an odd column, 4 pixels at a time.
// @retail 0x3f0530
void __stdcall rgb16_odd_mmx(u32 fours);

// Converts two rows without colors, doubled in width, 8 pixels at a time.
// @retail 0x3f40e0
void __stdcall wide_gray_16_mmx(u32 fours);

// Converts two rows with colors, doubled in width, 4 pixels at a time.
// @retail 0x3f4220
void __stdcall wide_16_mmx(u32 fours);

// Converts two rows with colors that begin with an odd column, doubled in width, 4 pixels at a time.
// @retail 0x3f4480
void __stdcall wide_odd_16_mmx(u32 fours);

// Converts two rows without colors, 8 pixels at a time.
// @retail 0x3f4780
void __stdcall gray_16_mmx(u32 fours);

// Converts two rows without colors, 4 pixels at a time, without MMX: from the table g_gray_16. Nothing calls it.
// @retail 0x3f4890
void __stdcall gray_16_table(u32 fours);

#pragma data_seg("BINKDATA")
static s_converter g_rgb16_converter =
{
	sizeof(PIXEL),                             // pixel_size
	{ k_four_pixels, rgb16_mmx },              // color
	{ k_four_pixels, rgb16_odd_mmx },          // color_odd
	{ k_eight_pixels, gray_16_mmx },           // gray
	{ k_four_pixels, wide_16_mmx },            // wide
	{ k_four_pixels, wide_odd_16_mmx },        // wide_odd
	{ k_eight_pixels, wide_gray_16_mmx },      // wide_gray
	{ 0 },                                     // trials
	{ rgb16_color_row, rgb16_color_rows, rgb16_gray_row, rgb16_gray_rows },  // plain
	{ rgb16_color_row_wide, rgb16_color_rows_wide, rgb16_gray_row_wide, rgb16_gray_rows_wide },  // twice_wide
	{ rgb16_color_row_high, rgb16_color_rows_high, rgb16_gray_row_high, rgb16_gray_rows_high },  // twice_high
	{ rgb16_color_row_both, rgb16_color_rows_both, rgb16_gray_row_both, rgb16_gray_rows_both },  // twice_both
};
#pragma data_seg()

// Copies a part of a picture to a surface with 16 bits for each pixel. That is each such format but k_surface_yuy2; k_surface_5551
// and k_surface_4444 only if no transparency is decoded. convert_set_surface must have been called for it.
// @retail 0x3f0230
void __stdcall movie_copy_picture_rgb16(PICTURE_PARAMETERS)
{
	COPY_PICTURE(g_rgb16_converter)
}

// Copies the blocks that changed in a part of a picture to a surface with 16 bits for each pixel, and the edges that whole blocks do not
// cover, see convert_blocks. movie_copy_picture_rgb16 says which formats that are.
// @retail 0x3f0280
void __stdcall movie_copy_blocks_rgb16(BLOCKS_PARAMETERS)
{
	COPY_BLOCKS(g_rgb16_converter)
}
