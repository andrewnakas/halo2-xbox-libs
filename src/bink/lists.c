// The lists of the picture decoder. A plane is packed as nine lists of values (e_list: block types, colors, patterns, runs,
// motion ...). In front of each row of blocks every list whose values are used up gets new ones, and says itself how many. The
// functions list_read_... read them. Begin with s_list and list_read_runs. plane_decode in plane_decoder.c calls them all, in the
// order in which the lists are packed.
//
// In seven of the lists a value is a symbol of 4 bits, or two of them, or a symbol and a sign. The symbols are packed with one of
// 16 ready code tables, in which frequent symbols take fewer bits. In front of the first row the plane says for each list which
// table it uses, and what its symbols stand for (symbols_read). Only the colors have 17 of them: one for the lower half of a
// color, and 16 for the upper half, of which the upper half of the color before chooses one. The two lists of first coefficients
// are packed as differences instead (list_read_first_values).
//
// Included by plane_decoder.c, whose static function calls these with arguments in registers.
// @flags /O2
#include "bink_bits.h"
#include "layout_checks.h"

void *__cdecl memset(void *, int, unsigned int);

// The code tables. The index is the next bits of the stream, the first one lowest, as many as the longest code has; an entry says
// how many of them the code takes (high half), and which symbol it is (low half).
extern const u8 g_codes_0[16];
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
static const u8 g_code_table_bits[16] = { 4, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 7, 7, 7 };   // bits of the longest code of each table

// Merges two lists of `count` symbols into one. Each bit of `bits`, the lowest first, says from which one the next symbol comes:
// 0 = `a`, 1 = `b`. When one of them is used up, the rest of the other follows. Returns the number of bits used.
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

// Merges two lists with bits of the stream. It looks at the next `bit_count` bits, 2 * count - 1, the most that a merge can take,
// and then passes over those that were used.
#define MERGE(out, a, b, count, bit_count, mask) \
	if (left >= (bit_count)) \
		value = bits & (mask); \
	else \
		value = ((*from << left) | bits) & (mask); \
	used = symbols_merge(out, value, a, b, count); \
	BITS_SKIP(used)

// Merges the eight pairs, two neighbors at a time, to four groups of four symbols in `out`.
#define MERGE_PAIRS(out) \
	MERGE(out, pairs, pairs + 2, 2, 3, 7); \
	MERGE(out + 4, pairs + 4, pairs + 6, 2, 3, 7); \
	MERGE(out + 8, pairs + 8, pairs + 10, 2, 3, 7); \
	MERGE(out + 12, pairs + 12, pairs + 14, 2, 3, 7);

// Merges these four groups to two groups of eight symbols in `out`.
#define MERGE_FOURS(out) \
	MERGE(out, fours, fours + 4, 4, 7, 127); \
	MERGE(out + 8, fours + 8, fours + 12, 4, 7, 127);

// Puts two neighbors, i and i + 1, into `out`; one bit says whether they change places.
#define READ_PAIR(out) \
	BITS_GET_1(value); \
	if (value) \
	{ \
		(out)[i] = (u8)(i + 1); \
		(out)[i + 1] = (u8)i; \
	} \
	else \
	{ \
		(out)[i] = (u8)i; \
		(out)[i + 1] = (u8)(i + 1); \
	}

// Reads which of the 16 code tables a list uses, and which value each of its 16 symbols stands for. The values are the numbers 0
// to 15 in another order, which is packed in one of three ways: table 0 has no order, all symbols stand for themselves; else a
// bit tells whether the order is given as the steps of a merge sort (0), or by naming the first few values (1).
// @retail 0x3e5180
static void symbols_read(s_bits *stream, const u8 **table, u32 *table_bits, u8 *symbols)
{
	u8 pairs[16];                        // holds the two groups of eight, too, before the last merge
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
		// each symbol stands for itself
		for (i = 0; i < 16; i++)
			symbols[i] = (u8)i;
	}
	else
	{
		BITS_GET_1(value);
		if (value == 0)
		{
			// a merge sort: pairs are put in order, and then `count` times neighboring groups are merged, to 4, 8 and 16
			BITS_GET(count, u32, 2, 3);
			if (count == 0)
			{
				for (i = 0; i < 16; i += 2)
				{
					READ_PAIR(symbols);
				}
			}
			else
			{
				for (i = 0; i < 16; i += 2)
				{
					READ_PAIR(pairs);
				}
				if (count == 1)
				{
					MERGE_PAIRS(symbols)
				}
				else
				{
					MERGE_PAIRS(fours)
					if (count == 2)
					{
						MERGE_FOURS(symbols)
					}
					else
					{
						MERGE_FOURS(pairs)
						MERGE(symbols, pairs, pairs + 8, 8, 15, 0x7fff);
						BITS_STORE(stream);
						return;
					}
				}
			}
		}
		else
		{
			// the first count + 1 values by themselves, 4 bits each; the others follow in rising order
			BITS_GET(count, u32, 3, 7);
			rest = 0xffff;          // a bit for each value that has not come yet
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
	u8 *end;                       // 0x4: after the last one that was read; if both are the same more are read
	u32 bits;                      // 0x8: of a value; only list_read_first_values uses it
	u32 sign_bit;                  // 0xc: the highest of these bits if it is a sign, else 0; the same function
	u8 symbols[16];                // 0x10: what the symbols of the code table stand for
	u32 table_bits;                // 0x20: bits of the longest code
	const u8 *table;               // 0x24
	u32 count_bits;                // 0x28: of the number that says how many values follow
	u8 *data;                      // 0x2c: memory for them
} s_list;
CHECK_SIZE(s_list, 0x30);

// The high half of a color has 16 code tables: the high half of the color before says which one is used. The low half uses the
// table in the s_list.
typedef struct s_color_tables      // 0x184 bytes
{
	u8 symbols[16][16];            // 0x0
	u32 table_bits[16];            // 0x100
	const u8 *tables[16];          // 0x140
	u32 last;                      // 0x180: the high half of the color before
} s_color_tables;
CHECK_SIZE(s_color_tables, 0x184);

typedef void (__cdecl *read_colors)(s_list *list, s_bits *stream, s_color_tables *tables);

// Reads a symbol with a code table, and gives what it stands for.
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

// Reads the sign of a number, one bit into `sign`; a number that is 0 has none.
#define READ_SIGN(number, sign) \
	if (number) \
	{ \
		BITS_GET_1(sign); \
		if (sign) \
			number = -number; \
	}

// Leaves the function if the last values of the list are not used up; else reads how many new ones there are, into `count`.
#define LIST_BEGINS(list, stream, count) \
	if ((list)->read != (list)->end) \
		return; \
	BITS_LOAD(stream); \
	BITS_GET(count, u32, (list)->count_bits, BITS_MASK((list)->count_bits))

// Ends a list that says "0 values": it has none for the rest of the plane. `read` is past `end` then and never meets it again.
#define LIST_ENDS(list) \
	(list)->read = (list)->data + 4; \
	(list)->end = (list)->data

// Reads the code tables of the colors: 16 for the high half (s_color_tables), and one for the low half.
// @retail 0x3e5810
static void list_read_color_symbols(s_list *list, s_bits *stream, s_color_tables *tables)
{
	u32 i;

	for (i = 0; i < 16; i++)
		symbols_read(stream, &tables->tables[i], &tables->table_bits[i], tables->symbols[i]);
	symbols_read(stream, &list->table, &list->table_bits, list->symbols);
	tables->last = 0;
}

#define k_first_repeat 12                                  // the symbols from here on are no block types
static const u8 g_type_repeats[4] = { 4, 8, 12, 32 };     // how often each of them repeats the last type

// The functions list_read_... do nothing if the last values of the list are not used up. The new ones begin with their number;
// for some lists a bit follows that says whether they are all the same.

// Reads block types: one type of 4 bits if all are the same, else a symbol for each. A symbol from k_first_repeat on repeats the
// type before it 4, 8, 12 or 32 times; if it is the first one, that is type 0.
// @retail 0x3e5880
static void list_read_types(s_list *list, s_bits *stream)
{
	u32 count, value;
	const u8 *table;
	u8 *out;
	u8 symbol, last, run, table_bits;
	BITS_LOCALS;

	LIST_BEGINS(list, stream, count);
	if (count != 0)
	{
		list->read = list->data;
		list->end = list->data + count;
		BITS_GET_1(value);
		if (value == 0)
		{
			// each type as a symbol, or a repetition of the last one
			out = list->data;
			table = list->table;
			table_bits = (u8)list->table_bits;
			last = 0;
			do
			{
				BITS_SYMBOL(symbol, table, table_bits, list->symbols);
				if (symbol >= k_first_repeat)
				{
					value = (last << 8) | last;
					run = g_type_repeats[symbol - k_first_repeat];
					value |= value << 16;
					count -= run;
					// four at a time if the place allows it; every run is a multiple of 4
					if (ADDRESS_BITS(out, 3))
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
			// all are the same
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

// Reads colors; `convert` changes each one for the version of the movie. If a bit says that all are the same, only one is read,
// and then repeated: `count` becomes -k_same_mark - count, so that the loop ends after one pass, which makes it one less; after
// the loop the number of colors is computed back from it.
#define k_same_mark 20
#define READ_COLORS(convert) \
	s32 count; \
	u32 value, table_bits, last; \
	const u8 *table; \
	u8 *out; \
	u8 high, low, color; \
	BITS_LOCALS; \
 \
	LIST_BEGINS(list, stream, count); \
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
			count = -k_same_mark - count; \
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
		if (count < -k_same_mark - 2)          /* more than one color */ \
			memset(list->data, list->data[0], -k_same_mark - 1 - count); \
		tables->last = last; \
	} \
	else \
	{ \
		LIST_ENDS(list); \
	} \
	BITS_STORE(stream)

// Reads colors in files of the older versions (k_movie_old): there a color is packed as a sign and its distance from 128.
// @retail 0x3e5b00
static void list_read_signed_colors(s_list *list, s_bits *stream, s_color_tables *tables)
{
	READ_COLORS(color = (u8)(((color & 0x80) ? -(color & 0x7f) : (color & 0x7f)) + 0x80));
}

// Reads colors in files of the newer versions, where the two symbols are the color itself.
// @retail 0x3e5dd0
static void list_read_colors(s_list *list, s_bits *stream, s_color_tables *tables)
{
	READ_COLORS((void)0);
}

// Reads the lengths of runs, each less one: one number of 4 bits if all are the same, else a symbol for each.
// @retail 0x3e6090
static void list_read_runs(s_list *list, s_bits *stream)
{
	u32 count, value, table_bits;
	const u8 *table;
	u8 *out;
	BITS_LOCALS;

	LIST_BEGINS(list, stream, count);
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

// Reads the patterns of blocks with two colors: a byte for each line of 8 pixels, in which a bit is 1 for the second color. The low
// half of the byte comes first.
// @retail 0x3e62a0
static void list_read_patterns(s_list *list, s_bits *stream)
{
	u32 count, table_bits;
	const u8 *table;
	u8 *out;
	u8 low, high;
	BITS_LOCALS;

	LIST_BEGINS(list, stream, count);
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

// Reads one of the two parts of the motion of blocks, in pixels: numbers with a sign, -15 to 15.
// @retail 0x3e64a0
static void list_read_motion(s_list *list, s_bits *stream)
{
	u32 count, value, table_bits;
	const u8 *table;
	u8 *out;
	s8 motion;
	BITS_LOCALS;

	LIST_BEGINS(list, stream, count);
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
				READ_SIGN(motion, value)
				*out++ = motion;
			} while (count != 0);
		}
		else
		{
			BITS_GET(motion, s8, 4, 15);
			READ_SIGN(motion, value)
			memset(list->data, motion, count);
		}
	}
	else
	{
		LIST_ENDS(list);
	}
	BITS_STORE(stream);
}

// Writes the same 16 bits `count` times. list_read_first_values, the only caller, gives twice the number that it wants, see there.
static __inline void fill_16(void *to, u16 value, u32 count)
{
	__asm
	{
		mov edi, [to]
		mov ax, [value]
		mov ecx, [count]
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

// Reads the first coefficients of transformed blocks, 16 bits each. The first of them is packed as it is, with list->bits bits;
// if one of these is a sign, it comes last, and is left out for 0. Each other one is packed as its difference to the one before.
// Up to 8 differences in a row take the same number of bits, and one more for the sign if they are not 0; with 0 bits the
// coefficients stay the same. As in the original fill_16, which repeats a coefficient, writes twice as much as is wanted: up to
// 16 bytes too many, which the next values overwrite, or for which a list has room after its values (k_list_extra).
// @retail 0x3e6720
static void list_read_first_values(s_list *list, s_bits *stream)
{
	u32 count, sign, size, group, i;
	s16 value, difference;
	s16 *out;
	BITS_LOCALS;

	LIST_BEGINS(list, stream, count);
	if (count != 0)
	{
		// the first one as it is
		out = (s16 *)list->data;
		if (list->sign_bit)
		{
			BITS_GET(value, s16, list->bits - 1, BITS_MASK(list->bits - 1));
			READ_SIGN(value, sign)
		}
		else
		{
			BITS_GET(value, s16, list->bits, BITS_MASK(list->bits));
		}
		*out++ = value;
		list->read = list->data;
		list->end = list->data + count * 2;
		count--;
		// the others in groups of up to 8 differences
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
					READ_SIGN(difference, sign)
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

#define k_list_extra 512             // a list has room for this many values more than are reckoned for a row of blocks
#define k_most_runs 48               // the room for lengths of runs for each block of a row

// Gives the size in bytes of a list whose values for a row of blocks take `bits` bits, with room for k_list_extra more; a
// multiple of 4.
#define LIST_SIZE(bits, value_size) ROUND_UP((bits) / 8 + k_list_extra * (value_size), 4)

// Sets `sizes` to the number of bytes that each of the nine lists (e_list) needs for a plane that is `width` pixels wide.
// @retail 0x3e6a40
void __stdcall list_get_sizes(u32 *sizes, u32 width)
{
	u32 blocks = width / 8;
	u32 byte_bits = width / 8 * 8;               // the bits of one byte for each block of a row

	sizes[_list_types] = LIST_SIZE(byte_bits, 1);
	sizes[_list_doubled_types] = LIST_SIZE(width / 16 * 8, 1);
	sizes[_list_colors] = LIST_SIZE(byte_bits * 64, 1);
	sizes[_list_patterns] = LIST_SIZE(byte_bits * 8, 1);
	sizes[_list_motion_x] = LIST_SIZE(byte_bits, 1);
	sizes[_list_motion_y] = LIST_SIZE(byte_bits, 1);
	sizes[_list_first_values] = LIST_SIZE(blocks * 16, 2);
	sizes[_list_first_differences] = LIST_SIZE(blocks * 16, 2);
	sizes[_list_runs] = LIST_SIZE(byte_bits * k_most_runs, 1);
}
