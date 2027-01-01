// The tables of the converters: convert_set_surface fills them for the pixel format of a surface. The slow converters look up the
// parts of a pixel there; the MMX converters take the color differences from there and compute the rest. The first call also tests
// whether the processor has a time stamp counter, with which convert.c measures its converters. Included by convert.c, whose
// functions must see these variables.
// @flags /O2
#include "convert_body.h"

static s32 g_has_time_stamp;               // the processor has a time stamp counter: 1 = yes, -1 = no, 0 = not tested yet

#define TABLE(number) g_difference_tables[number]

static s32 g_difference_tables_filled;     // the tables of color differences and of 16-bit gray are filled
static s32 g_tables_32_filled = -1;        // 1 = the tables for 32 bits are filled; -1 = not yet
static u32 g_table_surface = 0xffffffff;   // the 16-bit format that the tables are filled for; -1 = none yet

// What the MMX converters for 16-bit gray calculate with, each as four words of 16 bits. FORMAT sets them before they are used.
extern u32 g_mmx_gray_to_16[2];
extern u32 g_mmx_scale_16[2];
extern u32 g_mmx_top_16[2];

// Where the parts of a 16-bit pixel are (the number of the lowest bit), and how many of their 8 bits are lost. MMX reads 64
// bits; the upper halves stay 0.
extern u32 g_blue_place[2];
extern u32 g_green_place[2];
extern u32 g_red_place[2];
extern u32 g_blue_lost[2];
extern u32 g_green_lost[2];
extern u32 g_red_lost[2];

static s32 g_light_times_4[256];           // the level of each brightness, times four; nothing reads it
static u32 g_blue_16_twice[768 + 4];       // the blue part repeated in two pixels. Nothing reads these three tables.
static u32 g_green_16_twice[768 + 4];
static u32 g_red_16_twice[768];
static u32 g_parts_32[768];                // for -256 to 511: the number, limited to 0 to 255; for -258 see BLUE_16 in convert_body.h
static u32 g_gray_16_twice[256];           // two gray pixels of 16 bits; nothing reads it

// The level of a brightness: the brightness of a movie lies between 16 (black) and 235 (white). The factor here is 0.98, so that
// 234 becomes 214; the full range needs 1.164, which the MMX converters take. The tables set 255 for 235 and more themselves. See
// convert_set_surface.
#define LEVEL(i) (((i) - 16) * 32173 / 32768)

// Records 1 if the processor can read the timestamp counter and -1 if the instruction raises an exception.
// @retail 0x3eaab0
static void test_time_stamp(void)
{
	g_has_time_stamp = -1;
	__try
	{
		__asm rdtsc
		g_has_time_stamp = 1;
	}
	__except (1)
	{
		g_has_time_stamp = -1;
	}
}

// Sets where the parts of a 16-bit pixel are and how many bits they lose, and the numbers for gray with MMX, each as four words
// of 16 bits:
//   scale        the upper half of its product with (brightness - 16) is the level: 31 for white (235), or 15 if a part has only 4
//                bits, and more for a higher brightness
//   top          7fffh less the highest level: added and subtracted again with saturation it limits the level to that
//   gray_to_16   the product with it puts the level into all three parts; 0421h for example has the bits 0, 5 and 10
#define FORMAT(blue_lost, green_lost, green_at, red_lost, red_at, gray_to_16, scale, top) \
	g_blue_lost[0] = blue_lost; \
	g_blue_place[0] = 0; \
	g_green_lost[0] = green_lost; \
	g_green_place[0] = green_at; \
	g_red_lost[0] = red_lost; \
	g_red_place[0] = red_at; \
	g_mmx_scale_16[0] = scale; \
	g_mmx_scale_16[1] = scale; \
	g_mmx_top_16[0] = top; \
	g_mmx_top_16[1] = top; \
	g_mmx_gray_to_16[0] = gray_to_16; \
	g_mmx_gray_to_16[1] = gray_to_16;

#define k_in_both_halves 0x10001          // times this: a number of 16 bits is in both halves of 32 bits

// Sets all 256 entries of a table; `value` may contain i.
#define FILL(table, value) \
	for (i = 0; i < 256; i++) \
		(table)[i] = value;

// Fills a table for a part of a pixel, for the numbers from -256 to 511: 0 for those below 0, `value` for 0 to 255, and `most` for
// those above, which the variable `white` keeps.
#define FILL_PART(table, value, white, most) \
	FILL(table, 0) \
	FILL((table) + 256, value) \
	white = most; \
	FILL((table) + 512, white)

// Fills the tables that the converters for the pixel format `surface` (k_surface_...) need, if they are not filled already. Any
// number that is not a format with 16 bits means the tables for 32 bits. The slow converters use those for single pixels.
//
// As in the original, for brightness from 17 to 234 the slow 32-bit converters scale the part above black by about 0.98.
// MMX uses about 1.164. Edges drawn by the slow converters can look darker. The table of
// gray 16-bit pixels is, as in the original, only filled the first time, for the format of that time, even if that has 32 bits,
// so that it is wrong for each one that has its colors in other places; and its entries for white are 255, which is all of the blue and
// some or all of the green in 16 bits, but no red.
// @retail 0x3eab30
void __stdcall convert_set_surface(u32 surface)
{
	s32 i, y, pixel, red, green, blue;

	if (g_has_time_stamp == 0)
		test_time_stamp();
	// where the parts of a 16-bit pixel are; those of 32 bits lose nothing
	switch (surface)
	{
	case k_surface_5551:
	case k_surface_555:
		FORMAT(3, 3, 5, 3, 10, 0x4210421, 0x25422542, 0x7fe07fe0)
		break;
	case k_surface_565:
		FORMAT(3, 2, 5, 3, 11, 0x8410841, 0x25422542, 0x7fe07fe0)
		break;
	case k_surface_4444:
		FORMAT(4, 4, 4, 4, 8, 0x1110111, 0x12a112a1, 0x7ff07ff0)
		break;
	case k_surface_466:
		FORMAT(2, 2, 6, 4, 12, 0x11041104, 0x12a112a1, 0x7ff07ff0)
		break;
	case k_surface_556:
		FORMAT(2, 3, 6, 3, 11, 0x8420842, 0x25422542, 0x7fe07fe0)
		break;
	default:
		g_blue_lost[0] = 0;
		g_blue_place[0] = 0;
		g_green_lost[0] = 0;
		g_green_place[0] = 0;
		g_red_lost[0] = 0;
		g_red_place[0] = 0;
		break;
	}
	// the tables of the parts: for 16 bits whenever the format is another one than the last with 16 bits, for 32 bits only once
	if (g_blue_lost[0] != 0)
	{
		if (g_table_surface != surface)
		{
			if (g_table_surface == -1)
			{
				// the levels, which nothing reads
				for (i = 0; i <= 16; i++)
					g_light_times_4[i] = 0;
				for (i = 17; i <= 234; i++)
					g_light_times_4[i] = LEVEL(i) * 4;
				for (i = 235; i < 256; i++)
					g_light_times_4[i] = 255 * 4;
			}
			// single pixels, then two pixels at once
			FILL_PART(g_blue_16_table, i >> g_blue_lost[0], blue, (1 << (8 - g_blue_lost[0])) - 1)
			FILL_PART(g_green_16_table, (i >> g_green_lost[0]) << g_green_place[0], green,
				((1 << (8 - g_green_lost[0])) - 1) << g_green_place[0])
			FILL_PART(g_red_16_table, (i >> g_red_lost[0]) << g_red_place[0], red,
				((1 << (8 - g_red_lost[0])) - 1) << g_red_place[0])
			FILL_PART(g_blue_16_twice, (i >> g_blue_lost[0]) * k_in_both_halves, blue, blue * k_in_both_halves)
			FILL_PART(g_green_16_twice, ((i >> g_green_lost[0]) << g_green_place[0]) * k_in_both_halves, green, green * k_in_both_halves)
			FILL_PART(g_red_16_twice, ((i >> g_red_lost[0]) << g_red_place[0]) * k_in_both_halves, red, red * k_in_both_halves)
			g_table_surface = surface;
		}
	}
	else
	{
		if (g_tables_32_filled != 1)
		{
			for (i = 0; i < 256; i++)
			{
				y = i <= 16 ? 0 : i >= 235 ? 255 : LEVEL(i);
				g_light_32[i] = &g_parts_32[256 + y];
				g_parts_32[i] = 0;
				g_parts_32[256 + i] = i;
				g_parts_32[512 + i] = 255;
				g_gray_32[i] = (((y << 8) | y) << 8) | y;
			}
			g_tables_32_filled = 1;
		}
	}
	// only the first time: the color differences, which are the same for all formats, and the gray 16-bit pixels, which are not
	if (!g_difference_tables_filled)
	{
		// what a color difference adds: -0.81 of V and -0.39 of U to green, 1.59 of V to red, 2.02 of U to blue
		FILL(TABLE(_table_v_green), (128 - i) * 26635 / 32768)
		FILL(TABLE(_table_u_green), (128 - i) * 12804 / 32768)
		FILL(TABLE(_table_v_red), (i - 128) * 52253 / 32768)
		FILL(TABLE(_table_u_blue), (i - 128) * 66084 / 32768)
		FILL(TABLE(_table_mmx_v_green), (TABLE(_table_v_green)[i] & 0xffff) * k_in_both_halves)
		FILL(TABLE(_table_mmx_u_green), (TABLE(_table_u_green)[i] & 0xffff) * k_in_both_halves)
		FILL(TABLE(_table_mmx_v_red), (TABLE(_table_v_red)[i] & 0xffff) * k_in_both_halves)
		FILL(TABLE(_table_mmx_u_blue), (TABLE(_table_u_blue)[i] & 0xffff) * k_in_both_halves)
		// the gray 16-bit pixels
		for (i = 0; i <= 16; i++)
			g_gray_16[i] = 0;
		for (i = 17; i <= 234; i++)
		{
			y = LEVEL(i);
			g_gray_16[i] = ((y >> g_red_lost[0]) << g_red_place[0]) | ((y >> g_green_lost[0]) << g_green_place[0]) | (y >> g_blue_lost[0]);
		}
		for (i = 235; i < 256; i++)
			g_gray_16[i] = 255;
		for (i = 0; i < 256; i++)
		{
			pixel = g_gray_16[i];
			g_gray_16_twice[i] = (pixel << 16) | pixel;
		}
		g_difference_tables_filled = 1;
	}
}
