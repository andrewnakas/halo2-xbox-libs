// The movie player's readers of a block of 8x8 values: transform coefficients (block_read_coefficients), or differences of pixels
// (block_read_differences, which block_add_differences calls). They are packed in a way that suits blocks in which most values
// are 0 and most others small, not place by place: in a first pass come the values whose highest bit is the highest one of the
// block, in the next pass those that begin one bit lower, and so on. To find them, a list holds the places whose value has not
// begun yet, as groups of up to 20 neighbors. In each pass one bit for each group says whether something in it begins now; only
// then the group is split up.
//
// Begin with PASS, one pass over the list, which both readers use. They differ in what they read for a value that begins:
// COEFFICIENT reads all of it, DIFFERENCE only its sign, and its lower bits come one by one in the later passes.
// @flags /O2
#include "bink_bits.h"

// An entry of the list: the first place of a group and how large the group is. An entry of 0 is finished; no group looks like
// that, because a group of twenty never begins at place 0.
#define ENTRY(place, kind) (((place) << 2) + (kind))
#define k_twenty 0                   // the first four places are opened at once, the others stay as a group of sixteen
#define k_sixteen 1                  // is split into four groups of four
#define k_four 2                     // is opened: each of its places is looked at
#define k_one 3                      // one place

// The list begins in the middle of its array, because it grows at both ends. Its first three entries are the same for both readers:
// all places but the first four, as groups of twenty.
#define k_list_room 132
#define k_list_middle 68
#define START_GROUPS \
	start[0] = ENTRY(4, k_twenty); \
	start[1] = ENTRY(24, k_twenty); \
	start[2] = ENTRY(44, k_twenty);

// splits a group of sixteen: the first four places stay here and are asked for next, the other twelve go to the end of the list
#define SPLIT_GROUP \
	place >>= 2; \
	*at = (u8)ENTRY(place, k_four); \
	*end++ = (u8)ENTRY(place + 4, k_four); \
	*end++ = (u8)ENTRY(place + 8, k_four); \
	*end++ = (u8)ENTRY(place + 12, k_four);

// Reads a coefficient that begins in this pass: the `count` bits below its highest one, which is `high`, and its sign.
#define COEFFICIENT(place) \
	BITS_GET(value, s16, count, BITS_MASK(count)) \
	value |= high; \
	BITS_GET_1(bit) \
	coefficients[place] = (u16)(bit ? -value : value);

// The same for the last pass: the coefficient is 1 or -1, only its sign is read.
#define COEFFICIENT_1(place) \
	BITS_GET_1(bit) \
	coefficients[place] = (u16)(bit ? -1 : 1);

// Tests one place of an opened group. A bit of 0: its value begins now, and READ reads it. A bit of 1: the place goes to the front of
// the list, which this pass does not see anymore. The later passes ask for it again; if its value begins in none of them, it stays 0.
#define PLACE(READ) \
	BITS_GET_1(bit) \
	if (bit) \
		*--start = (u8)ENTRY(place, k_one); \
	else \
	{ \
		READ(place) \
	}

// One pass over the list, from `start` to `end`; `end` moves while it runs. READ is what to do for a value that begins now.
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
				case k_twenty: \
					place >>= 2; \
					*at = (u8)ENTRY(place + 4, k_sixteen); \
					goto four_##READ; \
				case k_sixteen: \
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

// The order in which the 64 values of a block are packed: ROW is done for each row but the first, with its number, and the places
// of its four pairs of neighbors in the packed order. The first row has 0, 4, 8 and 12.
#define PACKED_ROWS(ROW) \
	ROW(1, 2, 6, 10, 14) \
	ROW(2, 24, 44, 16, 20) \
	ROW(3, 26, 46, 18, 22) \
	ROW(4, 28, 32, 48, 52) \
	ROW(5, 30, 34, 50, 54) \
	ROW(6, 36, 40, 56, 60) \
	ROW(7, 38, 42, 58, 62)

// Copies two neighbors, or a row of eight, from the order in which they are packed to their place in the block.
#define COPY_PAIR(to, from) ((u32 *)block)[(to) / 2] = ((u32 *)coefficients)[(from) / 2];
#define COPY_ROW(y, a, b, c, d) \
	COPY_PAIR((y) * 8, a) \
	COPY_PAIR((y) * 8 + 2, b) \
	COPY_PAIR((y) * 8 + 4, c) \
	COPY_PAIR((y) * 8 + 6, d)

// Reads the coefficients of a block, all but the first, which it leaves alone. One that begins in a pass is read whole, with all of
// its lower bits. At the end they are put into their usual order, row by row.
// @retail 0x3ebe60
void __stdcall block_read_coefficients(s16 *block, s_bits *stream)
{
	__int64 cleared[16] = { 0 };
	u16 *coefficients = (u16 *)cleared;
	u8 list[k_list_room];
	u8 *start, *end, *at;
	u8 total, count;                     // bits of the largest coefficient, and those that are left
	u32 bit;
	s16 high, value;
	BITS_LOCALS;

	// the size of the largest coefficient, and the list of groups to begin with
	BITS_LOAD(stream);
	BITS_GET(total, u8, 4, 15)
	start = list + k_list_middle;
	end = start + 6;
	START_GROUPS
	start[3] = ENTRY(1, k_one);
	start[4] = ENTRY(2, k_one);
	start[5] = ENTRY(3, k_one);
	// Pass by pass, from the highest bit of the coefficients down to the lowest. As in the original a `total` of 0 makes a shift by -1, whose
	// result is not defined; that does no harm, because then there is no pass and nothing looks at `high`.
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
	// from the order of the groups to rows
	block[1] = coefficients[1];
	COPY_PAIR(2, 4)
	COPY_PAIR(4, 8)
	COPY_PAIR(6, 12)
	PACKED_ROWS(COPY_ROW)
}

// Reads a difference that begins in this pass: its highest bit is `high`, now only its sign follows. It is noted in `places`,
// because its lower bits come in the later passes.
#define DIFFERENCE(place) \
	places[found++] = place; \
	BITS_GET_1(bit) \
	block[place] = (s8)(bit ? -high : high); \
	if (changes++ == last_change) \
		goto done;

// Reads the differences of a block, which must be all 0 before. Each pass first gives one more bit to every difference that has
// begun already, and then finds those that begin now. Each difference that begins counts as a change, and so does each further
// bit that is 1; the reading ends with number `last_change`, counted from 0, or after the last pass. The differences stay in the
// order in which they were packed. As in the original 8 passes, the most that the data can ask for, give wrong differences:
// `high` has a sign and begins at -128 then, stays negative, and mixes the signs up.
// @retail 0x3ec770
void __cdecl block_read_differences(s8 *block, s_bits *stream, s32 last_change)
{
	u8 list[k_list_room];
	u8 places[64];                       // of the differences that have begun
	u8 *start, *end, *at;
	u8 count, total;                     // passes that are left, and all
	s8 high, value;
	s32 i;
	s32 found;                           // how many of `places` are used
	s32 changes = 0;
	u32 bit;
	BITS_LOCALS;

	BITS_LOAD(stream);
	BITS_GET(total, u8, 3, 7)
	total++;
	start = list + k_list_middle;
	end = start + 4;
	START_GROUPS
	start[3] = ENTRY(0, k_four);
	found = 0;
	high = (s8)(1 << (total - 1));
	for (count = total; count > 0; count--)
	{
		// Only for the compiler: `value` is always `high`. The two arms differ in how they widen it, of which no code is left. That
		// keeps this copy apart from `high` until the registers are given out; a plain copy would be replaced by `high`.
		value = high > 0 ? high : (u16)high;
		for (i = 0; i < found; i++)
		{
			BITS_GET_1(bit)
			if (bit)
			{
				block[places[i]] += (s8)(block[places[i]] < 0 ? -value : value);
				if (changes++ == last_change)
					goto done;
			}
		}
		PASS(DIFFERENCE)
		high >>= 1;
	}
done:
	BITS_STORE(stream);
}

// Adds two neighbors, or a row of eight pixels. n, a, b, c, d: where the differences are in the order in which they are packed.
#define ADD_PAIR(x, y, n) \
	line[x] = from[(y) * 8 + (x)] + ((u8 *)block)[n]; \
	line[(x) + 1] = from[(y) * 8 + (x) + 1] + ((u8 *)block)[(n) + 1];

#define ADD_ROW(y, a, b, c, d) \
	ADD_PAIR(0, y, a) \
	ADD_PAIR(2, y, b) \
	ADD_PAIR(4, y, c) \
	ADD_PAIR(6, y, d)

#define ADD_NEXT_ROW(y, a, b, c, d) \
	line += pitch; \
	ADD_ROW(y, a, b, c, d)

// Reads the differences of a block and writes their sums with the 8x8 pixels `from`, which are one after the other, to the
// picture at `to`; `pitch` is the number of bytes there from row to row. `last_change`: see block_read_differences. The sums are not
// limited, see transform_block.
// @retail 0x3ecc50
void __stdcall block_add_differences(u8 *to, u32 pitch, s_bits *stream, s32 last_change, const u8 *from)
{
	__int64 block[8] = { 0 };
	u8 *line = to;

	block_read_differences((s8 *)block, stream, last_change);
	ADD_ROW(0, 0, 4, 8, 12)
	PACKED_ROWS(ADD_NEXT_ROW)
}
