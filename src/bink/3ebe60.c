// The movie player's readers of a block of 8x8: transform coefficients, or differences of pixels. Both send the highest bits
// first and find the places through a list of groups, which are split up only where something in them is not zero.
// @flags /O2
#include "bink_bits.h"

typedef signed char s8;

// an entry of the list: the first place, and what stands there
#define ENTRY(place, kind) (((place) << 2) + (kind))
#define SIXTEEN 0                  // four groups of four places, the first one comes at once
#define SPLIT 1                    // four groups of four places
#define FOUR 2
#define ONE 3

// opens a group of sixteen: its last twelve places go to the end of the list
#define SPLIT_GROUP \
	place >>= 2; \
	*at = (u8)ENTRY(place, FOUR); \
	*end++ = (u8)ENTRY(place, 16 + FOUR); \
	*end++ = (u8)ENTRY(place, 32 + FOUR); \
	*end++ = (u8)ENTRY(place, 48 + FOUR);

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
		*--start = (u8)ENTRY(place, ONE); \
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
				case SIXTEEN: \
					place >>= 2; \
					*at = (u8)ENTRY(place, 16 + SPLIT); \
					goto four_##READ; \
				case SPLIT: \
					SPLIT_GROUP \
					continue; \
				case FOUR: \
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
				case ONE: \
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

#define SPLIT_GROUP_2 \
	index = (u8)(place >> 2); \
	*at = (u8)ENTRY(index, FOUR); \
	*end++ = (u8)ENTRY(index, 16 + FOUR); \
	*end++ = (u8)ENTRY(index, 32 + FOUR); \
	*end++ = (u8)ENTRY(index, 48 + FOUR);

#define PLACE_OF(READ) \
	BITS_GET_1(bit) \
	if (bit) \
		*--start = (u8)ENTRY(index, ONE); \
	else \
	{ \
		READ(index) \
	}

#define PASS_2(READ) \
	{ \
	u8 place, index; \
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
				case SIXTEEN: \
					index = (u8)(place >> 2); \
					*at = (u8)ENTRY(index, 16 + SPLIT); \
					goto four_##READ; \
				case SPLIT: \
					SPLIT_GROUP_2 \
					continue; \
				case FOUR: \
					index = (u8)(place >> 2); \
					*at++ = 0; \
				four_##READ: \
					PLACE_OF(READ) \
					index++; \
					PLACE_OF(READ) \
					index++; \
					PLACE_OF(READ) \
					index++; \
					PLACE_OF(READ) \
					continue; \
				case ONE: \
					index = (u8)(place >> 2); \
					READ(index) \
					*at = 0; \
					break; \
				} \
			} \
		} \
		at++; \
	} \
	}

#define COPY(to, from) ((u32 *)block)[to] = ((u32 *)coefficients)[from];

// the first coefficient is not touched
void __stdcall function_3ebe60(s16 *block, s_bits *stream)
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
	start[0] = ENTRY(4, SIXTEEN);
	start[1] = ENTRY(24, SIXTEEN);
	start[2] = ENTRY(44, SIXTEEN);
	start[3] = ENTRY(1, ONE);
	start[4] = ENTRY(2, ONE);
	start[5] = ENTRY(3, ONE);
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
		PASS_2(COEFFICIENT_1)
	}
	stream->from = from;
	stream->bits = bits;
	block[1] = coefficients[1];
	stream->left = left;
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

void __cdecl function_3ec770(s8 *block, s_bits *stream, s32 most)
{
	u8 list[132];
	u8 places[64];
	u8 *start, *end, *at;
	s8 *changed;
	u8 count, place;
	s8 high;
	s32 i;
	s32 found;
	s32 changes = 0;
	u32 bit;
	BITS_LOCALS;

	BITS_LOAD(stream);
	if (left >= 3)
	{
		count = (u8)(bits & 7);
		bits >>= 3;
		left -= 3;
	}
	else
	{
		count = (u8)(((*from << left) | bits) & 7);
		bits = *from >> (3 - left);
		left += 29;
		from++;
	}
	count++;
	start = list + 68;
	end = start + 4;
	start[0] = ENTRY(4, SIXTEEN);
	start[1] = ENTRY(24, SIXTEEN);
	start[2] = ENTRY(44, SIXTEEN);
	start[3] = ENTRY(0, FOUR);
	high = (s8)(1 << (count - 1));
	found = 0;
	for (; count > 0; count--)
	{
		for (i = 0; i < found; i++)
		{
			BITS_GET_1(bit)
			if (bit)
			{
				changed = &block[places[i]];
				*changed += (s8)(*changed < 0 ? -high : high);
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
