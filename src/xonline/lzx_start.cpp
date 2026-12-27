// Online library: the unpacker of downloaded packages: making, resetting and freeing one, and one block. A file of its own: its
// functions do not see those of lzx.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Sets the code lengths of all symbols, and those of the block before, to 0.
// @retail 0x3c984b
void __stdcall lzx_clear_lengths(s_unpacker *unpacker)
{
	memset(unpacker->main_lengths, 0, unpacker->slots * 8 + LITERALS);
	memset(unpacker->old_main_lengths, 0, unpacker->slots * 8 + LITERALS);
	memset(unpacker->length_lengths, 0, LENGTH_SYMBOLS);
	memset(unpacker->old_length_lengths, 0, LENGTH_SYMBOLS);
}

// Back to the state before the first block.
// @retail 0x3c98b8
void __stdcall lzx_reset_state(s_unpacker *unpacker)
{
	unpacker->last_offsets[0] = 1;
	unpacker->last_offsets[1] = 1;
	unpacker->last_offsets[2] = 1;
	unpacker->window_position = 0;
	unpacker->position = 0;
	unpacker->state = UNPACK_BLOCK_STARTS;
	unpacker->block_left = 0;
	unpacker->block_type = 0;
	unpacker->first_block = true;
	unpacker->translated_size = 0;
	unpacker->failed = false;
}

// Prepares the unpacker for new data that do not depend on the earlier ones.
// @retail 0x3c98fd
void c_client::lzx_reset(s_unpacker *unpacker)
{
	lzx_clear_lengths(unpacker);
	lzx_reset_state(unpacker);
	lzx_reset_translation(unpacker);
	unpacker->frame = 0;
}

// Gives the unpacker its window. The size of the window decides how many slots there are for distances.
// @retail 0x3c991f
bool c_client::lzx_init(byte *window, dword size, s_unpacker *unpacker)
{
	unpacker->window = window;
	unpacker->window_size = size;
	unpacker->window_mask = size - 1;
	unpacker->long_matches = false;
	unpacker->slots = 4;
	dword covered = 4;
	do
	{
		covered += 1 << g_lzx_distance_bits[unpacker->slots];
		unpacker->slots++;
	} while (covered < size);
	lzx_reset(unpacker);
	return true;
}

// Unpacks one block of a cabinet; false if the data are bad.
// @retail 0x3c997f
bool c_client::lzx_unpack(s_unpacker *unpacker, dword unpacked_size, const byte *data, dword packed_size, byte *out, dword *written)
{
	bool result = true;
	if (written != 0)
		*written = 0;
	unpacker->input = data;
	unpacker->input_end = data + packed_size + 4;
	unpacker->output = out;
	lzx_start_frame(unpacker);
	long size = lzx_unpack_blocks(unpacker, unpacked_size);
	if (size < 0)
		result = false;
	else
	{
		unpacker->position += size;
		if (written != 0)
			*written = size;
	}
	unpacker->frame++;
	return result;
}
