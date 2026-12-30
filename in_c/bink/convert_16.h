// The pixels with 16 bits of the fast converters. Which bits are blue, green and red is in these variables, which convert_set_surface
// (src/bink/convert_tables.c) sets for the format of the surface.
#ifndef IN_C_BINK_CONVERT_16_H
#define IN_C_BINK_CONVERT_16_H

#include "convert_mmx.h"

extern u32 g_blue_place[2], g_green_place[2], g_red_place[2];    // the lowest bit of each part; the second entry is always 0
extern u32 g_blue_lost[2], g_green_lost[2], g_red_lost[2];       // how many of its 8 bits are lost

static inline u32 make_pixel_16(s_parts parts, u8 alpha)
{
	(void)alpha;
	return parts.blue >> g_blue_lost[0] << g_blue_place[0] | parts.green >> g_green_lost[0] << g_green_place[0]
		| parts.red >> g_red_lost[0] << g_red_place[0];
}

#endif
