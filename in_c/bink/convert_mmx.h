// Fast picture converters for src/bink/convert.c. Each call converts two rows and advances the pointers it uses in g_place.
// `fours` counts groups of four input pixels per row. Pass at least one group. The original eight-pixel loops require an even count.
// Each pixel has its own brightness (Y). A two-by-two square shares one pair of color differences (U and V).
// Y runs from black at 16 to white at 235. U and V are neutral at 128. See rgba5551_odd_mmx for its unusual alpha pointers.
#ifndef IN_C_BINK_CONVERT_MMX_H
#define IN_C_BINK_CONVERT_MMX_H

#include <stdint.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef int32_t s32;

// Where the converters read and write.
typedef struct s_convert_place
{
	u8 *to;          // the surface, first row
	u8 *to_2;        // second row
	u8 *from;        // brightness, first row
	u8 *from_2;      // second row
	u8 *from_u;      // U, a byte for two pixels of both rows
	u8 *from_v;      // V, the same
	u8 *alpha;       // transparency, first row
	u8 *alpha_2;     // second row
	s32 pitch;       // for the slow converters
	u8 *surface;     // nothing reads it
} s_convert_place;

extern s_convert_place g_place;

// convert_set_surface in src/bink/convert_tables.c fills all eight tables on its first call. The first four serve the slow converters.
// The MMX tables repeat each signed 16-bit color adjustment in both halves of a word. For u = U - 128 and v = V - 128,
// blue gains about 2.02*u, green gains -0.39*u - 0.81*v and red gains 1.59*v.
enum e_difference_table
{
	_table_mmx_u_blue = 4,
	_table_mmx_v_green,
	_table_mmx_u_green,
	_table_mmx_v_red,
	k_difference_table_count
};
extern s32 g_difference_tables[k_difference_table_count][256];

// Scale Y above black by 19077 / 2^14 (about 1.164). Dropping the fractional bits gives 254 at Y = 235.
#define k_black 16
#define k_scale 19077
#define k_scale_point 14
#define k_highest_level 255

// Blue, green and red of a pixel, 0 to 255 each.
typedef struct s_parts
{
	u32 blue, green, red;
} s_parts;

// Puts the parts and the transparency together to a pixel in the format of the surface.
typedef u32 (*make_pixel)(s_parts parts, u8 alpha);

// Describes how to pack and repeat each color pixel.
typedef struct s_color_format
{
	make_pixel make;
	u32 pixel_size;    // bytes
	u32 width;         // how often each pixel is written: 1, or 2 if the picture is doubled in width
	int has_alpha;     // the transparency is read
} s_color_format;

void convert_color_rows(const s_color_format *format, u32 fours, u32 odd);

// Packs one gray pixel from its brightness.
typedef u32 (*make_gray_pixel)(u8 brightness);

void convert_gray_rows(make_gray_pixel make, u32 pixel_size, u32 width, u32 fours);

u32 level_of(u8 brightness, u32 scale, u32 point);

#endif
