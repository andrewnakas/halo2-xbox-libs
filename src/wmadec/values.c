// The values of a block: begin with block_read_values, or with channel_read_spectrum for streams without noise. That one must
// see channel_band_factor, and channel_make_spectrum (spectrum.c) must not.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

extern const float g_exponents_down[];        // 10 ^ (-n / 16), times a power of two

// Reads the next value and the zeros in front of it into `run`, `level` and `is_negative`: a code from the tree, a code and
// both numbers in full, or the code for "only zeros from here on". `size` is not used. k_decoder_no_data if the data has run out;
// the call can be repeated.
// @retail 0x38f46b
long __stdcall channel_read_pair(s_decoder *decoder, s_channel *channel, dword *size)
{
	s_codec *codec = decoder->codec;
	long result = 0;
	dword rest = 0, code = 0, value;
	word n;

	switch (decoder->pair_state)
	{
	case k_pair_code:
		result = tree_read_code(channel->codes, &decoder->bits, &value, &code, &rest);
		if (result < 0)
			break;
		result = bits_skip(&decoder->bits, value);
		if (result < 0)
			break;
		if (code == k_code_in_full)
		{
	case k_pair_in_full:
			decoder->pair_state = k_pair_in_full;
			// from the top: the level, the run (frame_bits) and the sign
			n = (word)codec->frame_bits + (word)codec->level_bits + 1;
			result = bits_need(&decoder->bits, n);
			if (result < 0)
				break;
			result = bits_read(&decoder->bits, n, &value);
			if (result < 0)
				break;
			n = (word)decoder->codec->frame_bits + 1;
			codec->level = (short)(value >> n);
			codec->is_negative = (value & 1) - 1;
			codec->run = ((short)(0xffffffff >> (32 - n)) >> 1) & ((short)value >> 1) & 0x7fffffff;
			decoder->pair_state = k_pair_code;
		}
		else if (code == k_code_end)
		{
			// a value of 0 at the very end, and a run up to there
			codec->level = 0;
			codec->last_index = -1;
			codec->band_end = -1;
			codec->run = channel->value_count - codec->value_position - 1;
		}
		else
		{
			result = bits_skip(&decoder->bits, 1);
			if (result < 0)
				break;
			codec->run = channel->runs[code - k_code_pairs] & 0x7fffffff;
			codec->level = channel->levels[code - k_code_pairs];
			codec->is_negative = (rest >> 31) - 1;
		}
		break;
	}
	return result;
}

// Reads the values of a channel up to number `end`. If the data runs out it goes on at the same place next time.
// k_decoder_bad_data if the zeros reach over the end, else the errors of channel_read_pair.
// @retail 0x38f5c2
long __stdcall channel_read_values_to(s_decoder *decoder, s_channel *channel, long unused, long end, dword *size)
{
	short *values = channel->values;
	s_codec *codec = decoder->codec;
	short *position = &codec->value_position;
	long result = 0;

	while (*position < end)
	{
		result = channel_read_pair(decoder, channel, size);
		if (result < 0)
			break;
		codec->level = ((word)codec->level ^ (word)codec->is_negative) - (word)codec->is_negative;
		if (*position + codec->run >= end)
		{
			result = k_decoder_bad_data;
			break;
		}
		*position += (short)codec->run;
		values[*position] = codec->level;
		(*position)++;
		decoder->pair_state = k_pair_code;
	}
	return result;
}

// Reads the values of a channel, if it has any. Errors as in channel_read_values_to.
// @retail 0x390118
long __stdcall channel_read_values(s_decoder *decoder, s_channel *channel, dword *size)
{
	long result = 0;

	if (channel->is_coded)
		result = channel_read_values_to(decoder, channel, 0, channel->value_count, size);
	return result;
}

// Reads the values of all channels. If the data runs out it goes on at the same place next time. Errors as in
// channel_read_values_to.
// @retail 0x390138
long __stdcall block_read_values(s_decoder *decoder, s_channel *channels, dword *size)
{
	s_codec *codec = decoder->codec;
	long result = 0;

	while (decoder->channel < codec->channel_count)
	{
		result = channel_read_values(decoder, &channels[decoder->channel], size);
		if (result < 0)
			break;
		if (codec->version == 1)                         // there the values of each channel end with a whole byte
		{
			*size += decoder->bits.bits_left & 7;
			decoder->bits.bits_left -= decoder->bits.bits_left & 7;
		}
		decoder->codec->value_position = 0;
		decoder->channel++;
	}
	return result;
}

// Returns the factor for the values of a band: the gain times the band's exponent against the largest one, but no less than 71
// steps below it.
// @retail 0x38c146
float __stdcall channel_band_factor(s_codec *codec, s_channel *channel, long band)
{
	long n = channel->largest_exponent - channel->exponents[band];

	if (n >= 72)
		n = 71;
	return g_exponents_down[n] / (1 << (n >> 2)) * codec->gain_factor;
}

// Reads the values of a channel straight into its spectrum, each one times the factor of its band. The lines without values
// must be 0 already. If the data runs out it goes on at the same place next time. k_decoder_bad_data if there are no exponents
// yet or if the block has no size; other errors come from channel_read_pair.
// @retail 0x38c180
long __stdcall channel_read_spectrum(s_codec *codec, s_decoder *decoder, s_channel *channel, dword *size)
{
	long result;
	float *spectrum = channel->spectrum;
	short *position = &codec->value_position;
	long *band_end = &codec->band_end;
	long *edges;
	long ratio, shift, bands, n, i, k;
	float weight, value;

	if (codec->exponents_size <= 0)
	{
		result = k_decoder_bad_data;
		goto done;
	}
	if (codec->this_frame.sizes[codec->block_index] <= 0)
	{
		result = k_decoder_bad_data;
		goto done;
	}
	// lines of this block times `ratio` / 4096 are lines of the block that the exponents came with
	ratio = (codec->exponents_size << 12) / codec->this_frame.sizes[codec->block_index];
	GET_LOG(shift, ratio);
	GET_LOG(n, codec->frame_samples / codec->exponents_size);
	edges = codec->all_band_edges + k_band_edges * n;
	GET_LOG(n, codec->frame_samples / codec->exponents_size);
	bands = codec->band_counts[n];
	i = 0;
	codec->level = 0;
	codec->last_index = channel->value_count - 1;
	*band_end = -1;
	while ((*position * ratio) >> 12 >= edges[i + 1])
		i++;
	result = codec->read_pair(decoder, channel, size);
	if (result < 0)
		goto done;
	*position += (short)codec->run + 1;
	while (*position < codec->last_index && i < bands)
	{
		while ((*position * ratio) >> 12 >= edges[i + 1])
			i++;
		if (i >= bands)
			break;
		if (*position == *band_end)                      // still a value of the band before
		{
			value = (float)codec->level * weight;
			weight = channel_band_factor(codec, channel, i);
		}
		else
		{
			weight = channel_band_factor(codec, channel, i);
			value = (float)((double)codec->level * weight);
		}
		// the end of the band, in lines of this block
		if (shift > 12)
			*band_end = (edges[i + 1] + (1 << (shift - 13))) >> (shift - 12);
		else
			*band_end = edges[i + 1] << (12 - shift);
		(*band_end)--;
		if (*band_end > codec->last_index)
			*band_end = codec->last_index;
		for (;;)
		{
			spectrum[*position] = codec->is_negative ? -value : value;
			result = codec->read_pair(decoder, channel, size);
			if (result < 0)
				goto done;
			*position += (short)codec->run + 1;
			if (*position >= *band_end)
				break;
			value = (float)codec->level * weight;
		}
		i++;
	}
	if (*position == codec->last_index)
	{
		if (*position >= *band_end)
		{
			while (i - 1 < bands && (*position * ratio) >> 12 >= edges[i])
				i++;
			i--;
			if (i <= bands)
				weight = channel_band_factor(codec, channel, i);
		}
		value = (float)codec->level * weight;
		spectrum[*position] = codec->is_negative ? -value : value;
	}
	n = codec->first_line;
	for (k = 0; k < n; k++)
		((long *)spectrum)[k] = 0;
	memset(spectrum + codec->last_line, 0, (codec->block_samples - codec->last_line) * sizeof(float));
done:
	return result;
}
