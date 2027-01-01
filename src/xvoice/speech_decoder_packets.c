// Reads what surrounds the superframes in the stream: the head of a packet (decoder_begin_packet), and the bit that tells
// whether a superframe is speech or music (decoder_read_superframe_kind). The functions stream_... take the bits out of the packet.
// At setup decoder_read_mode_tree builds the tree from the code lengths in the format.
// @flags /O1 /Oi
#include "wmav_functions.h"

void *memset(void *, int, unsigned int);

// Restarts the music decoder, if there is one, and returns its error.
// @retail 0x33a75a
HRESULT decoder_restart_music(s_wmav_decoder *decoder)
{
	HRESULT result = k_wmav_ok;

	if (decoder->functions.restart)
	{
		result = decoder->functions.restart(decoder->music_decoder);
		if (result < 0)
			return result;
	}
	decoder->field_f64 = 0;
	decoder->field_f60 = 0;
	return result;
}

// Reads the head of a packet: its number, whether the line spectral frequencies of a superframe are coded together for all of its frames,
// how many superframes begin in the packet (a count with all bits set goes on in the next count), and how many bits at its start still
// belong to a superframe before. Then compares the number with the one that must come next (in_sequence).
// `bit` is the position in the packet and moves past the head. Returns k_wmav_need_data if the packet is too short; the
// decoder is then as before.
// @retail 0x33a788
HRESULT decoder_read_packet_header(s_wmav_decoder *decoder, byte *data, int *bit, int size)
{
	int position = *bit;
	int bits = size * 8;
	int number, joint_lsf, count, value, left_bits;

	if (decoder->packet_number_width + position > bits)
		return k_wmav_need_data;
	number = bits_get(data, position, decoder->packet_number_width);
	position += decoder->packet_number_width;
	if (decoder->joint_lsf_width + position > bits)
		return k_wmav_need_data;
	joint_lsf = bits_get(data, position, decoder->joint_lsf_width);
	position += decoder->joint_lsf_width;
	count = 0;
	do
	{
		if (decoder->superframe_count_width + position > bits)
			return k_wmav_need_data;
		value = bits_get(data, position, decoder->superframe_count_width);
		position += decoder->superframe_count_width;
		count += value;
	} while (value == (1 << decoder->superframe_count_width) - 1);
	if (decoder->left_bits_width + position > bits)
		return k_wmav_need_data;
	left_bits = bits_get(data, position, decoder->left_bits_width);
	position += decoder->left_bits_width;
	decoder->received_packet_number = (short)number;
	decoder->joint_lsf = joint_lsf;
	decoder->packet_superframes = count;
	decoder->left_bits = left_bits;
	*bit = position;
	if (decoder->state == k_decoder_new)
		decoder->packet_number = decoder->received_packet_number;
	else
	{
		decoder->packet_number++;
		if (decoder->packet_number >= 1 << decoder->packet_number_width)
			decoder->packet_number = 0;
	}
	decoder->in_sequence = decoder->packet_number == decoder->received_packet_number;
	return k_wmav_ok;
}

// Reports unread samples from the active speech or music buffer, returning a count of zero if neither is active.
// @retail 0x33a8d6
void decoder_waiting_samples(s_wmav_decoder *decoder, dword *count)
{
	*count = 0;
	if (decoder->music == 1)
	{
		if (decoder->sample_count > decoder->sample_read)
			*count = decoder->sample_count - decoder->sample_read;
	}
	else if (decoder->music == 0)
	{
		if (decoder->speech_count > 0)
			*count = decoder->speech_count - decoder->speech_read;
	}
}

// Takes over the time of the packet, if the caller gave one that is later than the decoder's: from here on samples are counted from it.
// @retail 0x33a914
void decoder_take_packet_time(s_wmav_decoder *decoder)
{
	if (decoder->has_packet_time)
	{
		decoder->time = decoder->packet_time;
		decoder->samples_since_time = 0;
	}
	decoder->time_pending = 0;
}

// Reads the code lengths of the modes from the format, and gives each mode a place in mode_tree, where the decoder looks its
// code up. The format has a number of three bits for each of the k_tree_modes modes: n stands for a code of 2 * (n + 1) bits.
// There is room for three modes with each of the k_mode_tree_depth lengths, and for four with the longest; places without a mode keep -1.
// Returns k_wmav_bad_format if more modes have the same length.
// @retail 0x33a94d
HRESULT decoder_read_mode_tree(s_wmav_decoder *decoder, s_wmav_format *format)
{
	short *tree = decoder->mode_tree;
	word counts[k_mode_tree_depth];
	word i, position;
	dword value;

	memset(tree, -1, sizeof(decoder->mode_tree));
	memset(counts, 0, sizeof(counts));
	for (i = 0, position = 0; i < k_tree_modes; i++)
	{
		value = bits_get((byte *)format->mode_tree, position, 3);
		position += 3;
		if (value < k_mode_tree_depth - 1)
		{
			if (counts[value] >= 3)
				return k_wmav_bad_format;
			tree[value * 3 + counts[value]] = i;
			counts[value]++;
		}
		else if (value == k_mode_tree_depth - 1)
		{
			if (counts[k_mode_tree_depth - 1] >= 4)
				return k_wmav_bad_format;
			tree[counts[k_mode_tree_depth - 1] + (k_mode_tree_depth - 1) * 3] = i;
			counts[k_mode_tree_depth - 1]++;
		}
		else
			return k_wmav_bad_format;
	}
	return k_wmav_ok;
}

// Takes bytes of the packet until more than 24 bits are ready or the packet is empty; `added` tells how many bits came in.
// Returns k_wmav_fail if the stream makes no sense: less than 0 bytes left, or more than 32 bits ready.
// @retail 0x33a9e9
HRESULT stream_fetch_bits(s_wmav_stream *stream, dword *added)
{
	*added = 0;
	while (stream->left > 0 && stream->bit_count <= 24)
	{
		byte value = *stream->read++;

		stream->left--;
		stream->bits = stream->bits << 8 | value;
		stream->bit_count += 8;
		*added += 8;
	}
	if (stream->left < 0 || stream->bit_count > 32)
		return k_wmav_fail;
	return k_wmav_ok;
}

// Moves the stream to a position in the packet, `used`, which counts bits. If it lies within a byte, the rest of that byte is
// made ready, and `used` moves on to the end of it. Returns k_wmav_fail for a position past the end of the packet.
// @retail 0x33aa44
HRESULT stream_skip_to(s_wmav_stream *stream, dword *used)
{
	dword bits;

	stream->read = stream->data + (*used >> 3);
	stream->left = stream->size - (*used >> 3);
	if (stream->left < 0)
		return k_wmav_fail;
	bits = *used & 7;
	if (bits == 0)
	{
		stream->bits = 0;
		stream->bit_count = 0;
	}
	else
	{
		stream->bits = *stream->read++;
		stream->bit_count = 8 - bits;
		stream->left--;
		*used += stream->bit_count;
	}
	if (stream->left < 0)
		return k_wmav_fail;
	return k_wmav_ok;
}

// Begins a packet: reads its head and joins its first bits to the ones left over from the packet before. If a packet is missing in between,
// the decoder is reset, and the bits of the superframe that cannot be completed are skipped. The caller has put the packet into
// decoder->stream. `used` counts the bits of the packet that are read or wait in the stream. Returns k_wmav_fail without `new_packet`, for
// a head that is cut off, or if more than 32 bits come together; else the result of stream_skip_to. As in the original a packet that is too
// short for its head still adds superframes, as many as began in the packet before, so from then on the decoder waits for superframes that
// do not exist.
// @retail 0x33b3e8
HRESULT decoder_begin_packet(s_wmav_decoder *decoder, byte *unused_data, dword unused_size, int new_packet, dword *used)
{
	HRESULT result;
	s_wmav_stream stream;
	dword count;

	if (new_packet == 0)
		goto fail;
	decoder->old_superframes = decoder->superframes;
	result = decoder_read_packet_header(decoder, decoder->stream.read, (int *)used, decoder->stream.left);
	decoder->superframes += decoder->packet_superframes;
	if (result != 0)
		goto fail;
	// 1. Is a packet missing? next_packet_lost would say so in advance, but nothing sets it
	decoder->was_reset = 0;
	decoder->after_loss = 0;
	if (decoder->next_packet_lost)
	{
		decoder->next_packet_lost = 0;
		decoder->in_sequence = 0;
	}
	if (decoder->in_sequence == 0)
	{
		speech_decoder_reset(decoder);
		decoder->was_reset = 1;
	}
	// 2. A fresh start: the end of a superframe that began before is of no use. It may fill this packet and go on (skip_bits)
	if (decoder->state == k_decoder_new)
	{
		if (decoder->was_reset == 0 && decoder->left_bits == 0 && decoder->received_packet_number == 0)
			decoder->after_loss = 0;
		else
			decoder->after_loss = 1;
		if (decoder->left_bits != 0)
		{
			decoder->skip_bits = decoder->left_bits;
			count = decoder->stream.size * 8 - *used;
			if (decoder->left_bits < count)
				count = decoder->left_bits;
			*used += count;
			decoder->skip_bits -= count;
			decoder->left_bits = 0;
		}
		if (decoder->was_reset)
		{
			decoder->packet_number = decoder->received_packet_number;
			decoder->superframes = decoder->packet_superframes;
		}
	}
	decoder->state = k_decoder_new_packet;
	decoder->begins_inside = 0;
	decoder->time_pending = 0;
	// 3. No bits to join. On a fresh start this can also follow a skip.
	if (decoder->left_bits == 0 && decoder->stream.bit_count == 0)
	{
		decoder->next_step = k_step_kind;
		decoder_take_packet_time(decoder);
		result = stream_skip_to(&decoder->stream, used);
		goto done;
	}
	// 4. The packet begins with a superframe, but bits of music are left over: the music decoder uses them up first, and the start of the
	// packet waits in next_bits
	if (decoder->music == 1 && decoder->left_bits == 0 && decoder->stream.bit_count != 0)
	{
		decoder->music_flush = 1;
		decoder->stream.is_last = 1;
		stream = decoder->stream;
		result = stream_skip_to(&stream, used);
		if (result != 0)
			goto done;
		decoder->stream.left = 0;
		decoder->next_bits = stream.bits;
		decoder->next_bit_count = stream.bit_count;
		decoder->stream.read = stream.read;
		goto done;
	}
	// 5. Join the bits up to the next byte to those left over. Speech comes here even with left_bits zero if bits remain.
	decoder->begins_inside = 1;
	decoder_take_packet_time(decoder);
	stream = decoder->stream;
	result = stream_skip_to(&stream, used);
	if (result != 0)
		goto done;
	if (stream.bit_count + decoder->stream.bit_count <= 32)
	{
		// As in the original both shifts of stream.bits are by 32 at a byte boundary. stream_skip_to
		// has set it to 0. The x86 shifts leave it at 0. C leaves the result undefined.
		decoder->stream.bits = decoder->stream.bits << stream.bit_count | stream.bits << (32 - stream.bit_count) >> (32 - stream.bit_count);
		decoder->stream.bit_count += stream.bit_count;
		decoder->stream.read = stream.read;
		decoder->stream.left = stream.left;
	}
	else
		goto fail;
	goto done;
fail:               // A missing packet, a bad header or too many bits to join gives the same error.
	result = k_wmav_fail;
done:               // All ways of joining or skipping the remaining bits return here.
	return result;
}

// Reads the bit that tells music (0) from speech (1), and chooses the next step. `stop` is 1 if the caller must not take
// another step: always when this does not return k_wmav_ok. Returns k_wmav_need_data at the end of the packet,
// k_wmav_nothing_left if no superframe begins in it anymore, k_wmav_fail if the stream makes no sense.
// @retail 0x33b5ba
HRESULT decoder_read_superframe_kind(s_wmav_decoder *decoder, int *stop)
{
	HRESULT result;
	dword added;
	short bit;

	*stop = 0;
	decoder->music_length = 0;
	if (decoder->superframes > 0)
	{

		if (decoder->stream.bit_count == 0)
		{
			result = stream_fetch_bits(&decoder->stream, &added);
			if (result != 0)
			{
				*stop = 1;
				return result;
			}
			if (added == 0)
			{
				*stop = 1;
				return k_wmav_need_data;
			}
			decoder->bits_used += added;
		}
		if (decoder->stream.bit_count > 0)
		{

			bit = (short)(decoder->stream.bits << (32 - decoder->stream.bit_count) >> 31);
			decoder->stream.bit_count--;
			if (decoder->first_kind_pending)
			{
				decoder->after_speech = bit;
				decoder->first_kind_pending = 0;
			}
			// music or speech, and whether music begins here
			if (bit == k_superframe_music)
			{
				decoder->next_step = k_step_music;
				if (decoder->music == 0)
				{
					decoder->state = k_decoder_music_begins;
					decoder->music_begins = 1;
					if (decoder->music_decoder)
						decoder_restart_music(decoder);
				}
				else
					decoder->music_begins = 0;
				decoder->music = 1;
			}
			else
			{
				decoder->next_step = k_step_speech;
				decoder->music = 0;
			}
			decoder->superframes--;
			*stop = 0;
			return k_wmav_ok;
		}
		*stop = 1;
		return k_wmav_fail;
	}
	// no superframe is left: the rest of the packet is not used
	decoder->stream.left = 0;
	decoder->stream.bit_count = 0;
	*stop = 1;
	return k_wmav_nothing_left;
}
