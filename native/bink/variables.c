// The variables that src/bink only declares: those that begin empty, and tables that are calculated. The other tables come from the executable:
// from_executable.c.
#include "bink_lib.h"
#include "../src/bink/convert_body.h"      // beside the copy of the headers that build.py makes
#include "values.h"

// ---- what begins empty

s32 g_movie_uses_mmx;

// The converters fill these in before they read them. The three for gray begin with numbers in the original, which nobody uses.
u32 g_mmx_gray_to_16[2], g_mmx_scale_16[2], g_mmx_top_16[2];
u32 g_blue_place[2], g_green_place[2], g_red_place[2], g_blue_lost[2], g_green_lost[2], g_red_lost[2];
u32 g_light_16[256], g_alpha_4444[256], g_gray_16[256], g_gray_32[256];
u32 *g_light_32[256];
u32 g_blue_16_table[768 + 4], g_green_16_table[768 + 4], g_red_16_table[768];
s_convert_place g_place;
s32 g_difference_tables[k_difference_table_count][256];

// ---- what is calculated. The sources declare these as constants, so they have other names here, and those for the linker

u32 filled_first_masks[16] LINKED_AS(g_first_color_masks), filled_second_masks[16] LINKED_AS(g_second_color_masks);
u32 filled_first_masks_wide[4] LINKED_AS(g_first_color_masks_wide), filled_second_masks_wide[4] LINKED_AS(g_second_color_masks_wide);
float g_band_levels[256];

CALCULATED(uint32_t, g_first_color_masks, filled_first_masks, 16, 0x43bed0)
CALCULATED(uint32_t, g_second_color_masks, filled_second_masks, 16, 0x43be90)
CALCULATED(uint32_t, g_first_color_masks_wide, filled_first_masks_wide, 4, 0x43bf20)
CALCULATED(uint32_t, g_second_color_masks_wide, filled_second_masks_wide, 4, 0x43bf10)
CALCULATED(float, g_band_levels, g_band_levels, 256, 0x570a90)

// Makes the masks for `count` pixels of two colors: bit n of an index says whether pixel n has the second color, and its bits are set in that color's mask.
static void make_masks(u32 *first, u32 *second, int count)
{
	const int bits = 32 / count;
	const u32 pixel = 0xffffffff >> (32 - bits);

	for (int index = 0; index < 1 << count; index++)
	{
		second[index] = 0;
		for (int n = 0; n < count; n++)
			if (index >> n & 1)
				second[index] |= pixel << n * bits;
		first[index] = ~second[index];
	}
}

// Every bit is that of the original on any computer: a double has 29 bits more than a float, and no level is so near to the middle between two floats that
// the last places of `pow` could decide.
AT_THE_START(calculate_tables)
{
	make_masks(filled_first_masks, filled_second_masks, 4);
	make_masks(filled_first_masks_wide, filled_second_masks_wide, 2);
	for (int i = 0; i < 256; i++)
		g_band_levels[i] = (float)pow(10.0, 0.0664 * i);
}
