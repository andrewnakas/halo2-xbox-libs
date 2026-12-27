// The bit streams of the movie player, for pictures and sound: 32 bits at a time, lowest bit first. The macros work on three
// local variables, `bits` (what was read but not used), `from` (the next word) and `left` (how many bits are left).
#pragma once
#include "bink_lib.h"
#include "layout_checks.h"

typedef struct s_bits
{
	u32 bits;                      // 0x0: what was read but not used
	const u32 *from;               // 0x4: the next word
	u32 left;                      // 0x8: how many bits are left
	const u32 *start;              // 0xc: the first word
} s_bits;
CHECK_SIZE(s_bits, 0x10);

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
	(stream)->from = from; \
	(stream)->bits = bits; \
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
		u32 next = *from++; \
		bits = next >> 1; \
		left = 31; \
		value = next & 1; \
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

// src/bink/block_reader.c
void __stdcall block_read_coefficients(s16 *block, s_bits *stream);
void __stdcall block_add_differences(u8 *to, u32 pitch, s_bits *stream, s32 most, const u8 *from);

// src/bink/transform.c
void __stdcall block_transform(u8 *out, u32 pitch, const s16 *in, u32 step);
void __stdcall block_transform_doubled(u8 *out, u32 pitch, const s16 *in, u32 step);
void __stdcall block_transform_add(u8 *out, u32 pitch, const s16 *in, u32 step, const u8 *old);
