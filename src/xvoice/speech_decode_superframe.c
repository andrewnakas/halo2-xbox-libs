// Collects the bits of a superframe of speech and decodes it: begin with decoder_collect_superframe and decoder_synthesize. A superframe may
// go on in the next packet, so it is measured first.
// @flags /O1 /Oi
#include "wmav_lib.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))

void decoder_blend_music_into_speech(s_wmav_decoder *decoder);
void decoder_prime_speech(s_wmav_decoder *decoder);
HRESULT decoder_decode_frame(s_wmav_decoder *decoder);
HRESULT bits_get_tree_code(const word *tree, short depth, short *out, const byte *data, int *position, int size);
short decoder_mode_bits(s_wmav_decoder *decoder, int mode);
HRESULT decoder_read_lsf(s_wmav_decoder *decoder);
HRESULT decoder_copy_speech(s_wmav_decoder *decoder, short *buffer, dword size, dword *used);

extern const short g_padding_lengths[16];     // bits of the padding
extern const word g_mode_code_tree[];

// Steps over the mode and the bits of a frame without decoding it. k_wmav_need_data if they are not all there, k_wmav_fail for an
// unknown mode.
// @retail 0x3467f5
HRESULT decoder_measure_frame(s_wmav_decoder *decoder, const byte *data, int *position, int size, dword samples_per_second)
{
	short code;
	short bits;

	if (bits_get_tree_code(g_mode_code_tree, 8, &code, data, position, size) == k_wmav_need_data)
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

// Finds without decoding where a superframe ends (`end`), where its padding begins (`frames_end`), and how many samples it has; positions
// count bits. k_wmav_need_data if it is not all there (`end` is then `size`), k_wmav_fail if it wants too many samples or has an unknown
// mode.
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
	// 1. The bit for a short superframe, and its count of samples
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
	// 2. Line spectral frequencies, once for all frames or for each of them, and the frames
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
	// 3. The padding: a bit, and then 4 bits for its length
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
		if (size < *end)
			return k_wmav_need_data;
		return k_wmav_ok;
	}
	else
	{
		*end = size;
		return k_wmav_need_data;
	}
}

// Decodes the superframe that was collected; the speech stays in the output buffer. k_wmav_fail if there is none or its bits make
// no sense, k_wmav_no_memory if the speech before has not been taken yet.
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
	// its head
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
	// its frames; a short one is decoded in full, then only the first samples count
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
	// the end of the output moves in front of it, for the next superframe
	total = decoder->superframe_frames * decoder->frame_samples;
	past = decoder->output - (decoder->history_samples + decoder->order);
	for (i = 0; i < decoder->history_samples + decoder->order; i++)
		past[i] = past[total + i];
	decoder->superframe_position = decoder->superframe_bits;
	return k_wmav_ok;
}

// Takes bits from the packet until a superframe is complete and moves the position behind it. Takes as many as superframe_data has room
// for, then looks where the superframe ends. k_wmav_need_data if the packet ends first (its bits are kept), k_wmav_fail if they make no
// sense.
// @retail 0x347598
HRESULT decoder_collect_superframe(s_wmav_decoder *decoder, const byte *data, dword *position, int size, dword *samples)
{
	int count = size - *position;
	int start = decoder->superframe_bits;
	HRESULT result;
	dword end, frames_end;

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
		*position = size;
		return k_wmav_need_data;
	}
	return k_wmav_fail;
}

// Decodes the superframe that is ready, unless earlier speech is still waiting, and hands samples out; `size` and `written`
// count bytes. k_wmav_fail for a null pointer or if the superframe makes no sense.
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

// Hands decoded speech out, at most `samples` samples; `written` counts bytes. The result of decoder_synthesize.
// @retail 0x3476cb
HRESULT decoder_take_speech(s_wmav_decoder *decoder, dword samples, short *out, dword *written)
{
	return decoder_synthesize(decoder, out, decoder->sample_bytes * samples, written);
}

// Hands out the decoded speech as 16-bit samples, as many as fit, behind what the buffer has already; `size` and `used` count
// bytes. What does not fit waits for the next call. k_wmav_fail for a null pointer.
// @retail 0x345e2c
HRESULT decoder_copy_speech(s_wmav_decoder *decoder, byte *buffer, dword size, int *used)
{
	int left, count, position;
	short *to;
	int i;

	if (decoder == 0 || buffer == 0 || used == 0)
		return k_wmav_fail;
	left = decoder->speech_count - decoder->speech_read;
	count = MIN(left, (int)(size / decoder->sample_bytes));
	to = (short *)(buffer + *used);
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
