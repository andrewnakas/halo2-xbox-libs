// The bit streams of the movie player: 32 bits at a time, lowest bit first. The macros work on three local variables,
// `bits` (what was read but not used), `from` (the next word) and `left` (how many bits are left).
#pragma once
#include "bink_lib.h"

typedef struct s_bits
{
	u32 bits;                      // 0x0
	const u32 *from;               // 0x4
	u32 left;                      // 0x8
	const u32 *start;              // 0xc
} s_bits;

#define BITS_START(stream, data) \
	(stream).start = (const u32 *)(data); \
	(stream).from = (const u32 *)(data); \
	(stream).left = 0; \
	(stream).bits = 0

#define BITS_MASK(count) (0xffffffff >> (32 - (count)))

#define BITS_LOCALS \
	u32 bits; \
	const u32 *from; \
	u32 left

#define BITS_LOAD(stream) \
	from = (stream)->from; \
	bits = (stream)->bits; \
	left = (stream)->left

#define BITS_STORE(stream) \
	(stream)->bits = bits; \
	(stream)->from = from; \
	(stream)->left = left

// reads a number of `count` bits
#define BITS_GET(value, type, count, mask) \
	if (left >= (count)) \
	{ \
		value = (type)(bits & (mask)); \
		bits >>= (count); \
		left -= (count); \
	} \
	else \
	{ \
		u32 next = *from; \
		value = (type)(((next << left) | bits) & (mask)); \
		bits = next >> ((count) - left); \
		left += 32 - (count); \
		from++; \
	}

// reads one bit
#define BITS_GET_1(value) \
	if (left != 0) \
	{ \
		value = bits & 1; \
		bits >>= 1; \
		left--; \
	} \
	else \
	{ \
		value = *from; \
		bits = value; \
		from++; \
		bits >>= 1; \
		left = 31; \
		value &= 1; \
	}

// the same with a structure
#define BITS_GET_FROM(stream, value, type, count, mask) \
	if ((stream).left >= (count)) \
	{ \
		value = (type)((stream).bits & (mask)); \
		(stream).bits >>= (count); \
		(stream).left -= (count); \
	} \
	else \
	{ \
		u32 next = *(stream).from; \
		value = (type)(((next << (stream).left) | (stream).bits) & (mask)); \
		(stream).bits = next >> ((count) - (stream).left); \
		(stream).left += 32 - (count); \
		(stream).from++; \
	}

// looks at the next bits without using them (more than `count` may come)
#define BITS_LOOK(count) (left >= (count) ? bits : (*from << left) | bits)

// leaves out bits
#define BITS_SKIP(count) \
	if (left >= (count)) \
	{ \
		bits >>= (count); \
		left -= (count); \
	} \
	else \
	{ \
		bits = *from >> ((count) - left); \
		left += 32 - (count); \
		from++; \
	}
