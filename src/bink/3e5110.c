// The movie player's picture decoder: one plane of a frame is a stream of block types, colours, patterns, runs and motion,
// each packed by itself for every row of blocks, from which the blocks of 8x8 are put together.
// @flags /O2
#include "bink_bits.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

typedef signed char s8;
typedef short s16;
typedef unsigned __int64 u64;

extern const u8 data_43baa0[16];   // decoding tables: number of bits in the high half, symbol in the low half
extern const u8 data_43bab0[32];
extern const u8 data_43bad0[32];
extern const u8 data_43baf0[32];
extern const u8 data_43bb10[32];
extern const u8 data_43bb30[32];
extern const u8 data_43bb50[32];
extern const u8 data_43bb70[64];
extern const u8 data_43bbb0[64];
extern const u8 data_43bbf0[64];
extern const u8 data_43bc30[64];
extern const u8 data_43bc70[64];
extern const u8 data_43bcb0[64];
extern const u8 data_43bcf0[128];
extern const u8 data_43bd70[128];
extern const u8 data_43bdf0[128];

static const u8 *data_570f00[16] =
{
	data_43baa0, data_43bab0, data_43bad0, data_43baf0, data_43bb10, data_43bb30, data_43bb50, data_43bb70,
	data_43bbb0, data_43bbf0, data_43bc30, data_43bc70, data_43bcb0, data_43bcf0, data_43bd70, data_43bdf0
};
static const u8 data_43be78[16] = { 4, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 7, 7, 7 };   // the most bits that a table needs

// merges two lists of `count` symbols, one bit of `bits` for each step; returns the number of bits
static u32 merge_3e5110(u8 *out, u32 count, u32 bits, const u8 *a, const u8 *b)
{
	u32 left_a = count, left_b = count;
	u32 used = 0;

	do
	{
		used++;
		if (bits & 1)
		{
			*out++ = *b++;
			left_b--;
		}
		else
		{
			*out++ = *a++;
			left_a--;
		}
		bits >>= 1;
	} while (left_a != 0 && left_b != 0);
	if (left_a != 0)
	{
		do
		{
			*out++ = *a++;
			left_a--;
		} while (left_a != 0);
	}
	else
	{
		while (left_b != 0)
		{
			*out++ = *b++;
			left_b--;
		}
	}
	return used;
}

#define MERGE(out, a, b, count, bit_count, mask) \
	used = merge_3e5110(out, count, BITS_LOOK(bit_count) & (mask), a, b); \
	BITS_SKIP(used)

// reads which decoding table is used and the order of its symbols
static void read_table_3e5180(s_bits *stream, const u8 **table, u32 *table_bits, u8 *symbols)
{
	u8 pairs[16];
	u8 fours[16];
	u32 i, index, value, used, count, rest;
	u8 *to;
	BITS_LOCALS;

	BITS_LOAD(stream);
	BITS_GET(index, u32, 4, 15);
	*table = data_570f00[index];
	*table_bits = data_43be78[index];
	if (index == 0)
	{
		for (i = 0; i < 16; i++)
			symbols[i] = (u8)i;
		BITS_STORE(stream);
		return;
	}
	BITS_GET_1(value);
	if (value == 0)
	{
		BITS_GET(count, u32, 2, 3);
		if (count == 0)
		{
			for (i = 0; i < 16; i += 2)
			{
				BITS_GET_1(value);
				if (value)
				{
					symbols[i] = (u8)(i + 1);
					symbols[i + 1] = (u8)i;
				}
				else
				{
					symbols[i] = (u8)i;
					symbols[i + 1] = (u8)(i + 1);
				}
			}
			BITS_STORE(stream);
			return;
		}
		for (i = 0; i < 16; i += 2)
		{
			BITS_GET_1(value);
			if (value)
			{
				pairs[i] = (u8)(i + 1);
				pairs[i + 1] = (u8)i;
			}
			else
			{
				pairs[i] = (u8)i;
				pairs[i + 1] = (u8)(i + 1);
			}
		}
		if (count == 1)
		{
			MERGE(symbols, pairs, pairs + 2, 2, 3, 7);
			MERGE(symbols + 4, pairs + 4, pairs + 6, 2, 3, 7);
			MERGE(symbols + 8, pairs + 8, pairs + 10, 2, 3, 7);
			MERGE(symbols + 12, pairs + 12, pairs + 14, 2, 3, 7);
			BITS_STORE(stream);
			return;
		}
		MERGE(fours, pairs, pairs + 2, 2, 3, 7);
		MERGE(fours + 4, pairs + 4, pairs + 6, 2, 3, 7);
		MERGE(fours + 8, pairs + 8, pairs + 10, 2, 3, 7);
		MERGE(fours + 12, pairs + 12, pairs + 14, 2, 3, 7);
		if (count == 2)
		{
			MERGE(symbols, fours, fours + 4, 4, 7, 127);
			MERGE(symbols + 8, fours + 8, fours + 12, 4, 7, 127);
			BITS_STORE(stream);
			return;
		}
		MERGE(pairs, fours, fours + 4, 4, 7, 127);
		MERGE(pairs + 8, fours + 8, fours + 12, 4, 7, 127);
		MERGE(symbols, pairs, pairs + 8, 8, 15, 0x7fff);
		BITS_STORE(stream);
		return;
	}
	BITS_GET(count, u32, 3, 7);
	rest = 0xffff;
	for (i = 0; i <= count; i++)
	{
		BITS_GET(value, u32, 4, 15);
		rest &= ~(1 << value);
		symbols[i] = (u8)value;
	}
	to = symbols + count;
	i = 0;
	do
	{
		if (rest & 1)
			*++to = (u8)i;
		rest >>= 1;
		i++;
	} while (rest != 0);
	BITS_STORE(stream);
}

typedef struct s_bundle s_bundle;
struct s_bundle;

void __stdcall caller(s_bits *stream, const u8 **table, u32 *table_bits, u8 *symbols)
{
	read_table_3e5180(stream, table, table_bits, symbols);
	read_table_3e5180(stream, table, table_bits, symbols);
}
