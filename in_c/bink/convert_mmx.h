// What the C versions of the fast picture converters share. The variables and tables are those of src/bink/convert_body.h, and the functions have
// the names and the parameter of the ones in assembly, also the _mmx, so that they can stand in the tables of a pixel format (s_converter) in place
// of those. src/bink/convert.c calls them from there.
//
// Every one converts two rows of the picture, which share their row of U and V, and moves the pointers of what it uses behind the last pixel
// (rgba5551_odd_mmx does it differently for the transparency). `fours` is the length of one row in groups of four pixels, at least 1.
//
// A picture has a brightness (Y) for each pixel, and two color differences (U and V) for each two pixels side by side in both rows. 16 is black, 235
// white, and a U or V of 128 adds no color.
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

// What a value of U or V adds to a part of a pixel (convert_set_surface in src/bink/convert_tables.c fills them): 2.02 * (U - 128) to blue,
// -0.39 * (U - 128) - 0.81 * (V - 128) to green, 1.59 * (V - 128) to red. The other four tables have the same numbers in the form that MMX wants.
enum e_difference_table
{
	_table_u_blue,
	_table_v_green,
	_table_u_green,
	_table_v_red,
	k_difference_table_count = 8
};
extern s32 g_difference_tables[k_difference_table_count][256];

// The brightness from 16 to 235 becomes a level from 0 to 255, so it counts 1.164 = 255 / 219, here with 14 bits after the point. The rest
// behind the point is cut off, so white comes out as 254.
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

// Tells what a converter with colors does.
typedef struct s_color_format
{
	make_pixel make;
	u32 pixel_size;    // bytes
	u32 width;         // how often each pixel is written: 1, or 2 if the picture is doubled in width
	int has_alpha;     // the transparency is read
} s_color_format;

void convert_color_rows(const s_color_format *format, u32 fours, u32 odd);

// Gives the pixel of a brightness without color.
typedef u32 (*make_gray_pixel)(u8 brightness);

void convert_gray_rows(make_gray_pixel make, u32 pixel_size, u32 width, u32 fours);

u32 level_of(u8 brightness, u32 scale, u32 point);

#endif
