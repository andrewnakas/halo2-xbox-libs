// Online library: the unpacker of downloaded packages (LZX, the public method of cabinet files). lzx_unpack in lzx_start.cpp calls
// lzx_unpack_blocks for each block of the cabinet, up to 32 KB; begin there. The parts: bits from the input, the tables of the Huffman codes
// (one for bytes and matches, one for lengths, a small one for the low bits of the distance), blocks with and without that small code,
// plain blocks, and the call addresses of x86 code.
//
// What is unpacked is bytes and matches: a match copies bytes that lie some distance back in the window. The blocks of LZX with their codes
// have nothing to do with those of the cabinet: one may go over several of them.
//
// How a code is read: the table takes the next bits as a number (10 bits for the main code, 8 for that of the lengths, 7 for that of the low
// bits) and gives the symbol. If it is negative the code is longer: minus the value is a node of a tree, and each further bit chooses one of
// its two sides. The small code for the low bits has no longer ones.
// @flags /O1 /Oi
#include "xonline_lib.h"

// s_unpacker.block_type: the three kinds of LZX
#define k_block_verbatim 1
#define k_block_aligned 2                  // with a code for the low bits of the distance
#define k_block_uncompressed 3
#define k_x86_call 0xe8
#define k_call_tail 6                      // in the last bytes of a block no calls are looked for
#define k_translated_frames 0x8000         // after these many blocks calls stay as they are

#define k_main_table_bits 10
#define k_length_table_bits 8              // also of the code in which the code lengths are written
#define k_low_table_bits 7
#define TABLE_INDEX(bits, table_bits) ((bits) >> (32 - (table_bits)))
#define FIRST_TREE_BIT(table_bits) (1u << (31 - (table_bits)))   // the bit behind those that the table takes

#define k_most_code_bits 16
#define k_all_codes 0x10000                // so many numbers of 16 bits there are; the codes of a complete table take all of them

#define k_shortest_match 2
#define k_long_match 0x101                 // the longest length that a symbol can give

// The code of the code lengths: symbols up to 16 are differences, the others are runs
#define k_length_code_symbols 20
#define k_run_of_zeros 17                  // 4 to 19 lengths of 0
#define k_long_run_of_zeros 18             // 20 to 51
#define k_run_of_same 19                   // 4 or 5 times the length that follows

// The bit buffer of the inner loop: the next bit is on top, and `count` + 16 bits are valid; at least 16 before each code.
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

// Goes on where the table of a code ends: as long as `symbol` is below 0 it is minus the number of a node, and the next bit chooses the side.
#define FOLLOW_TREE(symbol, nodes, bits, table_bits) \
	if (symbol < 0) \
	{ \
		dword mask = FIRST_TREE_BIT(table_bits); \
		do \
		{ \
			symbol = -symbol; \
			if (bits & mask) \
				symbol = nodes[symbol][1]; \
			else \
				symbol = nodes[symbol][0]; \
			mask >>= 1; \
		} while (symbol < 0); \
	}

extern const dword g_lzx_first_distances[];   // of each slot; how many bits follow is in g_lzx_distance_bits
extern const byte g_lzx_modulo_17[];          // x modulo 17, for x from -17 on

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

// Begins again to count the bytes for the call addresses: a new program.
// @retail 0x3cc049
void __stdcall lzx_reset_translation(s_unpacker *unpacker)
{
	unpacker->translated_position = 0;
}

// Turns the addresses of x86 calls, which are packed as absolute ones, back into distances. An address below translated_size becomes the
// distance from the call; one from minus the present position to -1 gets translated_size added. All others were left alone by the packer.
// @retail 0x3cc057
void __stdcall lzx_translate_calls(s_unpacker *unpacker, byte *data, long size)
{
	if (size <= k_call_tail)
	{
		unpacker->translated_position += size;
		return;
	}
	byte saved[k_call_tail];
	byte *end = data + size;
	memcpy(saved, end - k_call_tail, k_call_tail);
	memset(end - k_call_tail, k_x86_call, k_call_tail);       // stops the search
	dword stop = unpacker->translated_position + size - k_call_tail;
	for (;;)
	{
		while (*data++ != k_x86_call)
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
	unpacker->translated_position = stop + k_call_tail;
	memcpy((byte *)((dword)end - k_call_tail), saved, k_call_tail);
}

// Unpacks the next `size` bytes of the output, with the heads of the LZX blocks that begin there, and hands them out; it goes on in the middle
// of a block if the last call has ended there. Returns how many, or -1 for bad data. As in the original a damaged code is not seen here:
// nobody looks at the results of lzx_read_low_code and lzx_read_codes, and lzx_read_lengths does not look at that of lzx_make_table.
// @retail 0x3cc105
long __stdcall lzx_unpack_blocks(s_unpacker *unpacker, long size)
{
	long total = 0;
	while (size > 0)
	{
		if (unpacker->state == k_unpack_block_starts)
		{
			// at the very beginning: whether there are calls of x86 code to translate, and up to which address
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
			if (unpacker->block_type == k_block_uncompressed)
			{
				if ((unpacker->block_size & 1) && unpacker->input < unpacker->input_end)
					unpacker->input++;             // the input goes on at an even place
				unpacker->block_type = 0;
				lzx_start_bits(unpacker);
			}

			// the head of the block: kind, size in 24 bits, then its codes or, of a plain block, the last distances
			unpacker->block_type = lzx_take_bits(unpacker, 3);
			dword high = lzx_take_bits(unpacker, 8);
			dword middle = lzx_take_bits(unpacker, 8);
			dword low = lzx_take_bits(unpacker, 8);
			unpacker->block_left = unpacker->block_size = (((high << 8) + middle) << 8) + low;
			if (unpacker->block_type == k_block_aligned)
				lzx_read_low_code(unpacker);
			if (unpacker->block_type == k_block_verbatim || unpacker->block_type == k_block_aligned)
			{
				memcpy(unpacker->old_main_lengths, unpacker->main_lengths, unpacker->slots * 8 + k_literals);
				memcpy(unpacker->old_length_lengths, unpacker->length_lengths, sizeof(unpacker->length_lengths));
				lzx_read_codes(unpacker);
			}
			else if (unpacker->block_type == k_block_uncompressed)
			{
				if (!lzx_read_distances(unpacker))
					return -1;
			}
			else
				return -1;
			unpacker->state = k_unpack_in_block;
		}

		// what is there of the block, or as much as was asked for
		while (unpacker->block_left > 0 && size > 0)
		{
			long error;
			long part = unpacker->block_left < size ? unpacker->block_left : size;
			if (part == 0)                          // never, as in the original: both are above 0 here
				return -1;
			dword position = unpacker->window_position;
			if (unpacker->block_type == k_block_aligned)
				error = lzx_decode(unpacker, position, part, 1);
			else if (unpacker->block_type == k_block_verbatim)
				error = lzx_decode(unpacker, position, part, 0);
			else if (unpacker->block_type == k_block_uncompressed)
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
			unpacker->state = k_unpack_block_starts;
		if (size == 0)
			lzx_start_bits(unpacker);
	}
	if (unpacker->window_position == 0)       // the window is full: the bytes are at its end
		lzx_write_output(unpacker, total, unpacker->window + unpacker->window_size - total);
	else
		lzx_write_output(unpacker, total, unpacker->window + unpacker->window_position - total);
	return total;
}

// Takes the next 32 bits of the input into the bit buffer; nothing in a block that is not packed, or if there are less.
// @retail 0x3cc319
void __stdcall lzx_start_bits(s_unpacker *unpacker)
{
	if (unpacker->block_type != k_block_uncompressed)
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

// Fills the bit buffer before each block of the cabinet, with lzx_start_bits.
// @retail 0x3cc36a
void __stdcall lzx_start_frame(s_unpacker *unpacker)
{
	lzx_start_bits(unpacker);
}

// Takes 16 bits more from the input into the bit buffer. False, and unpacker->failed is set, if there is no more.
__forceinline bool take_word(s_unpacker *unpacker)
{
	if (unpacker->input >= unpacker->input_end)
	{
		unpacker->failed = true;
		return false;
	}
	unpacker->bits |= (unpacker->input[0] | (unpacker->input[1] << 8)) << -unpacker->bit_count;
	unpacker->input += 2;
	unpacker->bit_count += 16;
	return true;
}

// Goes on by some bits and fills up from the input, 16 bits at a time. If there is no more, unpacker->failed is set.
// @retail 0x3cc36f
void __stdcall lzx_drop_bits(s_unpacker *unpacker, long count)
{
	unpacker->bits <<= count;
	unpacker->bit_count -= (char)count;
	if (unpacker->bit_count <= 0)
	{
		if (!take_word(unpacker))
			return;
		if (unpacker->bit_count <= 0)
			take_word(unpacker);
	}
}

// The next bits of the input as a number, 1 to 16 of them.
// @retail 0x3cc41c
dword __stdcall lzx_take_bits(s_unpacker *unpacker, long count)
{
	dword value = unpacker->bits >> (32 - count);
	lzx_drop_bits(unpacker, count);
	return value;
}

// Copies bytes of a block that is not packed into the window. Returns 0, or -1 if the input has not so many.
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

// Head of a block that is not packed: reads the last three distances, 12 bytes. The bit buffer has read two bytes too many by now, so it goes
// back first. False if no more than 4 bytes are left; as in the original it does not look whether all 12 are there.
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

// The inner loop: bytes and matches of a packed block, with or without (`aligned`) a code of its own for the low three bits of the
// distance. Returns 0, -1 if the input ends too early, or how many bytes the last match goes too far; the caller takes both as bad data.
//
// Symbols below 256 are bytes. From 256 on they are matches: of the symbol less 256 the low three bits are the length less 2 (7 = a symbol of
// the length code follows and is added), the rest is the slot of the distance. Slots 0 to 2 are the last three distances; the others give the
// first distance and how many bits follow.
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
		// a byte, or the length and the slot of a match
		long symbol = unpacker->main_table[TABLE_INDEX(bits, k_main_table_bits)];
		FOLLOW_TREE(symbol, unpacker->main_nodes, bits, k_main_table_bits);
		if (in >= input_end)
			return -1;
		byte used = unpacker->main_lengths[symbol];
		DROP_BITS(used);
		symbol -= k_literals;
		if (symbol < 0)
			window[position++] = (byte)symbol;
		else
		{
			long length = symbol & 7;
			if (length == 7)
			{
				length = unpacker->length_table[TABLE_INDEX(bits, k_length_table_bits)];
				FOLLOW_TREE(length, unpacker->length_nodes, bits, k_length_table_bits);
				byte used = unpacker->length_lengths[length];
				DROP_BITS(used);
				length += 7;
			}

			// the distance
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
						long low = (char)unpacker->low_table[TABLE_INDEX(bits, k_low_table_bits)];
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
					offset = 1;          // slot 3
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
			length += k_shortest_match;
			if (unpacker->long_matches && length == k_long_match)
			{
				// Never here: lzx_init sets long_matches to false, and nothing else changes it.
				// The rest of the length: 8 bits behind a 0, 10 behind 10 (from 0x100 on), 12 behind 110 (from 0x500 on), 15 behind 111.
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
				length = value + k_long_match;
			}

			// the copy
			dword from = (position - offset) & window_mask;
			if (from + length > window_size)      // the source goes over the end of the window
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
		if (unpacker->translated_size != 0 && unpacker->frame < k_translated_frames)
			lzx_translate_calls(unpacker, unpacker->output, size);
	}
}

// Reads `count` code lengths. Each comes as a difference: the length of the same symbol in the block before (`old`), less the number that is
// read, modulo 17. Runs of zeros and of the same length are shortened; for the latter the difference counts from the old length at the first
// place of the run. All of that is written in a code of its own, whose 20 lengths come first with 4 bits each. False if the input ends too
// early.
// @retail 0x3cc9d0
bool __stdcall lzx_read_lengths(s_unpacker *unpacker, long count, const byte *old, byte *lengths)
{
	short nodes[47][2];
	short table[0x100];
	byte code_lengths[24];
	long i;
	for (i = 0; i < k_length_code_symbols; i++)
		code_lengths[i] = (byte)lzx_take_bits(unpacker, 4);
	if (unpacker->failed)
		return false;
	lzx_make_table(unpacker, k_length_code_symbols, code_lengths, k_length_table_bits, table, nodes[0]);
	for (i = 0; i < count; i++)
	{
		short symbol = table[TABLE_INDEX(unpacker->bits, k_length_table_bits)];
		FOLLOW_TREE(symbol, nodes, unpacker->bits, k_length_table_bits);
		lzx_drop_bits(unpacker, code_lengths[symbol]);
		if (unpacker->failed)
			return false;
		if (symbol == k_run_of_zeros)
		{
			long run = (byte)lzx_take_bits(unpacker, 4) + 4;
			if (i + run >= count)
				run = count - i;
			while (run-- > 0)
				lengths[i++] = 0;
			i--;
		}
		else if (symbol == k_long_run_of_zeros)
		{
			long run = (byte)lzx_take_bits(unpacker, 5) + 20;
			if (i + run >= count)
				run = count - i;
			while (run-- > 0)
				lengths[i++] = 0;
			i--;
		}
		else if (symbol == k_run_of_same)
		{
			long run = (byte)lzx_take_bits(unpacker, 1) + 4;
			if (i + run >= count)
				run = count - i;
			symbol = table[TABLE_INDEX(unpacker->bits, k_length_table_bits)];
			FOLLOW_TREE(symbol, nodes, unpacker->bits, k_length_table_bits);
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

// Reads the main code and the code of the lengths, and makes their tables. False if the input ends too early or the lengths fit no code.
// @retail 0x3ccbd0
bool __stdcall lzx_read_codes(s_unpacker *unpacker)
{
	if (!lzx_read_lengths(unpacker, k_literals, unpacker->old_main_lengths, unpacker->main_lengths))
		return false;
	if (!lzx_read_lengths(unpacker, unpacker->slots * 8, unpacker->old_main_lengths + k_literals, unpacker->main_lengths + k_literals))
		return false;
	if (!lzx_make_table(unpacker, unpacker->slots * 8 + k_literals, unpacker->main_lengths, k_main_table_bits, unpacker->main_table, unpacker->main_nodes[0]))
		return false;
	if (!lzx_read_lengths(unpacker, k_length_symbols, unpacker->old_length_lengths, unpacker->length_lengths))
		return false;
	if (!lzx_make_table(unpacker, k_length_symbols, unpacker->length_lengths, k_length_table_bits, unpacker->length_table, unpacker->length_nodes[0]))
		return false;
	return true;
}

// Reads the code for the low three bits of the distances: 8 lengths of 3 bits each. False as in lzx_read_codes.
// @retail 0x3ccc84
bool __stdcall lzx_read_low_code(s_unpacker *unpacker)
{
	for (long i = 0; i < 8; i++)
		unpacker->low_lengths[i] = (byte)lzx_take_bits(unpacker, 3);
	if (unpacker->failed)
		return false;
	return lzx_make_low_table(unpacker, unpacker->low_lengths, unpacker->low_table) ? true : false;
}

// Makes the table of a code from its lengths, 0 to 16 bits for each of the `count` symbols. The table takes `bits` bits; longer codes go on in
// a tree, whose nodes are pairs of numbers from `count` on. False if the lengths fit no code; without any symbol the table is all 0.
// @retail 0x3cccca
bool __stdcall lzx_make_table(s_unpacker *, dword count, const byte *lengths, byte bits, short *table, short *nodes)
{
	dword counts[17];             // of the codes of each length; later how many places one of them takes
	dword starts[18];             // the first code of each length, as if all had 16 bits; later, for codes that fit into the table, its place there
	dword i;
	for (i = 1; i <= k_most_code_bits; i++)
		counts[i] = 0;
	for (i = 0; i < count; i++)
		counts[lengths[i]]++;
	starts[1] = 0;
	for (i = 1; i <= k_most_code_bits; i++)
		starts[i + 1] = starts[i] + (counts[i] << (k_most_code_bits - i));
	if (starts[17] != k_all_codes)
	{
		if (starts[17] == 0)
		{
			memset(table, 0, (1 << bits) * 2);
			return true;
		}
		return false;
	}
	byte unused_bits = k_most_code_bits - bits;
	for (i = 1; i <= bits; i++)
	{
		starts[i] >>= unused_bits;
		counts[i] = 1 << (bits - i);
	}
	while (i <= k_most_code_bits)
	{
		counts[i] = 1 << (k_most_code_bits - i);
		i++;
	}
	i = starts[bits + 1] >> unused_bits;
	if (i != k_all_codes)         // always so, as in the original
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

// Makes the table of the small code for the low three bits from the lengths of its 8 symbols. A code has at most 7 bits, so there is no
// tree. False if the lengths fit no code; as in the original not if all are 0, and the table is all 0 then.
// @retail 0x3ccec2
bool __stdcall lzx_make_low_table(s_unpacker *, const byte *lengths, byte *table)
{
	word counts[17];
	word starts[18];
	word i;
	for (i = 1; i <= k_most_code_bits; i++)
		counts[i] = 0;
	for (i = 0; i < 8; i++)
		counts[lengths[i]]++;
	starts[1] = 0;
	for (i = 1; i <= k_most_code_bits; i++)
		starts[i + 1] = starts[i] + (counts[i] << (k_most_code_bits - i));
	if (starts[17] != 0)          // a word: k_all_codes, the sum of a complete code, is 0 here
		return false;
	for (i = 1; i <= k_low_table_bits; i++)
	{
		starts[i] >>= k_most_code_bits - k_low_table_bits;
		counts[i] = 1 << (k_low_table_bits - i);
	}
	for (i = k_low_table_bits + 1; i <= k_most_code_bits; i++)
		counts[i] = 1 << (k_most_code_bits - i);
	memset(table, 0, 1 << k_low_table_bits);
	for (byte symbol = 0; symbol < 8; symbol++)
	{
		byte length = lengths[symbol];
		if (length != 0)
		{
			word next = starts[length] + counts[length];
			if (next > 1 << k_low_table_bits)
				return false;
			for (word k = starts[length]; k < next; k++)
				table[k] = symbol;
			starts[length] = next;
		}
	}
	return true;
}
