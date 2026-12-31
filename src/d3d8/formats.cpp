// The sizes and formats of surfaces and textures. Begin with d3d_level_size, and for how a texture lies in memory with d3d_find_level: all levels of
// a face one after the other, then the next face at a multiple of 128 bytes.
//
// The sizes of swizzled and compressed textures are kept as logarithms (to the base 2). Compressed ones are stored in blocks of 4 x 4 pixels: a level
// can be smaller than that, but it takes the memory of a whole block. So where bytes are counted, no logarithm of the width or height of a compressed
// one is less than 2 (`least_log`).
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"

// Returns the number of the lowest bit that is set, which is the logarithm of a power of 2. For 0 the result means nothing.
// @retail 0x3fd770
dword __fastcall d3d_lowest_bit(dword value)
{
	__asm
	{
		mov ecx, value
		bsf eax, ecx
	}
}

// Returns the format with the same pixels that is stored line by line; others come back as they are.
// @retail 0x3fd780
dword __stdcall d3d_linear_format(dword format)
{
	switch (format)
	{
	case k_format_a8r8g8b8:
		format = k_format_linear_a8r8g8b8;
		break;
	case k_format_x8r8g8b8:
		format = k_format_linear_x8r8g8b8;
		break;
	case k_format_r5g6b5:
		format = k_format_linear_r5g6b5;
		break;
	case k_format_x1r5g5b5:
		format = k_format_linear_x1r5g5b5;
		break;
	case k_format_a1r5g5b5:
		format = k_format_linear_a1r5g5b5;
		break;
	case k_format_d16:
		format = k_format_linear_d16;
		break;
	case k_format_d24s8:
		format = k_format_linear_d24s8;
		break;
	case k_format_f16:
		format = k_format_linear_f16;
		break;
	case k_format_f24s8:
		format = k_format_linear_f24s8;
		break;
	}
	return format;
}

#define k_tile_pitch_count 26
// The pitches that a tile can have, in bytes, the smallest first: 4, 5, 6 or 7 times a power of 2; below 0x400 there are only two.
extern const dword g_tile_pitches[k_tile_pitch_count];

// Returns the smallest pitch that a tile can have for a surface of `width` pixels, in bytes; if none is large enough, the plain
// pitch, rounded up to 64.
// @retail 0x3fd820
dword __stdcall d3d_tile_pitch(dword format, dword width)
{
	dword pitch = ROUND_TO_PITCH((g_format_properties[format] & k_property_bits) * width >> 3);
	for (dword i = 0; i < k_tile_pitch_count; i++)
	{
		if (pitch <= g_tile_pitches[i])
			return g_tile_pitches[i];
	}
	return pitch;
}

// Gives the sizes of a swizzled surface: their logarithms at the places that NV097_SET_SURFACE_FORMAT wants, and
// NV097_SET_SURFACE_FORMAT_SWIZZLE.
#define SWIZZLED_SIZE(surface) \
	(((surface)->format & k_header_log_width | NV097_SET_SURFACE_FORMAT_SWIZZLE << 4) >> 4 | (surface)->format & k_header_log_height)

// Returns formats and arrangement of render target and depth buffer in the chip's form. Without a depth buffer it takes a format of 32 bits if the
// target has 32 bits for a pixel, else one of 16.
// @retail 0x3fd860
dword __stdcall d3d_target_format(s_surface *target, s_surface *depth)
{
	dword mode;
	bool swizzled;
	int code = target->format_code();
	// the target: its colors, and whether its pixels lie in rows or are swizzled
	switch (code)
	{
	case k_format_a8r8g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_A8R8G8B8;
		swizzled = true;
		break;
	case k_format_linear_a8r8g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_A8R8G8B8;
		swizzled = false;
		break;
	case k_format_x8r8g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_X8R8G8B8_Z8R8G8B8;
		swizzled = true;
		break;
	case k_format_linear_x8r8g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_X8R8G8B8_Z8R8G8B8;
		swizzled = false;
		break;
	case k_format_r5g6b5:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_R5G6B5;
		swizzled = true;
		break;
	case k_format_linear_r5g6b5:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_R5G6B5;
		swizzled = false;
		break;
	case k_format_x1r5g5b5:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_X1R5G5B5_Z1R5G5B5;
		swizzled = true;
		break;
	case k_format_linear_x1r5g5b5:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_X1R5G5B5_Z1R5G5B5;
		swizzled = false;
		break;
	case k_format_linear_l8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_B8;
		swizzled = false;
		break;
	case k_format_linear_g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_G8B8;
		swizzled = false;
		break;
	default:
		NOT_REACHED;
	}
	if (swizzled)
		mode |= SWIZZLED_SIZE(target);
	else
		mode |= NV097_SET_SURFACE_FORMAT_PITCH;
	// the depth buffer
	if (depth != 0)
	{
		switch (depth->format_code())
		{
		case k_format_d24s8:
		case k_format_f24s8:
		case k_format_linear_d24s8:
		case k_format_linear_f24s8:
			mode |= NV097_SET_SURFACE_FORMAT_ZETA_Z24S8;
			return mode;
		case k_format_d16:
		case k_format_f16:
		case k_format_linear_d16:
		case k_format_linear_f16:
			mode |= NV097_SET_SURFACE_FORMAT_ZETA_Z16;
			return mode;
		}
		return mode;
	}
	if ((g_format_properties[code] & k_property_bits) == 32)
		mode |= NV097_SET_SURFACE_FORMAT_ZETA_Z24S8;
	else
		mode |= NV097_SET_SURFACE_FORMAT_ZETA_Z16;
	return mode;
}

// Finds the largest value that a depth buffer of this format can hold, as a float; for 24 bits with a float the library takes 1e30.
// @retail 0x3fd970
void __stdcall d3d_depth_scale(float *scale, s_surface *depth)
{
	switch (depth->format_code())
	{
	case k_format_d16:
	case k_format_linear_d16:
		*scale = k_highest_d16;
		break;
	case k_format_d24s8:
	case k_format_linear_d24s8:
		*scale = k_highest_d24;
		break;
	case k_format_f16:
	case k_format_linear_f16:
		*scale = k_highest_f16;
		break;
	case k_format_f24s8:
	case k_format_linear_f24s8:
		*scale = k_highest_f24;
		break;
	default:
		NOT_REACHED;
	}
}

// Returns the larger of two numbers with a sign.
__forceinline int maximum(int a, int b) { return a > b ? a : b; }

// Sets `pitch` to the bytes of a line of `width` pixels, at `bits` for each; for a compressed format to those of a line of blocks. A block of 4 x 4
// pixels takes 8 bytes in DXT1 and 16 in the other two, so 2 or 4 for each pixel of the width. A macro, because an inline function gives other code.
#define SET_LINE_BYTES(pitch, format, width, bits) \
	switch (format) \
	{ \
	case k_format_dxt1: \
		pitch = (width) * 2; \
		break; \
	case k_format_dxt3: \
	case k_format_dxt5: \
		pitch = (width) * 4; \
		break; \
	default: \
		pitch = (width) * (bits) >> 3; \
	}

// Calculates size, pitch and bytes of one level of a surface; of a volume the bytes of one slice. The pitch of a compressed one is that of a line of
// blocks. A linear surface has only one level, so `level` is not looked at.
// @retail 0x3fd9c0
void __stdcall d3d_level_size(const s_surface *surface, int level, dword *out_width, dword *out_height, dword *out_depth, dword *out_pitch,
	dword *out_bytes)
{
	dword size = surface->size;
	if (size == 0)
	{
		dword format = surface->format;
		int log_width = (int)LOG_WIDTH(format) - level;
		int log_height = (int)LOG_HEIGHT(format) - level;
		int log_depth = (int)LOG_DEPTH(format) - level;
		dword bits = g_format_properties[surface->format_code()] & k_property_bits;
		*out_height = 1 << (log_height <= 0 ? 0 : log_height);
		*out_depth = 1 << (log_depth <= 0 ? 0 : log_depth);
		*out_width = 1 << (log_width <= 0 ? 0 : log_width);
		int code = surface->format_code();
		int least_log = is_compressed(code) ? 2 : 0;
		dword columns = 1 << maximum(least_log, log_width);
		dword rows = 1 << maximum(least_log, log_height);
		SET_LINE_BYTES(*out_pitch, code, columns, bits)
		*out_bytes = rows * columns * bits >> 3;
	}
	else
	{
		*out_width = LINEAR_WIDTH(size);
		*out_height = LINEAR_HEIGHT(size);
		*out_depth = 1;
		*out_pitch = LINEAR_PITCH(size);
		*out_bytes = *out_height * *out_pitch;
	}
}

// the public D3DUSAGE_ numbers
#define k_usage_render_target 1
#define k_usage_depth_buffer 2

struct s_description { dword format, type, usage, bytes, multisample, width, height; };
CHECK_SIZE(s_description, 0x1c);

// Fills in the title's description of one level of a surface. The samples are those of the device if its pixels are those of the back buffer,
// else one.
// @retail 0x3fdb20
void __stdcall d3d_describe_level(const s_surface *surface, dword level, s_description *description)
{
	description->format = surface->format_code();
	description->type = d3d_resource_type(surface);
	description->usage = 0;
	if (level == 0)
	{
		byte properties = g_format_properties[surface->format_code()];
		if (properties & k_property_target)
			description->usage = k_usage_render_target;
		else if (properties & k_property_depth)
			description->usage = k_usage_depth_buffer;
	}
	s_device *device = g_current_device;
	if (surface->data == device->back_buffer->data)
		description->multisample = device->multisample;
	else
		description->multisample = k_multisample_none;
	dword width, height, bytes, depth, pitch;
	d3d_level_size(surface, level, &width, &height, &depth, &pitch, &bytes);
	description->width = width;
	description->height = height;
	description->bytes = bytes;
}

#define ROUND_TO_FACE(bytes) ((bytes) + 127 & ~127)      // each face of a cube begins at a multiple of 128 bytes

// Goes on to the next smaller level: halves the three sizes, which are given as logarithms. None gets smaller than one pixel.
__forceinline void halve(dword &log_width, dword &log_height, dword &log_depth)
{
	if (log_width > 0)
		log_width--;
	if (log_height > 0)
		log_height--;
	if (log_depth > 0)
		log_depth--;
}

// Finds one level of one face of a texture: its address for the processor, pitch and bytes (of a volume those of one slice), and the header words
// of a surface for it. A linear one has only one level and face, so the two numbers are not looked at.
// @retail 0x3fdbc0
void __stdcall d3d_find_level(const s_surface *surface, dword face, dword level, dword *out_data, dword *out_pitch, dword *out_bytes,
	dword *out_format, dword *out_size)
{
	dword data = surface->data | k_cached_address;
	dword bits = g_format_properties[surface->format_code()] & k_property_bits;
	dword size = surface->size;
	dword pitch, bytes;
	if (size == 0)
	{
		dword format = surface->format;
		dword log_width = LOG_WIDTH(format);
		dword log_height = LOG_HEIGHT(format);
		dword log_depth = LOG_DEPTH(format);
		dword least_log = is_compressed(surface->format_code()) ? 2 : 0;
		// each face has all levels, and the next one begins at a multiple of 128 bytes
		if (face != 0)
		{
			dword w = log_width;
			dword h = log_height;
			dword d = log_depth;      // is counted down but not used: a cube has no depth
			dword i = (surface->format & k_header_levels) >> 16;
			dword total = 0;
			for (; i != 0; i--)
			{
				total += (1 << (larger(w, least_log) + larger(h, least_log))) * bits >> 3;
				halve(w, h, d);
			}
			data += ROUND_TO_FACE(total) * face;
		}
		// the levels in front of the wanted one
		for (dword i = level; i != 0; i--)
		{
			data += (1 << (larger(log_width, least_log) + larger(log_height, least_log) + log_depth)) * bits >> 3;
			halve(log_width, log_height, log_depth);
		}
		// the sizes are those of the level now; in the header they replace those of the texture
		dword new_format = ((log_depth << 4 | log_height) << 4 | log_width) << 20 | surface->format & k_header_below_log_width;
		log_width = larger(log_width, least_log);
		log_height = larger(log_height, least_log);
		SET_LINE_BYTES(pitch, (int)surface->format_code(), 1 << log_width, bits)
		bytes = (1 << (log_height + log_width)) * bits >> 3;
		*out_format = new_format;
		*out_size = surface->size;
	}
	else
	{
		pitch = LINEAR_PITCH(size);
		bytes = LINEAR_HEIGHT(size) * pitch;
		*out_format = surface->format;
		*out_size = surface->size;
	}
	*out_data = data;
	*out_pitch = pitch;
	*out_bytes = bytes;
}

// Makes the two header words of a new texture, and returns its size in bytes. With `levels` 0 it gets all levels. A linear one has memory for a
// single level; a larger number only goes into its header. `pitch` counts only for linear ones; with 0 it is the bytes of a line, rounded up to a
// multiple of 64. Sizes of swizzled and compressed ones must be powers of 2, which is not checked.
// @retail 0x3fde00
dword __stdcall d3d_make_format(dword width, dword height, dword depth, dword levels, dword format, dword pitch, dword cube, dword volume,
	dword *out_format, dword *out_size)
{
	byte properties = g_format_properties[format];
	dword bits = properties & k_property_bits;
	dword bytes = 0;
	dword log_width, log_height, log_depth;
	dword linear_width, linear_height;      // the size of a linear one, else 0
	// swizzled or compressed, with sizes as logarithms
	if ((properties & k_property_swizzled) || is_compressed(format))
	{
		log_width = d3d_lowest_bit(width);
		log_height = d3d_lowest_bit(height);
		log_depth = d3d_lowest_bit(depth);
		linear_width = 0;
		linear_height = 0;
		dword least_log = is_compressed(format) ? 2 : 0;
		if (levels == 0)
			levels = MAX(log_width, MAX(log_height, log_depth)) + 1;
		dword w = log_width;
		dword h = log_height;
		dword d = log_depth;
		// a level has width * height * depth pixels, of a compressed one at least 4 in a row and in a column
		for (dword i = levels; i != 0; i--)
		{
			bytes += (1 << (MAX(w, least_log) + MAX(h, least_log) + d)) * bits >> 3;
			halve(w, h, d);
		}
		if (cube != 0)
			bytes = ROUND_TO_FACE(bytes) * 6;
	}
	else
	{
		// line by line, with the sizes themselves
		log_width = log_height = log_depth = 0;
		if (levels == 0)
			levels = 1;
		if (pitch == 0)
			pitch = ROUND_TO_PITCH(bits * width >> 3);
		linear_width = width;
		linear_height = height;
		bytes = height * pitch;
	}
	// from the highest bits down: the logarithms, levels, format, dimensions, k_header_ bits
	*out_format = (((((log_depth << 4 | log_height) << 4 | log_width) << 4 | levels) << 8 | format) << 4 | (volume != 0
		? 3 : 2)) << 4 | (cube != 0 ? k_header_cube : 0) | k_header_no_border | k_header_object_a;
	if (linear_width != 0)
		*out_size = (((pitch >> 6) - 1) << 12 | linear_height - 1) << 12 | linear_width - 1;
	else
		*out_size = 0;
	return bytes;
}
