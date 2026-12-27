// Online library: the unpacker of downloaded packages (LZX): bits from the input, the tables of the three Huffman codes, blocks
// with and without an extra code for the low bits of the distance, plain blocks, and the call addresses of x86 code.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
}

struct s_unpacker                 // 0x7994 bytes
{
	byte *window;
	dword window_size;            // 0x4
	dword window_mask;            // 0x8
	dword last_offsets[3];        // 0xc: the last three distances
	short main_table[0x400];      // 0x18: symbol, or minus the number of a node
	short length_table[0x100];    // 0x818
	byte main_lengths[0xa18];     // 0xa18: bits of each symbol
	byte length_lengths[249];     // 0x1430
	byte unknown_1529[3];
	byte low_table[0x80];         // 0x152c: code for the low three bits of a distance
	byte low_lengths[8];          // 0x15ac
	short main_nodes[0x1430][2];  // 0x15b4
	short length_nodes[498][2];   // 0x6674
	const byte *input;            // 0x6e3c
	const byte *input_end;        // 0x6e40
	byte *output;                 // 0x6e44
	dword position;               // 0x6e48: bytes unpacked so far
	byte old_main_lengths[0xa18]; // 0x6e4c
	byte old_length_lengths[249]; // 0x7864
	byte unknown_795d[3];
	dword bits;                   // 0x7960: the next bits of the input, the first one on top
	char bit_count;               // 0x7964: how many of them, less 16
	byte unknown_7965[3];
	dword slots;                  // 0x7968: for distances, by the size of the window
	bool first_block;             // 0x796c
	bool failed;                  // 0x796d
	dword window_position;        // 0x7970
	dword translated_size;        // 0x7974: size of the program whose call addresses are packed as absolute ones; 0 = none
	dword translated_position;    // 0x7978
	dword frame;                  // 0x797c: how many blocks were unpacked
	long block_size;              // 0x7980
	long block_left;              // 0x7984
	long block_type;              // 0x7988: BLOCK_..
	long state;                   // 0x798c: UNPACK_..
	bool long_matches;            // 0x7990: matches over 257 bytes have a length of their own; never set
};

#define LITERALS 0x100                   // symbols of the main code that are bytes; behind them 8 for each slot of distances
#define LENGTH_SYMBOLS 249
// s_unpacker.state
#define UNPACK_BLOCK_STARTS 1
#define UNPACK_IN_BLOCK 2
// s_unpacker.block_type: the three kinds of LZX
#define BLOCK_VERBATIM 1
#define BLOCK_ALIGNED 2                  // with a code for the low bits of the distance
#define BLOCK_UNCOMPRESSED 3
#define X86_CALL 0xe8
#define TRANSLATED_FRAMES 0x8000         // after these many blocks calls stay as they are

extern const byte g_lzx_distance_bits[];    // extra bits of each distance slot
extern const dword g_lzx_first_distances[];   // its first distance
extern const byte g_lzx_modulo_17[];    // x modulo 17 for x from -17

// Begins again to count the bytes for the call addresses.
// @retail 0x3cc049
void __stdcall lzx_reset_translation(s_unpacker *unpacker)
{
	unpacker->translated_position = 0;
}

// Turns the addresses of x86 calls, which are packed as absolute ones, back into distances.
// @retail 0x3cc057
void __stdcall lzx_translate_calls(s_unpacker *unpacker, byte *data, long size)
{
	if (size <= 6)
	{
		unpacker->translated_position += size;
		return;
	}
	byte saved[6];
	byte *end = data + size;
	memcpy(saved, end - 6, 6);
	memset(end - 6, X86_CALL, 6);       // stops the search
	dword stop = unpacker->translated_position + size - 6;
	for (;;)
	{
		while (*data++ != X86_CALL)
			unpacker->translated_position++;
		dword position = unpacker->translated_position;
		if (position >= stop)
			break;
		dword address = *(dword *)data;
		if (address < unpacker->translated_size)
			*(dword *)data = address - position;
		else if (0 - address <= unpacker->translated_position)
			*(dword *)data = address + unpacker->translated_size;
		data += 4;
		unpacker->translated_position += 5;
	}
	unpacker->translated_position = stop + 6;
	memcpy((byte *)((dword)end - 6), saved, 6);
}

void __stdcall lzx_start_bits(s_unpacker *unpacker);
void __stdcall lzx_drop_bits(s_unpacker *unpacker, long count);
dword __stdcall lzx_take_bits(s_unpacker *unpacker, long count);
long __stdcall lzx_copy_plain(s_unpacker *unpacker, long position, long size);
bool __stdcall lzx_read_distances(s_unpacker *unpacker);
long __stdcall lzx_decode(s_unpacker *unpacker, long position, long size, long aligned);
void __stdcall lzx_write_output(s_unpacker *unpacker, dword size, const byte *data);
bool __stdcall lzx_read_codes(s_unpacker *unpacker);
bool __stdcall lzx_read_low_code(s_unpacker *unpacker);
bool __stdcall lzx_make_table(s_unpacker *unpacker, dword count, const byte *lengths, byte bits, short *table, short *nodes);
bool __stdcall lzx_make_low_table(s_unpacker *unpacker, const byte *lengths, byte *table);

// Unpacks so many bytes, with the heads of the blocks that begin there, and hands them out. -1 = bad data.
// @retail 0x3cc105
long __stdcall lzx_unpack_blocks(s_unpacker *unpacker, long size)
{
	long total = 0;
	while (size > 0)
	{
		if (unpacker->state == UNPACK_BLOCK_STARTS)
		{
			if (unpacker->first_block)
			{
				unpacker->first_block = false;
				if (lzx_take_bits(unpacker, 1))
				{
					dword high = lzx_take_bits(unpacker, 16);
					dword low = lzx_take_bits(unpacker, 16);
					unpacker->translated_size = (high << 16) | low;
				}
				else
					unpacker->translated_size = 0;
			}
			if (unpacker->block_type == BLOCK_UNCOMPRESSED)
			{
				if ((unpacker->block_size & 1) && unpacker->input < unpacker->input_end)
					unpacker->input++;
				unpacker->block_type = 0;
				lzx_start_bits(unpacker);
			}
			unpacker->block_type = lzx_take_bits(unpacker, 3);
			dword high = lzx_take_bits(unpacker, 8);
			dword middle = lzx_take_bits(unpacker, 8);
			dword low = lzx_take_bits(unpacker, 8);
			unpacker->block_left = unpacker->block_size = (((high << 8) + middle) << 8) + low;
			if (unpacker->block_type == BLOCK_ALIGNED)
				lzx_read_low_code(unpacker);
			if (unpacker->block_type == BLOCK_VERBATIM || unpacker->block_type == BLOCK_ALIGNED)
			{
				memcpy(unpacker->old_main_lengths, unpacker->main_lengths, unpacker->slots * 8 + LITERALS);
				memcpy(unpacker->old_length_lengths, unpacker->length_lengths, sizeof(unpacker->length_lengths));
				lzx_read_codes(unpacker);
			}
			else if (unpacker->block_type == BLOCK_UNCOMPRESSED)
			{
				if (!lzx_read_distances(unpacker))
					return -1;
			}
			else
				return -1;
			unpacker->state = UNPACK_IN_BLOCK;
		}
		while (unpacker->block_left > 0 && size > 0)
		{
			long error;
			long part = unpacker->block_left < size ? unpacker->block_left : size;
			if (part == 0)
				return -1;
			dword position = unpacker->window_position;
			if (unpacker->block_type == BLOCK_ALIGNED)
				error = lzx_decode(unpacker, position, part, 1);
			else if (unpacker->block_type == BLOCK_VERBATIM)
				error = lzx_decode(unpacker, position, part, 0);
			else if (unpacker->block_type == BLOCK_UNCOMPRESSED)
				error = lzx_copy_plain(unpacker, position, part);
			else
				error = -1;
			if (error != 0)
				return -1;
			unpacker->block_left -= part;
			size -= part;
			total += part;
		}
		if (unpacker->block_left == 0)
			unpacker->state = UNPACK_BLOCK_STARTS;
		if (size == 0)
			lzx_start_bits(unpacker);
	}
	if (unpacker->window_position == 0)
		lzx_write_output(unpacker, total, unpacker->window + unpacker->window_size - total);
	else
		lzx_write_output(unpacker, total, unpacker->window + unpacker->window_position - total);
	return total;
}

// Takes the first 32 bits of the input; nothing in a block that is not packed.
// @retail 0x3cc319
void __stdcall lzx_start_bits(s_unpacker *unpacker)
{
	if (unpacker->block_type != BLOCK_UNCOMPRESSED)
	{
		const byte *in = unpacker->input;
		if (in + 4 <= unpacker->input_end)
		{
			unpacker->bits = (((((in[1] << 8) | in[0]) << 8) | in[3]) << 8) | in[2];
			unpacker->bit_count = 16;
			unpacker->input = in + 4;
		}
	}
}

// The same, before each block of the cabinet.
// @retail 0x3cc36a
void __stdcall lzx_start_frame(s_unpacker *unpacker)
{
	lzx_start_bits(unpacker);
}

// Goes on by some bits and fills up from the input.
// @retail 0x3cc36f
void __stdcall lzx_drop_bits(s_unpacker *unpacker, long count)
{
	unpacker->bits <<= count;
	unpacker->bit_count -= (char)count;
	if (unpacker->bit_count <= 0)
	{
		if (unpacker->input >= unpacker->input_end)
		{
			unpacker->failed = true;
			return;
		}
		unpacker->bits |= (unpacker->input[0] | (unpacker->input[1] << 8)) << -unpacker->bit_count;
		unpacker->input += 2;
		unpacker->bit_count += 16;
		if (unpacker->bit_count <= 0)
		{
			if (unpacker->input >= unpacker->input_end)
			{
				unpacker->failed = true;
				return;
			}
			unpacker->bits |= (unpacker->input[0] | (unpacker->input[1] << 8)) << -unpacker->bit_count;
			unpacker->input += 2;
			unpacker->bit_count += 16;
		}
	}
}

// The next bits of the input as a number.
// @retail 0x3cc41c
dword __stdcall lzx_take_bits(s_unpacker *unpacker, long count)
{
	dword value = unpacker->bits >> (32 - count);
	lzx_drop_bits(unpacker, count);
	return value;
}

// Copies bytes of a block that is not packed into the window.
// @retail 0x3cc440
long __stdcall lzx_copy_plain(s_unpacker *unpacker, long position, long size)
{
	const byte *in = unpacker->input;
	long end = position + size;
	if (in + size > unpacker->input_end)
		return -1;
	while (position < end)
		unpacker->window[position++] = *in++;
	unpacker->input = in;
	unpacker->window_position = position & unpacker->window_mask;
	return position - end;
}

// Head of a block that is not packed: reads the last three distances.
// @retail 0x3cc493
bool __stdcall lzx_read_distances(s_unpacker *unpacker)
{
	unpacker->input -= 2;
	if (unpacker->input + 4 >= unpacker->input_end)
		return false;
	for (long i = 0; i < 3; i++)
	{
		unpacker->last_offsets[i] = (((((unpacker->input[3] << 8) | unpacker->input[2]) << 8) | unpacker->input[1]) << 8) | unpacker->input[0];
		unpacker->input += 4;
	}
	return true;
}

// the bit buffer of the inner loop: at least 16 valid bits before each code
#define FILL_BITS() \
	if (count <= 0) \
	{ \
		bits |= (in[0] | (in[1] << 8)) << -count; \
		in += 2; \
		count += 16; \
	}
#define DROP_BITS(n) \
	bits <<= (n); \
	count -= (n); \
	FILL_BITS()

// The inner loop: bytes and matches of a packed block, with or without a code of its own for the low three bits of the
// distance.
// @retail 0x3cc4f2
long __stdcall lzx_decode(s_unpacker *unpacker, long position, long size, long aligned)
{
	char count = unpacker->bit_count;
	dword bits = unpacker->bits;
	const byte *in = unpacker->input;
	const byte *input_end = unpacker->input_end;
	byte *window = unpacker->window;
	dword window_size = unpacker->window_size;
	dword window_mask = unpacker->window_mask;
	long end = position + size;
	while (position < end)
	{
		long symbol = unpacker->main_table[bits >> 22];
		if (symbol < 0)
		{
			dword mask = 0x200000;
			do
			{
				symbol = -symbol;
				if (bits & mask)
					symbol = unpacker->main_nodes[symbol][1];
				else
					symbol = unpacker->main_nodes[symbol][0];
				mask >>= 1;
			} while (symbol < 0);
		}
		if (in >= input_end)
			return -1;
		byte used = unpacker->main_lengths[symbol];
		DROP_BITS(used);
		symbol -= LITERALS;
		if (symbol < 0)
			window[position++] = (byte)symbol;
		else
		{
			long length = symbol & 7;
			if (length == 7)
			{
				length = unpacker->length_table[bits >> 24];
				if (length < 0)
				{
					dword mask = 0x800000;
					do
					{
						length = -length;
						if (bits & mask)
							length = unpacker->length_nodes[length][1];
						else
							length = unpacker->length_nodes[length][0];
						mask >>= 1;
					} while (length < 0);
				}
				byte used = unpacker->length_lengths[length];
				DROP_BITS(used);
				length += 7;
			}
			dword slot = symbol >> 3;
			dword offset;
			if (slot > 2)
			{
				if (aligned)
				{
					if (g_lzx_distance_bits[slot] >= 3)
					{
						if (g_lzx_distance_bits[slot] - 3 != 0)
						{
							offset = bits >> (32 - (g_lzx_distance_bits[slot] - 3));
							DROP_BITS(g_lzx_distance_bits[slot] - 3);
						}
						else
							offset = 0;
						offset = g_lzx_first_distances[slot] + offset * 8;
						long low = (char)unpacker->low_table[bits >> 25];
						DROP_BITS(unpacker->low_lengths[low]);
						offset += low;
					}
					else if (g_lzx_distance_bits[slot] != 0)
					{
						offset = bits >> (32 - g_lzx_distance_bits[slot]);
						DROP_BITS(g_lzx_distance_bits[slot]);
						offset += g_lzx_first_distances[slot];
					}
					else
						offset = g_lzx_first_distances[slot];
				}
				else if (slot > 3)
				{
					offset = bits >> (32 - g_lzx_distance_bits[slot]);
					DROP_BITS(g_lzx_distance_bits[slot]);
					FILL_BITS();
					offset += g_lzx_first_distances[slot];
				}
				else
					offset = 1;
				unpacker->last_offsets[2] = unpacker->last_offsets[1];
				unpacker->last_offsets[1] = unpacker->last_offsets[0];
				unpacker->last_offsets[0] = offset;
			}
			else
			{
				offset = unpacker->last_offsets[slot];
				if (slot != 0)
				{
					unpacker->last_offsets[slot] = unpacker->last_offsets[0];
					unpacker->last_offsets[0] = offset;
				}
			}
			length += 2;
			if (unpacker->long_matches && length == 0x101)
			{
				dword value = bits >> 23;
				DROP_BITS(9);
				if (value & 0x100)
				{
					if (value & 0x80)
					{
						if (value & 0x40)
						{
							value = (value & 0x3f) << 9;
							dword more = bits >> 23;
							DROP_BITS(9);
							value |= more;
						}
						else
						{
							value = (value & 0x3f) << 6;
							dword more = bits >> 26;
							DROP_BITS(6);
							value = (more | value) + 0x500;
						}
					}
					else
					{
						value = (value & 0x7f) << 3;
						dword more = bits >> 29;
						DROP_BITS(3);
						value = (more | value) + 0x100;
					}
				}
				length = value + 0x101;
			}
			dword from = (position - offset) & window_mask;
			if (from + length > window_size)
			{
				long part = window_size - from;
				length -= part;
				do
					window[position++] = window[from++];
				while (--part);
				from &= window_mask;
			}
			const byte *copy = window + from;
			do
				window[position++] = *copy++;
			while (--length);
		}
	}
	unpacker->bit_count = count;
	unpacker->bits = bits;
	unpacker->input = in;
	unpacker->window_position = position & window_mask;
	return position - end;
}

// Copies what is unpacked to the output and turns the call addresses back.
// @retail 0x3cc983
void __stdcall lzx_write_output(s_unpacker *unpacker, dword size, const byte *data)
{
	if (unpacker->output != 0)
	{
		memcpy(unpacker->output, data, size);
		if (unpacker->translated_size != 0 && unpacker->frame < TRANSLATED_FRAMES)
			lzx_translate_calls(unpacker, unpacker->output, size);
	}
}

// Reads code lengths: each as the difference to the one of the block before, runs shortened, and all of that in a code of its
// own.
// @retail 0x3cc9d0
bool __stdcall lzx_read_lengths(s_unpacker *unpacker, long count, const byte *old, byte *lengths)
{
	short nodes[47][2];
	short table[0x100];
	byte code_lengths[24];
	long i;
	for (i = 0; i < 20; i++)
		code_lengths[i] = (byte)lzx_take_bits(unpacker, 4);
	if (unpacker->failed)
		return false;
	lzx_make_table(unpacker, 20, code_lengths, 8, table, nodes[0]);
	for (i = 0; i < count; i++)
	{
		short symbol = table[unpacker->bits >> 24];
		if (symbol < 0)
		{
			dword mask = 0x800000;
			do
			{
				symbol = -symbol;
				if (unpacker->bits & mask)
					symbol = nodes[symbol][1];
				else
					symbol = nodes[symbol][0];
				mask >>= 1;
			} while (symbol < 0);
		}
		lzx_drop_bits(unpacker, code_lengths[symbol]);
		if (unpacker->failed)
			return false;
		if (symbol == 17)
		{
			long run = (byte)lzx_take_bits(unpacker, 4) + 4;
			if (i + run >= count)
				run = count - i;
			while (run-- > 0)
				lengths[i++] = 0;
			i--;
		}
		else if (symbol == 18)
		{
			long run = (byte)lzx_take_bits(unpacker, 5) + 20;
			if (i + run >= count)
				run = count - i;
			while (run-- > 0)
				lengths[i++] = 0;
			i--;
		}
		else if (symbol == 19)
		{
			long run = (byte)lzx_take_bits(unpacker, 1) + 4;
			if (i + run >= count)
				run = count - i;
			symbol = table[unpacker->bits >> 24];
			if (symbol < 0)
			{
				dword mask = 0x800000;
				do
				{
					symbol = -symbol;
					if (unpacker->bits & mask)
						symbol = nodes[symbol][1];
					else
						symbol = nodes[symbol][0];
					mask >>= 1;
				} while (symbol < 0);
			}
			lzx_drop_bits(unpacker, code_lengths[symbol]);
			byte value = g_lzx_modulo_17[17 + old[i] - symbol];
			while (run-- > 0)
				lengths[i++] = value;
			i--;
		}
		else
			lengths[i] = g_lzx_modulo_17[17 + old[i] - symbol];
	}
	return unpacker->failed ? false : true;
}

// Reads the main code and the code of the lengths, and makes their tables.
// @retail 0x3ccbd0
bool __stdcall lzx_read_codes(s_unpacker *unpacker)
{
	if (!lzx_read_lengths(unpacker, LITERALS, unpacker->old_main_lengths, unpacker->main_lengths))
		return false;
	if (!lzx_read_lengths(unpacker, unpacker->slots * 8, unpacker->old_main_lengths + LITERALS, unpacker->main_lengths + LITERALS))
		return false;
	if (!lzx_make_table(unpacker, unpacker->slots * 8 + LITERALS, unpacker->main_lengths, 10, unpacker->main_table, unpacker->main_nodes[0]))
		return false;
	if (!lzx_read_lengths(unpacker, LENGTH_SYMBOLS, unpacker->old_length_lengths, unpacker->length_lengths))
		return false;
	if (!lzx_make_table(unpacker, LENGTH_SYMBOLS, unpacker->length_lengths, 8, unpacker->length_table, unpacker->length_nodes[0]))
		return false;
	return true;
}

// Reads the code for the low three bits of the distances.
// @retail 0x3ccc84
bool __stdcall lzx_read_low_code(s_unpacker *unpacker)
{
	for (long i = 0; i < 8; i++)
		unpacker->low_lengths[i] = (byte)lzx_take_bits(unpacker, 3);
	if (unpacker->failed)
		return false;
	return lzx_make_low_table(unpacker, unpacker->low_lengths, unpacker->low_table) ? true : false;
}

// Makes the table of a code from its lengths. Longer codes than the table has bits go on in a tree. False if the lengths fit no
// code.
// @retail 0x3cccca
bool __stdcall lzx_make_table(s_unpacker *unpacker, dword count, const byte *lengths, byte bits, short *table, short *nodes)
{
	dword counts[17];
	dword starts[18];
	dword i;
	for (i = 1; i <= 16; i++)
		counts[i] = 0;
	for (i = 0; i < count; i++)
		counts[lengths[i]]++;
	starts[1] = 0;
	for (i = 1; i <= 16; i++)
		starts[i + 1] = starts[i] + (counts[i] << (16 - i));
	if (starts[17] != 0x10000)
	{
		if (starts[17] == 0)
		{
			memset(table, 0, (1 << bits) * 2);
			return true;
		}
		return false;
	}
	byte unused_bits = 16 - bits;
	for (i = 1; i <= bits; i++)
	{
		starts[i] >>= unused_bits;
		counts[i] = 1 << (bits - i);
	}
	while (i <= 16)
	{
		counts[i] = 1 << (16 - i);
		i++;
	}
	i = starts[bits + 1] >> unused_bits;
	if (i != 0x10000)
		memset(table + i, 0, ((1 << bits) - i) * 2);
	long node = count;
	for (long symbol = 0; symbol < (long)count; symbol++)
	{
		byte length = lengths[symbol];
		if (length == 0)
			continue;
		dword next = starts[length] + counts[length];
		if (length <= bits)
		{
			if (next > (dword)(1 << bits))
				return false;
			for (i = starts[length]; i < next; i++)
				table[i] = (short)symbol;
			starts[length] = next;
		}
		else
		{
			dword code = starts[length];
			starts[length] = next;
			short *place = &table[code >> unused_bits];
			byte left = length - bits;
			code <<= bits;
			do
			{
				if (*place == 0)
				{
					nodes[node * 2] = nodes[node * 2 + 1] = 0;
					*place = (short)-node;
					node++;
				}
				if ((short)code < 0)
					place = &nodes[-*place * 2 + 1];
				else
					place = &nodes[-*place * 2];
				code <<= 1;
			} while (--left);
			*place = (short)symbol;
		}
	}
	return true;
}

// The same for the small code of the low three bits.
// @retail 0x3ccec2
bool __stdcall lzx_make_low_table(s_unpacker *, const byte *lengths, byte *table)
{
	word counts[17];
	word starts[18];
	word i;
	for (i = 1; i <= 16; i++)
		counts[i] = 0;
	for (i = 0; i < 8; i++)
		counts[lengths[i]]++;
	starts[1] = 0;
	for (i = 1; i <= 16; i++)
		starts[i + 1] = starts[i] + (counts[i] << (16 - i));
	if (starts[17] != 0)
		return false;
	for (i = 1; i <= 7; i++)
	{
		starts[i] >>= 9;
		counts[i] = 1 << (7 - i);
	}
	for (i = 8; i <= 16; i++)
		counts[i] = 1 << (16 - i);
	memset(table, 0, 0x80);
	for (byte symbol = 0; symbol < 8; symbol++)
	{
		byte length = lengths[symbol];
		if (length != 0)
		{
			word next = starts[length] + counts[length];
			if (next > 0x80)
				return false;
			for (word k = starts[length]; k < next; k++)
				table[k] = symbol;
			starts[length] = next;
		}
	}
	return true;
}
