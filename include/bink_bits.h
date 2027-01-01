// The bit streams of the movie player, for pictures and sound, and at the end the functions that read and transform a block of
// 8x8 pixels. A stream is read 32 bits at a time, lowest bit first. A function that reads many bits copies the stream into three
// local variables (BITS_LOCALS, BITS_LOAD), on which most macros work, and copies them back at the end (BITS_STORE).
// BITS_GET_FROM works on the stream itself. No macro notices the end of the data.
#pragma once
#include "bink_lib.h"
#include "layout_checks.h"

typedef struct s_bits
{
	u32 bits;                      // 0x0: what was read but not used, the next bit lowest
	const u32 *from;               // 0x4: the next word
	u32 left;                      // 0x8: how many bits of `bits` are left, 0 to 31
	const u32 *start;              // 0xc: the first word. The sound decoder counts bytes up to `from`, including a partly used word
} s_bits;
CHECK_SIZE(s_bits, 0x10);

// Begins to read bits at the start of `data`.
#define BITS_START(stream, data) \
	(stream).start = (const u32 *)(data); \
	(stream).from = (const u32 *)(data); \
	(stream).left = 0; \
	(stream).bits = 0

// Gives a mask of the lowest `count` bits; `count` is 1 to 32.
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

// Reads a number of `count` bits, 1 to 31, into `value`; `mask` is BITS_MASK(count), or the same as a number. BITS_GET works on the
// local variables, BITS_GET_FROM on the stream itself.
#define BITS_GET(value, type, count, mask) BITS_READ(bits, from, left, value, type, count, mask)
#define BITS_GET_FROM(stream, value, type, count, mask) \
	BITS_READ((stream).bits, (stream).from, (stream).left, value, type, count, mask)
#define BITS_READ(bits, from, left, value, type, count, mask) \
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

// Reads one bit.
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

// Passes over `count` bits, at most 31.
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
void __stdcall block_add_differences(u8 *to, u32 pitch, s_bits *stream, s32 last_change, const u8 *from);

// src/bink/transform.c
void __stdcall block_transform(u8 *out, u32 pitch, const s16 *in, u32 step);
void __stdcall block_transform_doubled(u8 *out, u32 pitch, const s16 *in, u32 step);
void __stdcall block_transform_add(u8 *out, u32 pitch, const s16 *in, u32 step, const u8 *old);
