// Online library: the unpacker of downloaded packages from the outside: lzx_init sets one up, lzx_reset makes it ready for a new folder of
// a cabinet, lzx_unpack unpacks one block. The work is done in lzx.cpp. A file of its own: the functions here must not see those of
// lzx.cpp, else the compiler makes other code.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Sets the code lengths of the main code and of the code of the lengths, and those of the block before, to 0. The small code for the low bits
// is read again with each block that has one.
// @retail 0x3c984b
void __stdcall lzx_clear_lengths(s_unpacker *unpacker)
{
	memset(unpacker->main_lengths, 0, unpacker->slots * k_slot_symbols + k_literals);
	memset(unpacker->old_main_lengths, 0, unpacker->slots * k_slot_symbols + k_literals);
	memset(unpacker->length_lengths, 0, k_length_symbols);
	memset(unpacker->old_length_lengths, 0, k_length_symbols);
}

// Resets the LZX window position, recent match distances, block state and error flag for the first block.
// @retail 0x3c98b8
void __stdcall lzx_reset_state(s_unpacker *unpacker)
{
	unpacker->last_offsets[0] = 1;
	unpacker->last_offsets[1] = 1;
	unpacker->last_offsets[2] = 1;
	unpacker->window_position = 0;
	unpacker->position = 0;
	unpacker->state = k_unpack_block_starts;
	unpacker->block_left = 0;
	unpacker->block_type = 0;
	unpacker->first_block = true;
	unpacker->translated_size = 0;
	unpacker->failed = false;
}

// Prepares the unpacker for new data that do not depend on the earlier ones, such as the next folder of a cabinet.
// @retail 0x3c98fd
void c_client::lzx_reset(s_unpacker *unpacker)
{
	lzx_clear_lengths(unpacker);
	lzx_reset_state(unpacker);
	lzx_reset_translation(unpacker);
	unpacker->frame = 0;
}

// Gives the unpacker its window, memory of the caller; `size` is a power of two. The size of the window decides how many slots there are for
// distances. Always returns true.
// @retail 0x3c991f
bool c_client::lzx_init(byte *window, dword size, s_unpacker *unpacker)
{
	unpacker->window = window;
	unpacker->window_size = size;
	unpacker->window_mask = size - 1;
	unpacker->long_matches = false;
	unpacker->slots = 4;
	dword covered = 4;                // distances that the slots so far can give
	do
	{
		covered += 1 << g_lzx_distance_bits[unpacker->slots];
		unpacker->slots++;
	} while (covered < size);
	lzx_reset(unpacker);
	return true;
}

// Unpacks one cabinet block to `out`. The `unpacked_size` bytes have to fit between the place that the window has reached and its end:
// a block never goes on at the start of the window. Returns true if lzx_unpack_blocks reports success and false if it detects bad data.
// It does not detect every error. The caller may pass 0 for `written`. Otherwise *written receives the number of bytes unpacked
// on success or 0 on failure. Either result counts as one frame.
// At least four bytes after the packed data must be readable. The unpacker reads ahead, but only damaged data can use those bytes.
// @retail 0x3c997f
bool c_client::lzx_unpack(s_unpacker *unpacker, dword unpacked_size, const byte *data, dword packed_size, byte *out, dword *written)
{
	bool result = true;
	if (written != 0)
		*written = 0;
	unpacker->input = data;
	unpacker->input_end = data + packed_size + 4;      // the bit buffer reads ahead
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
