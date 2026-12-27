// The movie player's readers of a block of 8x8: transform coefficients, or differences of pixels. Both send the highest bits
// first and find the places through a list of groups, which are split up only where something in them is not zero.
// @flags /O2
#include "bink_bits.h"

// an entry of the list: the first place, and what stands there
#define ENTRY(place, kind) (((place) << 2) + (kind))
#define k_sixteen 0                  // four groups of four places, the first one comes at once
#define k_split 1                    // four groups of four places
#define k_four 2
#define k_one 3

// opens a group of sixteen: its last twelve places go to the end of the list
#define SPLIT_GROUP \
	place >>= 2; \
	*at = (u8)ENTRY(place, k_four); \
	*end++ = (u8)ENTRY(place, 16 + k_four); \
	*end++ = (u8)ENTRY(place, 32 + k_four); \
	*end++ = (u8)ENTRY(place, 48 + k_four);

// a coefficient with `count` more bits below its highest one, and its sign
#define COEFFICIENT(place) \
	BITS_GET(value, s16, count, BITS_MASK(count)) \
	value |= high; \
	BITS_GET_1(bit) \
	coefficients[place] = (u16)(bit ? -value : value);

#define COEFFICIENT_1(place) \
	BITS_GET_1(bit) \
	coefficients[place] = (u16)(bit ? -1 : 1);

#define PLACE(READ) \
	BITS_GET_1(bit) \
	if (bit) \
		*--start = (u8)ENTRY(place, k_one); \
	else \
	{ \
		READ(place) \
	}

#define PASS(READ) \
	{ \
	u8 place; \
	at = start; \
	while (at < end) \
	{ \
		place = *at; \
		if (place != 0) \
		{ \
			BITS_GET_1(bit) \
			if (bit) \
			{ \
				switch (place & 3) \
				{ \
				case k_sixteen: \
					place >>= 2; \
					*at = (u8)ENTRY(place, 16 + k_split); \
					goto four_##READ; \
				case k_split: \
					SPLIT_GROUP \
					continue; \
				case k_four: \
					place >>= 2; \
					*at++ = 0; \
				four_##READ: \
					PLACE(READ) \
					place++; \
					PLACE(READ) \
					place++; \
					PLACE(READ) \
					place++; \
					PLACE(READ) \
					continue; \
				case k_one: \
					place >>= 2; \
					READ(place) \
					*at = 0; \
					break; \
				} \
			} \
		} \
		at++; \
	} \
	}

#define COPY(to, from) ((u32 *)block)[to] = ((u32 *)coefficients)[from];

// Reads the coefficients of a block, all but the first, which it leaves alone. They come bit by bit, the highest bits of all
// of them first, and end up in their usual order, row by row.
// @retail 0x3ebe60
void __stdcall block_read_coefficients(s16 *block, s_bits *stream)
{
	__int64 cleared[16] = { 0 };
	u16 *coefficients = (u16 *)cleared;
	u8 list[132];
	u8 *start, *end, *at;
	u8 total, count;
	u32 bit;
	s16 high, value;
	BITS_LOCALS;

	BITS_LOAD(stream);
	BITS_GET(total, u8, 4, 15)
	start = list + 68;
	end = start + 6;
	start[0] = ENTRY(4, k_sixteen);
	start[1] = ENTRY(24, k_sixteen);
	start[2] = ENTRY(44, k_sixteen);
	start[3] = ENTRY(1, k_one);
	start[4] = ENTRY(2, k_one);
	start[5] = ENTRY(3, k_one);
	high = (s16)(1 << ((s8)total - 1));
	count = total;
	while (count > 1)
	{
		count--;
		PASS(COEFFICIENT)
		high >>= 1;
	}
	if (total != 0)
	{
		PASS(COEFFICIENT_1)
	}
	BITS_STORE(stream);
	block[1] = coefficients[1];
	COPY(1, 2)
	COPY(2, 4)
	COPY(3, 6)
	COPY(4, 1)
	COPY(5, 3)
	COPY(6, 5)
	COPY(7, 7)
	COPY(8, 12)
	COPY(9, 22)
	COPY(10, 8)
	COPY(11, 10)
	COPY(12, 13)
	COPY(13, 23)
	COPY(14, 9)
	COPY(15, 11)
	COPY(16, 14)
	COPY(17, 16)
	COPY(18, 24)
	COPY(19, 26)
	COPY(20, 15)
	COPY(21, 17)
	COPY(22, 25)
	COPY(23, 27)
	COPY(24, 18)
	COPY(25, 20)
	COPY(26, 28)
	COPY(27, 30)
	COPY(28, 19)
	COPY(29, 21)
	COPY(30, 29)
	COPY(31, 31)
}

// a difference of one bit, with its sign; the caller gives the most changes that may come
#define DIFFERENCE(place) \
	places[found++] = place; \
	BITS_GET_1(bit) \
	block[place] = (s8)(bit ? -high : high); \
	if (changes++ == most) \
		goto done;

// Reads the differences of a block in the same way. It ends when more than `most` bits of differences have come. They stay
// in the order in which they were packed.
// @retail 0x3ec770
void __cdecl block_read_differences(s8 *block, s_bits *stream, s32 most)
{
	u8 list[132];
	u8 places[64];
	u8 *start, *end, *at;
	u8 count, total;
	s8 high, value;
	s32 i;
	s32 found;
	s32 changes = 0;
	u32 bit;
	BITS_LOCALS;

	BITS_LOAD(stream);
	BITS_GET(total, u8, 3, 7)
	total++;
	start = list + 68;
	end = start + 4;
	start[0] = ENTRY(4, k_sixteen);
	start[1] = ENTRY(24, k_sixteen);
	start[2] = ENTRY(44, k_sixteen);
	start[3] = ENTRY(0, k_four);
	found = 0;
	high = (s8)(1 << (total - 1));
	for (count = total; count > 0; count--)
	{
		// always `high`: the two arms differ only in how they widen it, which no code is left of. It keeps this copy apart
		// from `high` until the registers are given out; a plain copy would be replaced by `high`
		value = high > 0 ? high : (u16)high;
		for (i = 0; i < found; i++)
		{
			BITS_GET_1(bit)
			if (bit)
			{
				block[places[i]] += (s8)(block[places[i]] < 0 ? -value : value);
				if (changes++ == most)
					goto done;
			}
		}
		PASS(DIFFERENCE)
		high >>= 1;
	}
done:
	BITS_STORE(stream);
}

// the differences stand in the order in which they were packed: always two neighbours together
#define ADD_PAIR(x, y, n) \
	line[x] = from[(y) * 8 + (x)] + ((u8 *)block)[n]; \
	line[(x) + 1] = from[(y) * 8 + (x) + 1] + ((u8 *)block)[(n) + 1];

#define ADD_ROW(y, a, b, c, d) \
	ADD_PAIR(0, y, a) \
	ADD_PAIR(2, y, b) \
	ADD_PAIR(4, y, c) \
	ADD_PAIR(6, y, d)

// Reads differences from the stream and writes their sums with the 8x8 pixels `from`.
// @retail 0x3ecc50
void __stdcall block_add_differences(u8 *to, u32 pitch, s_bits *stream, s32 most, const u8 *from)
{
	__int64 block[8] = { 0 };
	u8 *line = to;

	block_read_differences((s8 *)block, stream, most);
	ADD_ROW(0, 0, 4, 8, 12)
	line += pitch;
	ADD_ROW(1, 2, 6, 10, 14)
	line += pitch;
	ADD_ROW(2, 24, 44, 16, 20)
	line += pitch;
	ADD_ROW(3, 26, 46, 18, 22)
	line += pitch;
	ADD_ROW(4, 28, 32, 48, 52)
	line += pitch;
	ADD_ROW(5, 30, 34, 50, 54)
	line += pitch;
	ADD_ROW(6, 36, 40, 56, 60)
	line += pitch;
	ADD_ROW(7, 38, 42, 58, 62)
}
