// The lists of the picture decoder. A plane is packed as nine lists of values (block types, colors, patterns, runs, motion
// ...), and for each row of blocks each list gives as many values as it says itself. A value is a symbol of 4 bits, or two
// of them, packed with one of 16 ready code tables; the plane says first which table a list uses and what its symbols stand
// for (symbols_read). Then the functions list_read_... read one row of a list each. Included by plane_decoder.c, whose
// static function calls them with arguments in registers.
// @flags /O2
#include "bink_bits.h"
#include "layout_checks.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

extern const u8 g_codes_0[16];   // for the next bits: how many of them are used (high half), and the symbol (low half)
extern const u8 g_codes_1[32];
extern const u8 g_codes_2[32];
extern const u8 g_codes_3[32];
extern const u8 g_codes_4[32];
extern const u8 g_codes_5[32];
extern const u8 g_codes_6[32];
extern const u8 g_codes_7[64];
extern const u8 g_codes_8[64];
extern const u8 g_codes_9[64];
extern const u8 g_codes_10[64];
extern const u8 g_codes_11[64];
extern const u8 g_codes_12[64];
extern const u8 g_codes_13[128];
extern const u8 g_codes_14[128];
extern const u8 g_codes_15[128];

static const u8 *g_code_tables[16] =
{
	g_codes_0, g_codes_1, g_codes_2, g_codes_3, g_codes_4, g_codes_5, g_codes_6, g_codes_7,
	g_codes_8, g_codes_9, g_codes_10, g_codes_11, g_codes_12, g_codes_13, g_codes_14, g_codes_15
};
static const u8 g_code_table_bits[16] = { 4, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 7, 7, 7 };   // the most bits that a table needs

// Merges two lists of `count` symbols into one; each bit says from which one the next symbol comes, until one of them is
// used up. Returns the number of bits used.
// @retail 0x3e5110
static u32 symbols_merge(u8 *out, u32 bits, const u8 *a, const u8 *b, u32 count)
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
	used = symbols_merge(out, value, a, b, count); \
	BITS_SKIP(used)

// Reads which of the 16 code tables is used, and which value each of its 16 symbols stands for: the order is given as steps
// of a merge sort, or as a list of the first few.
// @retail 0x3e5180
static void symbols_read(s_bits *stream, const u8 **table, u32 *table_bits, u8 *symbols)
{
	u8 pairs[16];
	u8 fours[16];
	u32 i, index, value, used, count, rest;
	u8 *to;
	BITS_LOCALS;

	BITS_LOAD(stream);
	BITS_GET(index, u32, 4, 15);
	*table = g_code_tables[index];
	*table_bits = g_code_table_bits[index];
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

typedef struct s_list              // 0x30 bytes
{
	u8 *read;                      // 0x0: the next value
	u8 *end;                       // 0x4: behind the last one of this row
	u32 bits;                      // 0x8: of a value; only list_read_first_values uses it
	u32 has_sign;                  // 0xc: one of these bits is the sign; the same function
	u8 symbols[16];                // 0x10: what the symbols of the code table stand for
	u32 table_bits;                // 0x20
	const u8 *table;               // 0x24
	u32 count_bits;                // 0x28: of the number of values in a row
	u8 *data;                      // 0x2c: memory for a row
} s_list;
CHECK_SIZE(s_list, 0x30);

typedef struct s_color_tables      // 0x184 bytes: for the high half of a color, one table for each high half before it
{
	u8 symbols[16][16];            // 0x0
	u32 table_bits[16];            // 0x100
	const u8 *tables[16];          // 0x140
	u32 last;                      // 0x180: the previous high half
} s_color_tables;
CHECK_SIZE(s_color_tables, 0x184);

typedef void (__cdecl *read_colors)(s_list *list, s_bits *stream, s_color_tables *tables);

// reads the next symbol through a code table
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

// no values follow in this plane: `read` never meets `end`, so that no more rows are read
#define LIST_ENDS(list) \
	(list)->read = (list)->data + 4; \
	(list)->end = (list)->data

// Reads the symbols for colors: 16 orders for the high half, one for each high half that can go before, and one for the low
// half.
// @retail 0x3e5810
static void list_read_color_symbols(s_list *list, s_bits *stream, s_color_tables *tables)
{
	u32 i;

	for (i = 0; i < 16; i++)
		symbols_read(stream, &tables->tables[i], &tables->table_bits[i], tables->symbols[i]);
	symbols_read(stream, &list->table, &list->table_bits, list->symbols);
	tables->last = 0;
}

static const u8 g_type_repeats[4] = { 4, 8, 12, 32 };     // how often the symbols from 12 on repeat the last one

// Reads the block types of a row, if the last ones are used up. A symbol from 12 on repeats the last type 4, 8, 12 or 32
// times.
// @retail 0x3e5880
static void list_read_types(s_list *list, s_bits *stream)
{
	u32 count, value;
	const u8 *table;
	u8 *out;
	u8 symbol, last, run, table_bits;
	BITS_LOCALS;

	if (list->read != list->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, list->count_bits, BITS_MASK(list->count_bits));
	if (count != 0)
	{
		list->read = list->data;
		list->end = list->data + count;
		BITS_GET_1(value);
		if (value == 0)
		{
			out = list->data;
			table = list->table;
			table_bits = (u8)list->table_bits;
			last = 0;
			do
			{
				BITS_SYMBOL(symbol, table, table_bits, list->symbols);
				if (symbol >= 12)
				{
					value = (last << 8) | last;
					run = g_type_repeats[symbol - 12];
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
			memset(list->data, symbol, count);
		}
	}
	else
	{
		LIST_ENDS(list);
	}
	BITS_STORE(stream);
}

// As in the original a row of only one color is told by a count below 0: the loop then runs once.
#define READ_COLORS(convert) \
	s32 count; \
	u32 value, table_bits, last; \
	const u8 *table; \
	u8 *out; \
	u8 high, low, color; \
	BITS_LOCALS; \
 \
	if (list->read != list->end) \
		return; \
	BITS_LOAD(stream); \
	BITS_GET(count, u32, list->count_bits, BITS_MASK(list->count_bits)); \
	if (count != 0) \
	{ \
		list->read = list->data; \
		list->end = list->data + count; \
		table_bits = list->table_bits; \
		table = list->table; \
		out = list->data; \
		last = tables->last; \
		BITS_GET_1(value); \
		if (value) \
			count = -20 - count; \
		do \
		{ \
			count--; \
			BITS_SYMBOL(high, tables->tables[last], tables->table_bits[last], tables->symbols[last]); \
			last = high; \
			BITS_SYMBOL(low, table, table_bits, list->symbols); \
			color = (u8)((high << 4) | low); \
			convert; \
			*out++ = color; \
		} while (count > 0); \
		if (count < -22) \
			memset(list->data, list->data[0], -21 - count); \
		tables->last = last; \
	} \
	else \
	{ \
		LIST_ENDS(list); \
	} \
	BITS_STORE(stream)

// Reads the colors of a row of blocks, if the last ones are used up. In files of the older versions a color is packed as a
// sign and a size around 128.
// @retail 0x3e5b00
static void list_read_signed_colors(s_list *list, s_bits *stream, s_color_tables *tables)
{
	READ_COLORS(color = (u8)(((color & 0x80) ? -(color & 0x7f) : (color & 0x7f)) + 0x80));
}

// Reads the colors of a row of blocks, if the last ones are used up.
// @retail 0x3e5dd0
static void list_read_colors(s_list *list, s_bits *stream, s_color_tables *tables)
{
	READ_COLORS((void)0);
}

// Reads the lengths of runs for a row of blocks, if the last ones are used up.
// @retail 0x3e6090
static void list_read_runs(s_list *list, s_bits *stream)
{
	u32 count, value, table_bits;
	const u8 *table;
	u8 *out;
	BITS_LOCALS;

	if (list->read != list->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, list->count_bits, BITS_MASK(list->count_bits));
	if (count != 0)
	{
		list->read = list->data;
		list->end = list->data + count;
		BITS_GET_1(value);
		if (value == 0)
		{
			out = list->data;
			table_bits = list->table_bits;
			table = list->table;
			do
			{
				count--;
				BITS_SYMBOL(*out++, table, table_bits, list->symbols);
			} while (count != 0);
		}
		else
		{
			BITS_GET(value, u32, 4, 15);
			memset(list->data, value, count);
		}
	}
	else
	{
		LIST_ENDS(list);
	}
	BITS_STORE(stream);
}

// Reads the patterns of blocks with two colors for a row of blocks, if the last ones are used up: a byte is a line of 8
// pixels.
// @retail 0x3e62a0
static void list_read_patterns(s_list *list, s_bits *stream)
{
	u32 count, table_bits;
	const u8 *table;
	u8 *out;
	u8 low, high;
	BITS_LOCALS;

	if (list->read != list->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, list->count_bits, BITS_MASK(list->count_bits));
	if (count != 0)
	{
		list->read = list->data;
		list->end = list->data + count;
		out = list->data;
		table = list->table;
		table_bits = list->table_bits;
		do
		{
			count--;
			BITS_SYMBOL(low, table, table_bits, list->symbols);
			BITS_SYMBOL(high, table, table_bits, list->symbols);
			*out++ = (u8)((high << 4) | low);
		} while (count != 0);
	}
	else
	{
		LIST_ENDS(list);
	}
	BITS_STORE(stream);
}

// Reads one of the two parts of the motion of a row of blocks, if the last ones are used up: numbers with a sign, -15 to 15.
// @retail 0x3e64a0
static void list_read_motion(s_list *list, s_bits *stream)
{
	u32 count, value, table_bits;
	const u8 *table;
	u8 *out;
	s8 motion;
	BITS_LOCALS;

	if (list->read != list->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, list->count_bits, BITS_MASK(list->count_bits));
	if (count != 0)
	{
		list->read = list->data;
		list->end = list->data + count;
		BITS_GET_1(value);
		if (value == 0)
		{
			out = list->data;
			table = list->table;
			table_bits = list->table_bits;
			do
			{
				count--;
				BITS_SYMBOL(motion, table, table_bits, list->symbols);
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
			memset(list->data, motion, count);
		}
	}
	else
	{
		LIST_ENDS(list);
	}
	BITS_STORE(stream);
}

// Writes the same 16 bits `bytes` times, twice as often as it should be; what is too much is overwritten by the next values.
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

// Reads the first coefficients of the transformed blocks of a row, if the last ones are used up. Each is given as the
// difference to the one before; 8 differences share their number of bits.
// @retail 0x3e6720
static void list_read_first_values(s_list *list, s_bits *stream)
{
	u32 count, sign, size, group, i;
	s16 value, difference;
	s16 *out;
	BITS_LOCALS;

	if (list->read != list->end)
		return;
	BITS_LOAD(stream);
	BITS_GET(count, u32, list->count_bits, BITS_MASK(list->count_bits));
	if (count != 0)
	{
		out = (s16 *)list->data;
		if (list->has_sign)
		{
			BITS_GET(value, s16, list->bits - 1, BITS_MASK(list->bits - 1));
			if (value)
			{
				BITS_GET_1(sign);
				if (sign)
					value = -value;
			}
		}
		else
		{
			BITS_GET(value, s16, list->bits, BITS_MASK(list->bits));
		}
		*out++ = value;
		list->read = list->data;
		list->end = list->data + count * 2;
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
		LIST_ENDS(list);
	}
	BITS_STORE(stream);
}

// `bits` / 8 and `more` bytes, a multiple of 4
#define ROW_SIZE(bits, more) (((bits) / 8 + (more) + 3) & ~3)

// Sets how many bytes each of the 9 lists needs for a plane that is `width` pixels wide.
// @retail 0x3e6a40
void __stdcall list_get_sizes(u32 *sizes, u32 width)
{
	u32 blocks = width / 8;
	u32 pixels = width / 8 * 8;

	sizes[0] = ROW_SIZE(pixels, 512);               // block types
	sizes[1] = ROW_SIZE(width / 16 * 8, 512);       // types of doubled blocks
	sizes[2] = ROW_SIZE(pixels * 64, 512);          // colors
	sizes[3] = ROW_SIZE(pixels * 8, 512);           // patterns
	sizes[4] = ROW_SIZE(pixels, 512);               // motion to the side
	sizes[5] = ROW_SIZE(pixels, 512);               // motion up and down
	sizes[6] = ROW_SIZE(blocks * 16, 1024);         // first coefficients of whole blocks
	sizes[7] = ROW_SIZE(blocks * 16, 1024);         // and of differences
	sizes[8] = ROW_SIZE(pixels * 48, 512);          // runs
}
