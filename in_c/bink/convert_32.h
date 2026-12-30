// The pixels with 32 bits of the fast converters: blue in the lowest byte, then green, red, and the transparency, or 0 for a format without it.
#ifndef IN_C_BINK_CONVERT_32_H
#define IN_C_BINK_CONVERT_32_H

#include "convert_mmx.h"

static inline u32 make_pixel_32(s_parts parts, u8 alpha)
{
	return parts.blue | parts.green << 8 | parts.red << 16 | (u32)alpha << 24;
}

#endif
