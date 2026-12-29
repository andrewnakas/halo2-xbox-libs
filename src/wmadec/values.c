// Reads the values of a block, which are whole numbers in codes. Begin with block_read_values. For streams with exponents and without
// noise channel_read_spectrum takes its place and multiplies the values by their weights at once. The compiler must see the body of
// channel_band_factor when it compiles that function, but not when it compiles channel_make_spectrum (spectrum.c).
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

extern const float g_exponents_down[];        // [n]: 10 ^ (-n / 16) * 2 ^ (n >> 2), for n from 0 to 71
#define k_lowest_exponent 71                  // steps below the largest one

// Reads the next value and the number of zeros in front of it into s_codec::level, `is_negative` and `run`. There are three forms: a code
// that stands for both and a bit for the sign, a code after which both follow in full, and the code for "only zeros from here on".
// `bits_counted` is not used. Returns k_decoder_no_data if the data has run out, where the call can be repeated, or another error of the
// reader of bits.
// @retail 0x38f46b
long __stdcall channel_read_pair(s_decoder *decoder, s_channel *channel, dword *bits_counted)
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
			// from the top: the level (level_bits), the run (frame_bits), and a bit for the sign, 1 = positive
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
			// a value of 0 at the very end, and a run up to there. The other two end the loops of channel_read_spectrum
			codec->level = 0;
			codec->last_index = -1;
			codec->band_end = -1;
			codec->run = channel->value_count - codec->value_position - 1;
		}
		else
		{
			result = bits_skip(&decoder->bits, 1);        // the sign, which is the highest bit of `rest`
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

// Reads the values of a channel from s_codec::value_position to before `end`. The zeros between them are not written, so the memory must
// have been cleared. Returns k_decoder_no_data if the data has run out, where the next call goes on at the same place, k_decoder_bad_data
// if the zeros reach the end, or another error of channel_read_pair.
// @retail 0x38f5c2
long __stdcall channel_read_values_to(s_decoder *decoder, s_channel *channel, long unused, long end, dword *bits_counted)
{
	short *values = channel->values;
	s_codec *codec = decoder->codec;
	short *position = &codec->value_position;
	long result = 0;

	while (*position < end)
	{
		result = channel_read_pair(decoder, channel, bits_counted);
		if (result < 0)
			break;
		codec->level = ((word)codec->level ^ (word)codec->is_negative) - (word)codec->is_negative;     // gives it its sign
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

// Reads the values of a channel, if it is coded. The results are those of channel_read_values_to.
// @retail 0x390118
long __stdcall channel_read_values(s_decoder *decoder, s_channel *channel, dword *bits_counted)
{
	long result = 0;

	if (channel->is_coded)
		result = channel_read_values_to(decoder, channel, 0, channel->value_count, bits_counted);
	return result;
}

// Reads the values of all channels. If the data runs out the next call goes on at the same place. The results are those of
// channel_read_values_to.
// @retail 0x390138
long __stdcall block_read_values(s_decoder *decoder, s_channel *channels, dword *bits_counted)
{
	s_codec *codec = decoder->codec;
	long result = 0;

	while (decoder->channel < codec->channel_count)
	{
		result = channel_read_values(decoder, &channels[decoder->channel], bits_counted);
		if (result < 0)
			break;
		if (codec->version == 1)                         // there the values of each channel end with a whole byte
		{
			*bits_counted += decoder->bits.bits_left & 7;
			decoder->bits.bits_left -= decoder->bits.bits_left & 7;
		}
		decoder->codec->value_position = 0;
		decoder->channel++;
	}
	return result;
}

// Returns the factor for the values of a band: the gain of the block times the band's weight divided by the largest weight. An exponent
// more than 71 steps below the largest one counts as 71 steps.
// @retail 0x38c146
float __stdcall channel_band_factor(s_codec *codec, s_channel *channel, long band)
{
	long n = channel->largest_exponent - channel->exponents[band];

	if (n >= k_lowest_exponent + 1)
		n = k_lowest_exponent;
	return g_exponents_down[n] / (1 << (n >> 2)) * codec->gain_factor;
}

// Reads the values of a channel straight into its spectrum, each one times the factor of its band. The exponents, and with them the
// bands, may come from an earlier block of another size. The lines from first_line to before last_line must be 0 already; the others
// are cleared here. Returns k_decoder_no_data if the data has run out, where the next call goes on at the same place, k_decoder_bad_data
// if there are no exponents yet or if the block has no size, or another error of channel_read_pair.
// @retail 0x38c180
long __stdcall channel_read_spectrum(s_codec *codec, s_decoder *decoder, s_channel *channel, dword *bits_counted)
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
	GET_LOG(n, codec->frame_samples / codec->exponents_size);        // the same number again: without it the compiler gives other code
	bands = codec->band_counts[n];
	i = 0;                                           // the band
	codec->level = 0;
	codec->last_index = channel->value_count - 1;
	*band_end = -1;
	while ((*position * ratio) >> 12 >= edges[i + 1])
		i++;
	result = codec->read_pair(decoder, channel, bits_counted);
	if (result < 0)
		goto done;
	*position += (short)codec->run + 1;
	while (*position < codec->last_index && i < bands)
	{
		while ((*position * ratio) >> 12 >= edges[i + 1])
			i++;
		if (i >= bands)
			break;
		if (*position == *band_end)                      // still a value of the band before, so with the old weight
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
		// the values up to there have the same weight; the next one is read in advance
		for (;;)
		{
			spectrum[*position] = codec->is_negative ? -value : value;
			result = codec->read_pair(decoder, channel, bits_counted);
			if (result < 0)
				goto done;
			*position += (short)codec->run + 1;
			if (*position >= *band_end)
				break;
			value = (float)codec->level * weight;
		}
		i++;
	}
	// the value at the very end is left over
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
