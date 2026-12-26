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
static u32 merge_3e5110(u8 *out, u32 bits, const u8 *a, const u8 *b, u32 count)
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
	if (left >= (bit_count)) \
		value = bits & (mask); \
	else \
		value = ((*from << left) | bits) & (mask); \
	used = merge_3e5110(out, value, a, b, count); \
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
	}
	else
	{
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
			}
			else
			{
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
				}
				else
				{
					MERGE(fours, pairs, pairs + 2, 2, 3, 7);
					MERGE(fours + 4, pairs + 4, pairs + 6, 2, 3, 7);
					MERGE(fours + 8, pairs + 8, pairs + 10, 2, 3, 7);
					MERGE(fours + 12, pairs + 12, pairs + 14, 2, 3, 7);
					if (count == 2)
					{
						MERGE(symbols, fours, fours + 4, 4, 7, 127);
						MERGE(symbols + 8, fours + 8, fours + 12, 4, 7, 127);
					}
					else
					{
						MERGE(pairs, fours, fours + 4, 4, 7, 127);
						MERGE(pairs + 8, fours + 8, fours + 12, 4, 7, 127);
						MERGE(symbols, pairs, pairs + 8, 8, 15, 0x7fff);
						BITS_STORE(stream);
						return;
					}
				}
			}
		}
		else
		{
			BITS_GET(count, u32, 3, 7);
			rest = 0xffff;
			for (i = 0; i <= count; i++)
			{
				BITS_GET(value, u32, 4, 15);
				rest &= ~(1 << value);
				symbols[i] = (u8)value;
			}
			i = 0;
			to = symbols + count;
			do
			{
				if (rest & 1)
					*++to = (u8)i;
				rest >>= 1;
				i++;
			} while (rest != 0);
		}
	}
	BITS_STORE(stream);
}

typedef struct s_bundle            // 0x30 bytes: one kind of values, read for a row of blocks at a time
{
	u8 *read;                      // 0x0: the next value
	u8 *end;                       // 0x4
	u32 bits;                      // 0x8: of a value that is not packed with a table
	u32 has_sign;                  // 0xc
	u8 symbols[16];                // 0x10: the order of the decoding table's symbols
	u32 table_bits;                // 0x20
	const u8 *table;               // 0x24
	u32 count_bits;                // 0x28: of the number of values in a row
	u8 *data;                      // 0x2c
} s_bundle;

typedef struct s_color_tables      // 0x184 bytes: the high half of a color, one table for each previous high half
{
	u8 symbols[16][16];            // 0x0
	u32 table_bits[16];            // 0x100
	const u8 *tables[16];          // 0x140
	u32 last;                      // 0x180: the previous high half
} s_color_tables;

typedef void (__cdecl *read_colors)(s_bundle *bundle, s_bits *stream, s_color_tables *tables);

// reads the next symbol through a decoding table
#define BITS_SYMBOL(value, table, table_bits, symbols) \
	if (left >= (table_bits)) \
	{ \
		u32 entry = (table)[bits & BITS_MASK(table_bits)]; \
		value = (symbols)[entry & 15]; \
		entry >>= 4; \
		bits >>= entry; \
		left -= entry; \
	} \
	else \
	{ \
		u32 next = *from; \
		u32 entry = (table)[((next << left) | bits) & BITS_MASK(table_bits)]; \
		value = (symbols)[entry & 15]; \
		entry >>= 4; \
		if (left >= entry) \
		{ \
			bits >>= entry; \
			left -= entry; \
		} \
		else \
		{ \
			bits = next >> (entry - left); \
			left += 32 - entry; \
			from++; \
		} \
	}

// no values are left in the whole plane: the row never ends
#define BUNDLE_EMPTY(bundle) \
	(bundle)->read = (bundle)->data + 4; \
	(bundle)->end = (bundle)->data

static void read_color_tables_3e5810(s_bundle *bundle, s_bits *stream, s_color_tables *tables)
{
	u32 i;

	for (i = 0; i < 16; i++)
		read_table_3e5180(stream, &tables->tables[i], &tables->table_bits[i], tables->symbols[i]);
	read_table_3e5180(stream, &bundle->table, &bundle->table_bits, bundle->symbols);
	tables->last = 0;
}

static const u8 data_43be88[4] = { 4, 8, 12, 32 };     // how often the symbols from 12 on repeat the last one

// block types
static void read_types_3e5880(s_bundle *bundle, s_bits *stream)
{
	u32 count, value;
	const u8 *table;
	u8 *out;
	u8 symbol, last, run, table_bits;
	BITS_LOCALS;

	if (bundle->read != bundle->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, bundle->count_bits, BITS_MASK(bundle->count_bits));
	if (count != 0)
	{
		bundle->read = bundle->data;
		bundle->end = bundle->data + count;
		BITS_GET_1(value);
		if (value == 0)
		{
			out = bundle->data;
			table = bundle->table;
			table_bits = (u8)bundle->table_bits;
			last = 0;
			do
			{
				BITS_SYMBOL(symbol, table, table_bits, bundle->symbols);
				if (symbol >= 12)
				{
					value = (last << 8) | last;
					run = data_43be88[symbol - 12];
					value |= value << 16;
					count -= run;
					if ((u32)out & 3)
					{
						do
						{
							*out++ = (u8)value;
						} while (--run);
					}
					else
					{
						do
						{
							*(u32 *)out = value;
							out += 4;
							run -= 4;
						} while (run);
					}
				}
				else
				{
					*out++ = symbol;
					last = symbol;
					count--;
				}
			} while (count != 0);
		}
		else
		{
			BITS_GET(symbol, u8, 4, 15);
			memset(bundle->data, symbol, count);
		}
	}
	else
	{
		BUNDLE_EMPTY(bundle);
	}
	BITS_STORE(stream);
}

#define READ_COLORS(convert) \
	s32 count; \
	u32 value, table_bits, last; \
	const u8 *table; \
	u8 *out; \
	u8 high, low, color; \
	BITS_LOCALS; \
 \
	if (bundle->read != bundle->end) \
		return; \
	BITS_LOAD(stream); \
	BITS_GET(count, u32, bundle->count_bits, BITS_MASK(bundle->count_bits)); \
	if (count != 0) \
	{ \
		bundle->read = bundle->data; \
		bundle->end = bundle->data + count; \
		table_bits = bundle->table_bits; \
		table = bundle->table; \
		out = bundle->data; \
		last = tables->last; \
		BITS_GET_1(value); \
		if (value) \
			count = -20 - count; \
		do \
		{ \
			count--; \
			BITS_SYMBOL(high, tables->tables[last], tables->table_bits[last], tables->symbols[last]); \
			last = high; \
			BITS_SYMBOL(low, table, table_bits, bundle->symbols); \
			color = (u8)((high << 4) | low); \
			convert; \
			*out++ = color; \
		} while (count > 0); \
		if (count < -22) \
			memset(bundle->data, bundle->data[0], -21 - count); \
		tables->last = last; \
	} \
	else \
	{ \
		BUNDLE_EMPTY(bundle); \
	} \
	BITS_STORE(stream)

// colors, kept as sign and size
static void read_signed_colors_3e5b00(s_bundle *bundle, s_bits *stream, s_color_tables *tables)
{
	READ_COLORS(color = (u8)(((color & 0x80) ? -(color & 0x7f) : (color & 0x7f)) + 0x80));
}

static void read_colors_3e5dd0(s_bundle *bundle, s_bits *stream, s_color_tables *tables)
{
	READ_COLORS((void)0);
}

// lengths of runs
static void read_runs_3e6090(s_bundle *bundle, s_bits *stream)
{
	u32 count, value, table_bits;
	const u8 *table;
	u8 *out;
	BITS_LOCALS;

	if (bundle->read != bundle->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, bundle->count_bits, BITS_MASK(bundle->count_bits));
	if (count != 0)
	{
		bundle->read = bundle->data;
		bundle->end = bundle->data + count;
		BITS_GET_1(value);
		if (value == 0)
		{
			out = bundle->data;
			table_bits = bundle->table_bits;
			table = bundle->table;
			do
			{
				count--;
				BITS_SYMBOL(*out++, table, table_bits, bundle->symbols);
			} while (count != 0);
		}
		else
		{
			BITS_GET(value, u32, 4, 15);
			memset(bundle->data, value, count);
		}
	}
	else
	{
		BUNDLE_EMPTY(bundle);
	}
	BITS_STORE(stream);
}

// patterns of two colors, one bit for each pixel
static void read_patterns_3e62a0(s_bundle *bundle, s_bits *stream)
{
	u32 count, table_bits;
	const u8 *table;
	u8 *out;
	u8 low, high;
	BITS_LOCALS;

	if (bundle->read != bundle->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, bundle->count_bits, BITS_MASK(bundle->count_bits));
	if (count != 0)
	{
		bundle->read = bundle->data;
		bundle->end = bundle->data + count;
		out = bundle->data;
		table = bundle->table;
		table_bits = bundle->table_bits;
		do
		{
			count--;
			BITS_SYMBOL(low, table, table_bits, bundle->symbols);
			BITS_SYMBOL(high, table, table_bits, bundle->symbols);
			*out++ = (u8)((high << 4) | low);
		} while (count != 0);
	}
	else
	{
		BUNDLE_EMPTY(bundle);
	}
	BITS_STORE(stream);
}

// parts of motion vectors
static void read_motion_3e64a0(s_bundle *bundle, s_bits *stream)
{
	u32 count, value, table_bits;
	const u8 *table;
	u8 *out;
	s8 motion;
	BITS_LOCALS;

	if (bundle->read != bundle->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, bundle->count_bits, BITS_MASK(bundle->count_bits));
	if (count != 0)
	{
		bundle->read = bundle->data;
		bundle->end = bundle->data + count;
		BITS_GET_1(value);
		if (value == 0)
		{
			out = bundle->data;
			table = bundle->table;
			table_bits = bundle->table_bits;
			do
			{
				count--;
				BITS_SYMBOL(motion, table, table_bits, bundle->symbols);
				if (motion)
				{
					BITS_GET_1(value);
					if (value)
						motion = -motion;
				}
				*out++ = motion;
			} while (count != 0);
		}
		else
		{
			BITS_GET(motion, s8, 4, 15);
			if (motion)
			{
				BITS_GET_1(value);
				if (value)
					motion = -motion;
			}
			memset(bundle->data, motion, count);
		}
	}
	else
	{
		BUNDLE_EMPTY(bundle);
	}
	BITS_STORE(stream);
}

// `bytes` / 2 times the same 16 bits (and as much again behind them)
static __inline void fill_16(void *to, u16 value, u32 bytes)
{
	__asm
	{
		mov edi, [to]
		mov ax, [value]
		mov ecx, [bytes]
		shl eax, 16
		cld
		mov ax, [value]
		mov bl, cl
		shr ecx, 1
		rep stosd
		mov cl, bl
		and cl, 1
		rep stosw
	}
}

// the first coefficients of transformed blocks: differences, in groups of 8 with the same number of bits
static void read_levels_3e6720(s_bundle *bundle, s_bits *stream)
{
	u32 count, sign, size, group, i;
	s16 value, difference;
	s16 *out;
	BITS_LOCALS;

	if (bundle->read != bundle->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, bundle->count_bits, BITS_MASK(bundle->count_bits));
	if (count != 0)
	{
		out = (s16 *)bundle->data;
		if (bundle->has_sign)
		{
			BITS_GET(value, s16, bundle->bits - 1, BITS_MASK(bundle->bits - 1));
			if (value)
			{
				BITS_GET_1(sign);
				if (sign)
					value = -value;
			}
		}
		else
		{
			BITS_GET(value, s16, bundle->bits, BITS_MASK(bundle->bits));
		}
		*out++ = value;
		bundle->read = bundle->data;
		bundle->end = bundle->data + count * 2;
		count--;
		while (count != 0)
		{
			group = 8;
			if (count <= 8)
				group = count;
			BITS_GET(size, u32, 4, 15);
			if (size)
			{
				for (i = group; i != 0; i--)
				{
					BITS_GET(difference, s16, size, BITS_MASK(size));
					if (difference)
					{
						BITS_GET_1(sign);
						if (sign)
							difference = -difference;
					}
					value += difference;
					*out++ = value;
				}
			}
			else
			{
				fill_16(out, value, group * 2);
				out += group;
			}
			count -= group;
		}
	}
	else
	{
		BUNDLE_EMPTY(bundle);
	}
	BITS_STORE(stream);
}

#define BUNDLE_SIZE(bits) (((bits) / 8 + 512 + 3) & ~3)

// how much memory the rows of values need for a plane of this width
void __stdcall function_3e6a40(u32 *sizes, u32 width)
{
	u32 blocks = width / 8;

	sizes[1] = BUNDLE_SIZE(width / 16 * 8);
	sizes[0] = BUNDLE_SIZE(blocks * 8);
	sizes[4] = BUNDLE_SIZE(blocks * 8);
	sizes[5] = BUNDLE_SIZE(blocks * 8);
	sizes[2] = BUNDLE_SIZE(blocks * 8 * 64);
	sizes[6] = BUNDLE_SIZE(blocks * 16);
	sizes[7] = BUNDLE_SIZE(blocks * 16);
	sizes[3] = BUNDLE_SIZE(blocks * 8 * 8);
	sizes[8] = BUNDLE_SIZE(blocks * 8 * 48);
}

s_bundle *g1; s_bits *g2; s_color_tables *g3; void *g4[4];
void __stdcall caller(void)
{
	read_color_tables_3e5810(g1, g2, g3);
	read_types_3e5880(g1, g2);
	read_types_3e5880(g1, g2);
	g4[0] = read_colors_3e5dd0;
	g4[1] = read_signed_colors_3e5b00;
	read_patterns_3e62a0(g1, g2);
	read_motion_3e64a0(g1, g2);
	read_motion_3e64a0(g1, g2);
	read_levels_3e6720(g1, g2);
	read_levels_3e6720(g1, g2);
	read_runs_3e6090(g1, g2);
}
