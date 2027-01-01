// Converts two rows at a time. Start with convert_color_rows or convert_gray_rows. These loops replace the macros in src/bink/convert_mmx.inc.
#include "convert_mmx.h"

// Scales brightness above black. The scale has `point` fractional bits. Keep levels above 255 until after adding color.
u32 level_of(u8 brightness, u32 scale, u32 point)
{
	return brightness > k_black ? (brightness - k_black) * scale >> point : 0;
}

// Adds one color adjustment and clamps the result to a byte.
static u32 part_of(u32 level, s32 color_delta)
{
	s32 part = (s32)level + color_delta;

	return part < 0 ? 0 : part > k_highest_level ? k_highest_level : (u32)part;
}

// Returns what a value of U or V adds, from one of the tables.
static s32 difference(u32 table, u8 value)
{
	return (int16_t)g_difference_tables[table][value];
}

// Converts Y, U and V to blue, green and red. Combine both green adjustments before clipping.
static s_parts color_parts(u8 brightness, u8 u, u8 v)
{
	u32 level = level_of(brightness, k_scale, k_scale_point);
	s_parts parts;

	parts.blue = part_of(level, difference(_table_mmx_u_blue, u));
	parts.green = part_of(level, difference(_table_mmx_u_green, u) + difference(_table_mmx_v_green, v));
	parts.red = part_of(level, difference(_table_mmx_v_red, v));
	return parts;
}

// Writes a pixel `width` times side by side, the lowest byte first, and returns the place after it.
static u8 *put_pixel(u8 *to, u32 pixel, u32 size, u32 width)
{
	u32 i;

	for (; width > 0; width--)
	{
		for (i = 0; i < size; i++)
		{
			*to++ = (u8)(pixel >> 8 * i);
		}
	}
	return to;
}

// Converts a row. Advances the output and brightness pointers, and alpha if used. The second row uses the same color samples.
static void color_row(const s_color_format *format, u8 **to, u8 **from, u8 **alpha, u32 count, u32 odd)
{
	u32 i;

	for (i = 0; i < count; i++)
	{
		u32 pair = (i + odd) / 2;        // Starting on an odd column gives pairs 0, 1, 1, 2 instead of 0, 0, 1, 1.
		s_parts parts = color_parts((*from)[i], g_place.from_u[pair], g_place.from_v[pair]);

		*to = put_pixel(*to, format->make(parts, format->has_alpha ? (*alpha)[i] : 0), format->pixel_size, format->width);
	}
	*from += count;
	if (format->has_alpha)
	{
		*alpha += count;
	}
}

// Converts two color rows. Set `odd` to 1 for an odd starting column. The last U and V then serve the next call too.
void convert_color_rows(const s_color_format *format, u32 fours, u32 odd)
{
	u32 count = fours * 4;

	color_row(format, &g_place.to, &g_place.from, &g_place.alpha, count, odd);
	color_row(format, &g_place.to_2, &g_place.from_2, &g_place.alpha_2, count, odd);
	g_place.from_u += count / 2;
	g_place.from_v += count / 2;
}

// Writes a gray row and advances both pointers.
static void gray_row(make_gray_pixel make, u32 pixel_size, u32 width, u8 **to, u8 **from, u32 count)
{
	for (; count > 0; count--)
	{
		u8 brightness = **from;

		(*from)++;
		*to = put_pixel(*to, make(brightness), pixel_size, width);
	}
}

// Converts two rows without colors. The pointers to U, V and the transparency stay.
void convert_gray_rows(make_gray_pixel make, u32 pixel_size, u32 width, u32 fours)
{
	gray_row(make, pixel_size, width, &g_place.to, &g_place.from, fours * 4);
	gray_row(make, pixel_size, width, &g_place.to_2, &g_place.from_2, fours * 4);
}
