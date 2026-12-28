// The tables of the converters: convert_set_surface fills them for the pixel format of a surface. Included by convert.c,
// whose functions must see these variables.
// @flags /O2
#define PIXEL u32
#include "convert_body.h"

static s32 g_has_time_stamp;               // the processor has a time stamp counter: 1 = yes, -1 = no, 0 = not tested yet

// The eight tables of color differences, one behind the other: 0 = U to blue, 1 = V to green, 2 = U to green, 3 = V to red,
// and 4 to 7 the same with the value in both halves, for MMX.
#define TABLE(number) (g_u_blue + (number) * 256)

static s32 g_difference_tables_filled;     // the tables of color differences and of 16-bit gray are filled
static s32 g_tables_32_filled;             // the tables for 32 bits are filled
static u32 g_table_surface = 0xffffffff;   // the 16-bit format that the tables are filled for

// what the MMX converters for 16-bit gray multiply with and cut with, twice each
static u32 g_mmx_gray_to_16[2] = { 0, 0 };
static u32 g_mmx_scale_16[2] = { 0, 0 };
static u32 g_mmx_top_16[2] = { 0, 0 };

// where the parts of a 16-bit pixel stand, and how many of their 8 bits are lost
static u32 g_blue_place[2];
static u32 g_green_place[2];
static u32 g_red_place[2];
static u32 g_blue_lost[2];
static u32 g_green_lost[2];
static u32 g_red_lost[2];

static s32 g_light_times_4[256];           // brightness, times four; nothing reads it
static u32 g_blue_16_table[768 + 4];       // a part of the pixel for -256 to 511, cut to 0 to 255
static u32 g_green_16_table[768 + 4];
static u32 g_red_16_table[768];
static u32 g_blue_16_twice[768 + 4];       // the same for two pixels; nothing reads these three
static u32 g_green_16_twice[768 + 4];
static u32 g_red_16_twice[768];
static u32 g_parts_32[768];                // a value of -256 to 511 cut to 0 to 255
static u32 g_gray_16_twice[256];           // two gray pixels of 16 bits; nothing reads it

// Brightness 16 to 235 as a level. As in the original the factor is 0.98; 0 to 255 would need 1.164, which the MMX
// converters take.
#define LEVEL(i) (((i) - 16) * 32173 / 32768)

// Tests whether the processor has a time stamp counter, by using it.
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

// sets the places of the parts, and the values for MMX: gray_to_16, scale, top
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

#define FILL(table, value) \
	for (i = 0; i < 256; i++) \
		(table)[i] = value;

// Fills the tables that the converters for this pixel format (k_surface_...) need, if they are not filled already; for any other
// number those for 32 bits. As in the original the 16-bit table for gray is only filled the first time, for the format of that
// time, and its brightest entries are 255 instead of white.
// @retail 0x3eab30
void __stdcall convert_set_surface(u32 surface)
{
	s32 i, y, red, green, blue;

	if (g_has_time_stamp == 0)
		test_time_stamp();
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
	case k_surface_664:
		FORMAT(2, 2, 6, 4, 12, 0x11041104, 0x12a112a1, 0x7ff07ff0)
		break;
	case k_surface_655:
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
	if (g_blue_lost[0] != 0)
	{
		if (g_table_surface != surface)
		{
			if (g_table_surface == -1)
			{
				for (i = 0; i <= 16; i++)
					g_light_times_4[i] = 0;
				for (i = 17; i <= 234; i++)
					g_light_times_4[i] = LEVEL(i) * 4;
				for (i = 235; i < 256; i++)
					g_light_times_4[i] = 255 * 4;
			}
			FILL(g_blue_16_table, 0)
			FILL(g_blue_16_table + 256, i >> g_blue_lost[0])
			blue = (1 << (8 - g_blue_lost[0])) - 1;
			FILL(g_blue_16_table + 512, blue)
			FILL(g_green_16_table, 0)
			FILL(g_green_16_table + 256, (i >> g_green_lost[0]) << g_green_place[0])
			green = ((1 << (8 - g_green_lost[0])) - 1) << g_green_place[0];
			FILL(g_green_16_table + 512, green)
			FILL(g_red_16_table, 0)
			FILL(g_red_16_table + 256, (i >> g_red_lost[0]) << g_red_place[0])
			red = ((1 << (8 - g_red_lost[0])) - 1) << g_red_place[0];
			FILL(g_red_16_table + 512, red)
			FILL(g_blue_16_twice, 0)
			FILL(g_blue_16_twice + 256, (i >> g_blue_lost[0]) * 0x10001)
			blue *= 0x10001;
			FILL(g_blue_16_twice + 512, blue)
			FILL(g_green_16_twice, 0)
			FILL(g_green_16_twice + 256, ((i >> g_green_lost[0]) << g_green_place[0]) * 0x10001)
			green *= 0x10001;
			FILL(g_green_16_twice + 512, green)
			FILL(g_red_16_twice, 0)
			FILL(g_red_16_twice + 256, ((i >> g_red_lost[0]) << g_red_place[0]) * 0x10001)
			red *= 0x10001;
			FILL(g_red_16_twice + 512, red)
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
	if (!g_difference_tables_filled)
	{
		// what a color difference adds: 1.59 of V to red, 2.02 of U to blue, -0.81 of V and -0.39 of U to green
		for (i = 0; i < 256; i++)
			TABLE(1)[i] = (128 - i) * 26635 / 32768;
		for (i = 0; i < 256; i++)
			TABLE(2)[i] = (128 - i) * 12804 / 32768;
		for (i = 0; i < 256; i++)
			TABLE(3)[i] = (i - 128) * 52253 / 32768;
		for (i = 0; i < 256; i++)
			TABLE(0)[i] = (i - 128) * 66084 / 32768;
		for (i = 0; i < 256; i++)
			TABLE(5)[i] = (TABLE(1)[i] & 0xffff) * 0x10001;
		for (i = 0; i < 256; i++)
			TABLE(6)[i] = (TABLE(2)[i] & 0xffff) * 0x10001;
		for (i = 0; i < 256; i++)
			TABLE(7)[i] = (TABLE(3)[i] & 0xffff) * 0x10001;
		for (i = 0; i < 256; i++)
			TABLE(4)[i] = (TABLE(0)[i] & 0xffff) * 0x10001;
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
			y = g_gray_16[i];
			g_gray_16_twice[i] = (y << 16) | y;
		}
		g_difference_tables_filled = 1;
	}
}
