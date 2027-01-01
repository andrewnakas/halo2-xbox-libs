// Packs two rows into YUY2. Each pair of pixels occupies four bytes in order Y0, U, Y1, V.
// The C version of src/bink/convert_yuy2_mmx.asm.
#include "convert_mmx.h"

#define k_no_color 0x80

// Writes two pixels and returns the place after them.
static u8 *put_pair(u8 *to, u8 first, u8 second, u8 u, u8 v)
{
	to[0] = first;
	to[1] = u;
	to[2] = second;
	to[3] = v;
	return to + 4;
}

// Writes `count` input pixels in pairs. Gray pairs use neutral U and V. In wide mode each input pixel fills a pair.
static void yuy2_row(u8 **to, u8 **from, u32 count, int colors, int wide)
{
	u32 i;

	for (i = 0; i < count; i += 2)
	{
		u8 first = (*from)[i], second = (*from)[i + 1];
		u8 u = colors ? g_place.from_u[i / 2] : k_no_color, v = colors ? g_place.from_v[i / 2] : k_no_color;

		if (wide)
		{
			*to = put_pair(*to, first, first, u, v);
			*to = put_pair(*to, second, second, u, v);
		}
		else
		{
			*to = put_pair(*to, first, second, u, v);
		}
	}
	*from += count;
}

static void yuy2_rows(u32 fours, int colors, int wide)
{
	yuy2_row(&g_place.to, &g_place.from, fours * 4, colors, wide);
	yuy2_row(&g_place.to_2, &g_place.from_2, fours * 4, colors, wide);
	if (colors)
	{
		g_place.from_u += fours * 2;
		g_place.from_v += fours * 2;
	}
}

// Converts two rows with colors. The original takes 8 pixels at a time, so `fours` is even there.
// Stands for 0x3f3df0.
void yuy2_mmx(u32 fours)
{
	yuy2_rows(fours, 1, 0);
}

// Converts two rows with colors, doubled in width.
// Stands for 0x3f3f80.
void yuy2_wide_mmx(u32 fours)
{
	yuy2_rows(fours, 1, 1);
}

// Converts two rows without colors.
// Stands for 0x3f4040.
void yuy2_gray_mmx(u32 fours)
{
	yuy2_rows(fours, 0, 0);
}

// Converts two rows without colors, doubled in width.
// Stands for 0x3f3ee0.
void yuy2_wide_gray_mmx(u32 fours)
{
	yuy2_rows(fours, 0, 1);
}
