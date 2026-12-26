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

#define ROW_SIZE(bits, more) (((bits) / 8 + (more) + 3) & ~3)

// how much memory the rows of values need for a plane of this width
void __stdcall function_3e6a40(u32 *sizes, u32 width)
{
	u32 blocks = width / 8;
	u32 pixels = width / 8 * 8;

	sizes[0] = ROW_SIZE(pixels, 512);
	sizes[1] = ROW_SIZE(width / 16 * 8, 512);
	sizes[2] = ROW_SIZE(pixels * 64, 512);
	sizes[3] = ROW_SIZE(pixels * 8, 512);
	sizes[4] = ROW_SIZE(pixels, 512);
	sizes[5] = ROW_SIZE(pixels, 512);
	sizes[6] = ROW_SIZE(blocks * 16, 1024);
	sizes[7] = ROW_SIZE(blocks * 16, 1024);
	sizes[8] = ROW_SIZE(pixels * 48, 512);
}

// how many bits a number up to x needs
extern const u8 data_43bfd8[129];
#define BITS_OF(x) \
	((x) <= 128 ? data_43bfd8[x] : \
	(x) >= 2048 ? ((x) >= 8192 ? ((x) >= 16384 ? 15 : 14) : ((x) >= 4096 ? 13 : 12)) : \
	(x) >= 512 ? ((x) >= 1024 ? 11 : 10) : ((x) >= 256 ? 9 : 8))

static __forceinline void start_bundle(s_bundle *bundle, u32 width, u32 values, u32 bits, u32 has_sign, void *data)
{
	bundle->count_bits = BITS_OF(width / 8 * values + 511);
	bundle->data = (u8 *)data;
	bundle->read = 0;
	bundle->end = 0;
	bundle->bits = bits;
	bundle->has_sign = has_sign;
}

#define READ_TABLE(bundle) read_table_3e5180(&stream, &(bundle).table, &(bundle).table_bits, (bundle).symbols)

extern const u8 data_43e108[16][64];   // orders in which the pixels of a block are filled by runs
extern const u32 data_43be90[16];      // four pixels of a pattern: where the second color stands
extern const u32 data_43bed0[16];      // and the first
extern const u32 data_43bf10[4];       // the same for two pixels of double width
extern const u32 data_43bf20[4];

void __stdcall function_3eba70(u8 *out, u32 pitch, const s16 *in, u32 quality);
void __stdcall function_3ebaa0(u8 *out, u32 pitch, const s16 *in, u32 quality);
void __stdcall function_3ebad0(u8 *out, u32 pitch, const s16 *in, u32 quality, const u8 *old);
void __stdcall function_3ebe60(s16 *block, s_bits *stream);
void __stdcall function_3ecc50(u8 *to, u32 pitch, s_bits *stream, u32 count, const u8 *from);

// copies a block inside or between pictures
static __forceinline void copy_block(u8 *to, const u8 *from, u32 pitch)
{
	__asm
	{
		push esi
		push edi
		push ebp
		push ebx
		mov esi, [from]
		mov edi, [to]
		mov ebp, [pitch]
		mov eax, [esi]
		mov ebx, [esi + 4]
		mov ecx, [esi + ebp]
		mov edx, [esi + ebp + 4]
		lea esi, [esi + ebp * 2]
		mov [edi], eax
		mov [edi + 4], ebx
		mov [edi + ebp], ecx
		mov [edi + ebp + 4], edx
		lea edi, [edi + ebp * 2]
		mov eax, [esi]
		mov ebx, [esi + 4]
		mov ecx, [esi + ebp]
		mov edx, [esi + ebp + 4]
		lea esi, [esi + ebp * 2]
		mov [edi], eax
		mov [edi + 4], ebx
		mov [edi + ebp], ecx
		mov [edi + ebp + 4], edx
		lea edi, [edi + ebp * 2]
		mov eax, [esi]
		mov ebx, [esi + 4]
		mov ecx, [esi + ebp]
		mov edx, [esi + ebp + 4]
		lea esi, [esi + ebp * 2]
		mov [edi], eax
		mov [edi + 4], ebx
		mov [edi + ebp], ecx
		mov [edi + ebp + 4], edx
		lea edi, [edi + ebp * 2]
		mov eax, [esi]
		mov ebx, [esi + 4]
		mov ecx, [esi + ebp]
		mov edx, [esi + ebp + 4]
		mov [edi], eax
		mov [edi + 4], ebx
		mov [edi + ebp], ecx
		mov [edi + ebp + 4], edx
		pop ebx
		pop ebp
		pop edi
		pop esi
	}
}

// 64 bytes in a row become a block
#define PUT_BLOCK(to, from, pitch) \
	__asm push esi \
	__asm push edi \
	__asm push ebp \
	__asm push ebx \
	__asm mov esi, [from] \
	__asm mov edi, [to] \
	__asm mov ebp, [pitch] \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + 8] \
	__asm mov edx, [esi + 12] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + ebp], ecx \
	__asm mov [edi + ebp + 4], edx \
	__asm lea edi, [edi + ebp * 2] \
	__asm mov eax, [esi + 16] \
	__asm mov ebx, [esi + 20] \
	__asm mov ecx, [esi + 24] \
	__asm mov edx, [esi + 28] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + ebp], ecx \
	__asm mov [edi + ebp + 4], edx \
	__asm lea edi, [edi + ebp * 2] \
	__asm mov eax, [esi + 32] \
	__asm mov ebx, [esi + 36] \
	__asm mov ecx, [esi + 40] \
	__asm mov edx, [esi + 44] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + ebp], ecx \
	__asm mov [edi + ebp + 4], edx \
	__asm lea edi, [edi + ebp * 2] \
	__asm mov eax, [esi + 48] \
	__asm mov ebx, [esi + 52] \
	__asm mov ecx, [esi + 56] \
	__asm mov edx, [esi + 60] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + ebp], ecx \
	__asm mov [edi + ebp + 4], edx \
	__asm pop ebx \
	__asm pop ebp \
	__asm pop edi \
	__asm pop esi

// the same with the local array `pixels`
#define PUT_PIXELS(to, pitch) \
	__asm push esi \
	__asm push edi \
	__asm push ebx \
	__asm mov edi, [to] \
	__asm mov esi, [pitch] \
	__asm mov eax, dword ptr pixels[0] \
	__asm mov ebx, dword ptr pixels[4] \
	__asm mov ecx, dword ptr pixels[8] \
	__asm mov edx, dword ptr pixels[12] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + esi], ecx \
	__asm mov [edi + esi + 4], edx \
	__asm lea edi, [edi + esi * 2] \
	__asm mov eax, dword ptr pixels[16] \
	__asm mov ebx, dword ptr pixels[20] \
	__asm mov ecx, dword ptr pixels[24] \
	__asm mov edx, dword ptr pixels[28] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + esi], ecx \
	__asm mov [edi + esi + 4], edx \
	__asm lea edi, [edi + esi * 2] \
	__asm mov eax, dword ptr pixels[32] \
	__asm mov ebx, dword ptr pixels[36] \
	__asm mov ecx, dword ptr pixels[40] \
	__asm mov edx, dword ptr pixels[44] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + esi], ecx \
	__asm mov [edi + esi + 4], edx \
	__asm lea edi, [edi + esi * 2] \
	__asm mov eax, dword ptr pixels[48] \
	__asm mov ebx, dword ptr pixels[52] \
	__asm mov ecx, dword ptr pixels[56] \
	__asm mov edx, dword ptr pixels[60] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + esi], ecx \
	__asm mov [edi + esi + 4], edx \
	__asm pop ebx \
	__asm pop edi \
	__asm pop esi

#define GET_PIXELS(from, pitch) \
	__asm push esi \
	__asm push edi \
	__asm push ebx \
	__asm mov esi, [from] \
	__asm mov edi, [pitch] \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + edi] \
	__asm mov edx, [esi + edi + 4] \
	__asm lea esi, [esi + edi * 2] \
	__asm mov dword ptr pixels[0], eax \
	__asm mov dword ptr pixels[4], ebx \
	__asm mov dword ptr pixels[8], ecx \
	__asm mov dword ptr pixels[12], edx \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + edi] \
	__asm mov edx, [esi + edi + 4] \
	__asm lea esi, [esi + edi * 2] \
	__asm mov dword ptr pixels[16], eax \
	__asm mov dword ptr pixels[20], ebx \
	__asm mov dword ptr pixels[24], ecx \
	__asm mov dword ptr pixels[28], edx \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + edi] \
	__asm mov edx, [esi + edi + 4] \
	__asm lea esi, [esi + edi * 2] \
	__asm mov dword ptr pixels[32], eax \
	__asm mov dword ptr pixels[36], ebx \
	__asm mov dword ptr pixels[40], ecx \
	__asm mov dword ptr pixels[44], edx \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + edi] \
	__asm mov edx, [esi + edi + 4] \
	__asm mov dword ptr pixels[48], eax \
	__asm mov dword ptr pixels[52], ebx \
	__asm mov dword ptr pixels[56], ecx \
	__asm mov dword ptr pixels[60], edx \
	__asm pop ebx \
	__asm pop edi \
	__asm pop esi

// two bytes become four, each twice
#define TWICE(word) (((((word) & ~0xff) << 8 | (word)) << 8) | ((word) & 0xff))

// the same with bytes that do not stand at an even address
#define GET_TWICE(value, in, at) \
	second_byte = (in)[(at) + 1]; \
	value = (in)[at]; \
	value = (((((second_byte << 8) | second_byte) << 8) | value) << 8) | value

#define FOUR_TIMES(value) \
	value |= value << 8; \
	value |= value << 16

#define FILL_8(to, value) \
	((u32 *)(to))[0] = value; \
	((u32 *)(to))[1] = value

#define FILL_16(to, value) \
	((u32 *)(to))[0] = value; \
	((u32 *)(to))[1] = value; \
	((u32 *)(to))[2] = value; \
	((u32 *)(to))[3] = value

#define PATTERN_8(to) \
	bits = *patterns.read++; \
	((u32 *)(to))[0] = (data_43be90[bits & 15] & second) | (data_43bed0[bits & 15] & first); \
	((u32 *)(to))[1] = (data_43be90[bits >> 4] & second) | (data_43bed0[bits >> 4] & first)

// fills the local array `pixels` along one of the orders: runs of one color, or that many different ones
#define READ_RUNS \
	{ \
		i = 0; \
		do \
		{ \
			BITS_GET_1(value); \
			if (value) \
			{ \
				u8 color = *colors.read++; \
				for (count = *runs.read++ + 1; count != 0; count--) \
					pixels[order[i++]] = color; \
			} \
			else \
			{ \
				for (count = *runs.read++ + 1; count != 0; count--) \
					pixels[order[i++]] = *colors.read++; \
			} \
		} while (i < 63); \
		if (i == 63) \
			pixels[order[63]] = *colors.read++; \
	}

#define MOVED(from) ((from) + *(s8 *)motion_y.read++ * pitch + *(s8 *)motion_x.read++)

// decodes one plane; returns the end of its data
static const u8 *decode_plane_3e6ae0(u8 *to_start, const u8 *from_start, u8 *mask_start, u32 width, u32 height, u32 pitch, u32 step,
	void *const *rows, const u8 *data, u32 flags, u32 *unchanged_out)
{
	s_color_tables color_tables;
	s16 block[64];
	s_bundle levels_2, levels_1, sub_types, types, motion_x, motion_y, runs, patterns, colors;
	u8 pixels[64];
	s_bits stream;
	read_colors read_color_row;
	u32 row_end, mask_pitch, half, x, y, left, unchanged, value;
	s32 i, count;
	const u8 *moved, *from;
	u8 *to, *mask;

	row_end = pitch * 8 - width;
	to = to_start;
	from = from_start;
	mask = mask_start;
	x = 0;
	BITS_START(stream, data);
	unchanged = 0;
	mask_pitch = pitch / (16 / step);
	read_color_row = read_signed_colors_3e5b00;
	if (!(flags & 0x8000))
		read_color_row = read_colors_3e5dd0;
	start_bundle(&types, width, 1, 4, 0, rows[0]);
	half = width / 2;
	start_bundle(&sub_types, half, 1, 4, 0, rows[1]);
	start_bundle(&colors, width, 64, 8, 0, rows[2]);
	start_bundle(&patterns, width, 8, 8, 0, rows[3]);
	start_bundle(&motion_x, width, 1, 5, 16, rows[4]);
	start_bundle(&motion_y, width, 1, 5, 16, rows[5]);
	start_bundle(&levels_1, width, 1, 11, 0, rows[6]);
	start_bundle(&levels_2, width, 1, 11, 1024, rows[7]);
	start_bundle(&runs, width, 48, 4, 0, rows[8]);
	READ_TABLE(types);
	READ_TABLE(sub_types);
	read_color_tables_3e5810(&colors, &stream, &color_tables);
	READ_TABLE(patterns);
	READ_TABLE(motion_x);
	READ_TABLE(motion_y);
	READ_TABLE(runs);
	for (y = 0; y < height; y += 8)
	{
		read_types_3e5880(&types, &stream);
		read_types_3e5880(&sub_types, &stream);
		read_color_row(&colors, &stream, &color_tables);
		read_patterns_3e62a0(&patterns, &stream);
		read_motion_3e64a0(&motion_x, &stream);
		read_motion_3e64a0(&motion_y, &stream);
		read_levels_3e6720(&levels_1, &stream);
		read_levels_3e6720(&levels_2, &stream);
		read_runs_3e6090(&runs, &stream);
		for (left = width; left != 0; left -= 8)
		{
			switch (*types.read++)
			{
			case 0:                // as in the last picture
				moved = from;
				copy_block(to, moved, pitch);
				if (mask[x >> 1] == 0)
					unchanged++;
				break;
			case 1:                // 16x16 pixels, each of them doubled in both directions
				if (!(y & 8))
				{
					switch (*sub_types.read++)
					{
					case 3:
					{
						u8 *line, *line_2;
						const u16 *in;
						const u8 *order;
						BITS_LOCALS;

						BITS_LOAD(&stream);
						BITS_GET(value, u32, 4, 15);
						order = data_43e108[value];
						READ_RUNS;
						line = to;
						line_2 = to + pitch;
						in = (const u16 *)pixels;
						for (i = 0; i < 8; i++)
						{
							value = in[0];
							value = TWICE(value);
							*(u32 *)line = value;
							*(u32 *)line_2 = value;
							value = in[1];
							value = TWICE(value);
							*(u32 *)(line + 4) = value;
							*(u32 *)(line_2 + 4) = value;
							value = in[2];
							value = TWICE(value);
							*(u32 *)(line + 8) = value;
							*(u32 *)(line_2 + 8) = value;
							value = in[3];
							value = TWICE(value);
							*(u32 *)(line + 12) = value;
							*(u32 *)(line_2 + 12) = value;
							in += 4;
							line = line_2 + pitch;
							line_2 = line + pitch;
						}
						BITS_STORE(&stream);
						break;
					}
					case 5:
						block[0] = *(s16 *)levels_1.read;
						levels_1.read += 2;
						function_3ebe60(block, &stream);
						BITS_GET_FROM(stream, value, u32, 4, 15);
						function_3ebaa0(to, pitch, block, value);
						break;
					case 6:
					{
						u8 *line, *line_2;

						value = *colors.read++;
						FOUR_TIMES(value);
						line = to;
						line_2 = line + pitch;
						FILL_16(line, value);
						FILL_16(line_2, value);
						line = line_2 + pitch;
						line_2 = line + pitch;
						FILL_16(line, value);
						FILL_16(line_2, value);
						line = line_2 + pitch;
						line_2 = line + pitch;
						FILL_16(line, value);
						FILL_16(line_2, value);
						line = line_2 + pitch;
						line_2 = line + pitch;
						FILL_16(line, value);
						FILL_16(line_2, value);
						line = line_2 + pitch;
						line_2 = line + pitch;
						FILL_16(line, value);
						FILL_16(line_2, value);
						line = line_2 + pitch;
						line_2 = line + pitch;
						FILL_16(line, value);
						FILL_16(line_2, value);
						line = line_2 + pitch;
						line_2 = line + pitch;
						FILL_16(line, value);
						FILL_16(line_2, value);
						line = line_2 + pitch;
						line_2 = line + pitch;
						FILL_16(line, value);
						FILL_16(line_2, value);
						break;
					}
					case 8:
					{
						u32 first, second, bits;
						u8 *line, *line_2;

						first = *colors.read++;
						second = *colors.read++;
						first |= first << 8;
						second |= second << 8;
						first |= first << 16;
						second |= second << 16;
						line = to;
						line_2 = line + pitch;
						for (i = 0; i < 8; i++)
						{
							bits = *patterns.read++;
							value = (data_43bf10[bits & 3] & second) | (data_43bf20[bits & 3] & first);
							((u32 *)line)[0] = value;
							((u32 *)line_2)[0] = value;
							value = (data_43bf10[(bits >> 2) & 3] & second) | (data_43bf20[(bits >> 2) & 3] & first);
							((u32 *)line)[1] = value;
							((u32 *)line_2)[1] = value;
							value = (data_43bf10[(bits >> 4) & 3] & second) | (data_43bf20[(bits >> 4) & 3] & first);
							((u32 *)line)[2] = value;
							((u32 *)line_2)[2] = value;
							value = (data_43bf10[bits >> 6] & second) | (data_43bf20[bits >> 6] & first);
							((u32 *)line)[3] = value;
							((u32 *)line_2)[3] = value;
							line = line_2 + pitch;
							line_2 = line + pitch;
						}
						break;
					}
					case 9:
					{
						u8 *line = to;
						u8 *line_2 = to + pitch;
						u32 second_byte;

						if ((u32)colors.read & 3)
						{
							for (i = 0; i < 8; i++)
							{
								GET_TWICE(value, colors.read, 0);
								((u32 *)line)[0] = value;
								((u32 *)line_2)[0] = value;
								GET_TWICE(value, colors.read, 2);
								((u32 *)line)[1] = value;
								((u32 *)line_2)[1] = value;
								GET_TWICE(value, colors.read, 4);
								((u32 *)line)[2] = value;
								((u32 *)line_2)[2] = value;
								GET_TWICE(value, colors.read, 6);
								((u32 *)line)[3] = value;
								((u32 *)line_2)[3] = value;
								colors.read += 8;
								line += pitch * 2;
								line_2 += pitch * 2;
							}
						}
						else
						{
							for (i = 0; i < 8; i++)
							{
								value = ((u16 *)colors.read)[0];
								value = TWICE(value);
								((u32 *)line)[0] = value;
								((u32 *)line_2)[0] = value;
								value = ((u16 *)colors.read)[1];
								value = TWICE(value);
								((u32 *)line)[1] = value;
								((u32 *)line_2)[1] = value;
								value = ((u16 *)colors.read)[2];
								value = TWICE(value);
								((u32 *)line)[2] = value;
								((u32 *)line_2)[2] = value;
								value = ((u16 *)colors.read)[3];
								value = TWICE(value);
								((u32 *)line)[3] = value;
								((u32 *)line_2)[3] = value;
								colors.read += 8;
								line += pitch * 2;
								line_2 += pitch * 2;
							}
						}
						break;
					}
					}
				}
				from += 8;
				left -= 8;
				to += 8;
				mask[x >> 1] = 1;
				x += step;
				mask[x >> 1] = 1;
				break;
			case 2:                // moved
				mask[x >> 1] = 1;
				moved = MOVED(from);
				copy_block(to, moved, pitch);
				break;
			case 3:                // runs
			{
				const u8 *order;
				BITS_LOCALS;

				BITS_LOAD(&stream);
				BITS_GET(value, u32, 4, 15);
				order = data_43e108[value];
				mask[x >> 1] = 1;
				READ_RUNS;
				PUT_PIXELS(to, pitch);
				BITS_STORE(&stream);
				break;
			}
			case 4:                // moved, with a few changed pixels
				mask[x >> 1] = 1;
				moved = MOVED(from);
				GET_PIXELS(moved, pitch);
				BITS_GET_FROM(stream, value, u32, 7, 127);
				function_3ecc50(to, pitch, &stream, value, pixels);
				break;
			case 5:                // transformed
				mask[x >> 1] = 1;
				block[0] = *(s16 *)levels_1.read;
				levels_1.read += 2;
				function_3ebe60(block, &stream);
				BITS_GET_FROM(stream, value, u32, 4, 15);
				function_3eba70(to, pitch, block, value);
				break;
			case 6:                // one color
			{
				u8 *line, *line_2;

				value = *colors.read++;
				mask[x >> 1] = 1;
				FOUR_TIMES(value);
				line = to;
				line_2 = line + pitch;
				FILL_8(line, value);
				FILL_8(line_2, value);
				line = line_2 + pitch;
				line_2 = line + pitch;
				FILL_8(line, value);
				FILL_8(line_2, value);
				line = line_2 + pitch;
				line_2 = line + pitch;
				FILL_8(line, value);
				FILL_8(line_2, value);
				line = line_2 + pitch;
				line_2 = line + pitch;
				FILL_8(line, value);
				FILL_8(line_2, value);
				break;
			}
			case 7:                // moved, with a transformed difference
				mask[x >> 1] = 1;
				moved = MOVED(from);
				GET_PIXELS(moved, pitch);
				block[0] = *(s16 *)levels_2.read;
				levels_2.read += 2;
				function_3ebe60(block, &stream);
				BITS_GET_FROM(stream, value, u32, 4, 15);
				function_3ebad0(to, pitch, block, value, pixels);
				break;
			case 8:                // two colors
			{
				u32 first, second, bits;
				u8 *line, *line_2;

				first = *colors.read++;
				second = *colors.read++;
				mask[x >> 1] = 1;
				FOUR_TIMES(first);
				FOUR_TIMES(second);
				line = to;
				line_2 = line + pitch;
				PATTERN_8(line);
				PATTERN_8(line_2);
				line = line_2 + pitch;
				line_2 = line + pitch;
				PATTERN_8(line);
				PATTERN_8(line_2);
				line = line_2 + pitch;
				line_2 = line + pitch;
				PATTERN_8(line);
				PATTERN_8(line_2);
				line = line_2 + pitch;
				line_2 = line + pitch;
				PATTERN_8(line);
				PATTERN_8(line_2);
				break;
			}
			case 9:                // as they are
				mask[x >> 1] = 1;
				PUT_BLOCK(to, colors.read, pitch);
				colors.read += 64;
				break;
			}
			x += step;
			to += 8;
			from += 8;
		}
		if (step == 1)
		{
			if (y & 8)
				mask += mask_pitch;
		}
		else
			mask += mask_pitch;
		to += row_end;
		from += row_end;
		x = 0;
	}
	*unchanged_out = unchanged;
	return (const u8 *)stream.from;
}

const u8 *__stdcall caller(const u8 *data, u8 *to, const u8 *from, u32 width, u32 height, u32 pitch, u8 *mask, void *const *rows, u32 flags, u32 *count)
{
	data = decode_plane_3e6ae0(to, from, mask, width, height, pitch, 2, rows, data, flags, count);
	return decode_plane_3e6ae0(to, from, mask, width, height, pitch, 1, rows, data, flags, count);
}
