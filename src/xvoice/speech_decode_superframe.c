// Collects the bits of a superframe of speech and turns them into samples: begin with decoder_collect_superframe and
// decoder_synthesize. A superframe may go on in the next packet, so the decoder first measures it, without decoding, and
// waits until all of it is there.
// @flags /O1 /Oi
#include "wmav_functions.h"

HRESULT decoder_copy_speech(s_wmav_decoder *decoder, short *buffer, dword size, dword *used);

extern const short g_padding_lengths[16];     // bits of the padding
extern const word g_mode_code_tree[];

// Reads the mode of a frame and steps over the bits that its excitation has in that mode; the caller steps over its line
// spectral frequencies. Returns k_wmav_need_data if the bits are not all there, k_wmav_fail for an unknown mode. Nothing
// reads samples_per_second.
// @retail 0x3467f5
HRESULT decoder_measure_frame(s_wmav_decoder *decoder, const byte *data, int *position, int size, dword samples_per_second)
{
	short code;
	short bits;

	if (bits_get_tree_code(g_mode_code_tree, k_mode_tree_depth, &code, data, position, size) == k_wmav_need_data)
		return k_wmav_need_data;
	bits = decoder_mode_bits(decoder, decoder->mode_tree[code]);
	if (bits < 0)
		return k_wmav_fail;
	if (size >= *position + bits)
	{
		*position += bits;
		return k_wmav_ok;
	}
	return k_wmav_need_data;
}

// Finds where a superframe ends (`end`), where its padding begins (`frames_end`) and how many samples it has, without
// decoding it; positions count bits. Returns k_wmav_need_data if it is not all there (`end` is then `size`), k_wmav_fail if
// it claims more samples than a superframe has, or for an unknown mode.
// @retail 0x3472ea
HRESULT decoder_measure_superframe(s_wmav_decoder *decoder, const byte *data, int position, int size, int *end, int *frames_end, dword *samples)
{
	dword rate;
	int padding_end;
	short frames, i, has_padding, code;
	HRESULT result;

	*end = position;
	*samples = decoder->superframe_frames * decoder->frame_samples;
	(*end)++;
	if (size < *end)
	{
		*end = size;
		return k_wmav_need_data;
	}
	// 1. A bit that tells whether the superframe is short, and then its count of samples
	if (bits_get(data, *end - 1, 1))
	{
		*end += k_short_samples_width;
		if (size < *end)
		{
			*end = size;
			return k_wmav_need_data;
		}
		*samples = bits_get(data, *end - k_short_samples_width, k_short_samples_width);
		if (*samples > (dword)(decoder->superframe_frames * decoder->frame_samples))
			return k_wmav_fail;
	}
	// 2. The line spectral frequencies, once for all frames or before each of them, and the frames
	frames = decoder->superframe_frames;
	if (decoder->joint_lsf)
		*end += decoder->joint_lsf_bits;
	rate = decoder->samples_per_second;
	if (size < *end)
	{
		*end = size;
		return k_wmav_need_data;
	}
	for (i = 0; i < frames; i++)
	{
		if (decoder->joint_lsf == 0)
			*end += decoder->single_lsf_bits;
		result = decoder_measure_frame(decoder, data, end, size, rate);
		if (result)
		{
			*end = size;
			return result;
		}
	}
	// 3. The padding: a bit that tells whether there is any, then 4 bits that choose its length, then the padding itself
	*frames_end = *end;
	if (size >= *end + 1)
	{
		has_padding = (short)bits_get(data, *end, 1);
		(*end)++;
		if (has_padding)
		{
			if (size < *end + 4)
			{
				*end = size;
				return k_wmav_need_data;
			}
			code = (short)bits_get(data, *end, 4);
			*end += 4;
			padding_end = g_padding_lengths[code] + *end;
			if (size < padding_end)
			{
				*end = size;
				return k_wmav_need_data;
			}
			*end = padding_end;
		}
		if (size < *end)            // never: the tests before have looked at each step. As in the original
			return k_wmav_need_data;
		return k_wmav_ok;
	}
	else
	{
		*end = size;
		return k_wmav_need_data;
	}
}

// Decodes the collected superframe; the speech stays in the output buffer until decoder_copy_speech takes it. Returns k_wmav_fail if none is
// ready or its bits make no sense, k_wmav_no_memory if earlier speech is still waiting there. As in the original a frame that fails is
// counted in speech_count too: the next call of decoder_synthesize hands out the frames before it and, as if it were decoded, what the
// buffer still holds in its place, mostly the superframe before.
// @retail 0x34743d
HRESULT decoder_decode_superframe(s_wmav_decoder *decoder)
{
	const byte *data = decoder->superframe_data;
	dword samples, is_short;
	int was_speech, total;
	float *past;
	short i;
	HRESULT result;

	if (decoder->superframe_ready != 1)
		return k_wmav_fail;
	if (decoder->speech_count != 0)
		return k_wmav_no_memory;
	// 1. The count of samples of a short superframe, and the line spectral frequencies if all frames share them
	samples = decoder->superframe_frames * decoder->frame_samples;
	is_short = bits_get(data, decoder->superframe_position, 1);
	decoder->superframe_position++;
	if (is_short)
	{
		samples = bits_get(data, decoder->superframe_position, k_short_samples_width);
		decoder->superframe_position += k_short_samples_width;
	}
	if (decoder->joint_lsf)
	{
		if (decoder_read_lsf(decoder))
			return k_wmav_fail;
	}
	if (decoder->after_speech == 0)
		decoder_prime_speech(decoder);
	// 2. The frames. A short superframe is decoded in full too, then only its first samples count
	was_speech = decoder->after_speech;
	decoder->frame = 0;
	while (decoder->frame < decoder->superframe_frames)
	{
		result = decoder_decode_frame(decoder);
		decoder->speech_count += decoder->frame_samples;
		if (result)
			return k_wmav_fail;
	}
	if (samples < (dword)(decoder->superframe_frames * decoder->frame_samples))
		decoder->speech_count += samples - decoder->superframe_frames * decoder->frame_samples;
	if (was_speech == 0)
		decoder_blend_music_into_speech(decoder);
	// 3. The end of the output moves in front of its start, where the filters look for the past of the next superframe
	total = decoder->superframe_frames * decoder->frame_samples;
	past = decoder->output - (decoder->history_samples + decoder->order);
	for (i = 0; i < decoder->history_samples + decoder->order; i++)
		past[i] = past[total + i];
	decoder->superframe_position = decoder->superframe_bits;
	return k_wmav_ok;
}

// Takes bits from the packet until superframe_data holds a whole superframe. It takes as many as there is room for, then measures where the
// superframe ends. `position` and `packet_bits` count bits of the packet, `samples` tells how many samples the superframe will give. On
// success `position` is past the superframe with its padding, while superframe_bits ends before the padding. Returns k_wmav_need_data if the
// bits do not make a whole superframe yet: they are kept for the next packet, and `samples` is 0. As in the original a packet that does not
// complete a superframe counts as read to its end, even if superframe_data had no room for all of its bits. Returns k_wmav_fail if the bits
// make no sense.
// @retail 0x347598
HRESULT decoder_collect_superframe(s_wmav_decoder *decoder, const byte *data, dword *position, int packet_bits, dword *samples)
{
	int count = packet_bits - *position;
	int start = decoder->superframe_bits;
	HRESULT result;
	int end, frames_end;

	if (count >= (int)(decoder->superframe_size * 8 - start))
		count = decoder->superframe_size * 8 - start;
	bits_move(data, *position, decoder->superframe_data, decoder->superframe_bits, count);
	decoder->superframe_bits += count;
	result = decoder_measure_superframe(decoder, decoder->superframe_data, 0, decoder->superframe_bits, &end, &frames_end, samples);
	decoder->superframe_ready = 0;
	if (result == k_wmav_ok)
	{
		*position += end - start;
		decoder->superframe_bits = frames_end;
		decoder->superframe_ready = 1;
		return k_wmav_ok;
	}
	if (result == k_wmav_need_data)
	{
		*samples = 0;
		*position = packet_bits;
		return k_wmav_need_data;
	}
	return k_wmav_fail;
}

// Decodes the superframe that is ready, unless earlier speech is still waiting, and copies samples to `out`; `size` and `written`
// count bytes. With neither of them it succeeds with 0 bytes. Returns k_wmav_fail for a null pointer or if the superframe
// makes no sense. As in the original superframe_ready stays set: a call after the last sample was taken, before the next
// superframe is collected, tries to decode the old one again and returns k_wmav_fail, because none of its bits are left.
// @retail 0x34764d
HRESULT decoder_synthesize(s_wmav_decoder *decoder, short *out, dword size, dword *written)
{
	if (decoder == 0 || out == 0 || written == 0)
		return k_wmav_fail;
	*written = 0;
	if (decoder->speech_count == 0)
	{
		if (decoder->superframe_ready == 1)
		{
			decoder->superframe_position = 0;
			if (decoder_decode_superframe(decoder) != k_wmav_ok)
				return k_wmav_fail;
			decoder->superframe_bits -= decoder->superframe_position;
		}
	}
	if (decoder->speech_count > 0)
	{
		if (decoder_copy_speech(decoder, out, size, written) == k_wmav_fail)
			return k_wmav_fail;
	}
	return k_wmav_ok;
}

// Copies at most `samples` samples of speech to `out`; `bytes_written` gets their size. Returns the result of decoder_synthesize.
// @retail 0x3476cb
HRESULT decoder_take_speech(s_wmav_decoder *decoder, dword samples, short *out, dword *bytes_written)
{
	return decoder_synthesize(decoder, out, decoder->sample_bytes * samples, bytes_written);
}

// Copies decoded speech to the buffer as 16-bit samples, cut off at their limits, and moves `used` on by the bytes it wrote.
// It writes after the first `*used` bytes, and `size` is the room from there on. What does not fit waits for the next call.
// Returns k_wmav_fail for a null pointer.
// @retail 0x345e2c
HRESULT decoder_copy_speech(s_wmav_decoder *decoder, short *buffer, dword size, dword *used)
{
	int left, count, position;
	short *to;
	int i;

	if (decoder == 0 || buffer == 0 || used == 0)
		return k_wmav_fail;
	left = decoder->speech_count - decoder->speech_read;
	count = MIN(left, (int)(size / decoder->sample_bytes));
	to = (short *)((byte *)buffer + *used);
	position = decoder->speech_read;
	for (i = 0; i < (short)count; i++)
	{
		if (decoder->output[position + i] > 32767.0f)
			to[i] = 32767;
		else if (decoder->output[position + i] < -32768.0f)
			to[i] = -32768;
		else
			to[i] = (short)decoder->output[position + i];
	}
	*used += decoder->sample_bytes * count;
	decoder->speech_read += count;
	if (decoder->speech_count == decoder->speech_read)
	{
		decoder->speech_read = 0;
		decoder->speech_count = 0;
	}
	return k_wmav_ok;
}
