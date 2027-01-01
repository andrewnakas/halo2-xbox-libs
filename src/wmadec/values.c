// Reads the values of a block, which are whole numbers in codes. Begin with block_read_values. For streams with exponents and without
// noise channel_read_spectrum takes its place and multiplies the values by their weights at once. The compiler must see the body of
// channel_band_factor when it compiles that function, but not when it compiles channel_make_spectrum (spectrum.c).
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

#define k_lowest_exponent 71                  // steps below the largest one
#define k_ratio_bits      12                  // of the fraction, in the ratio of two block sizes

// Reads the next value and the number of zeros in front of it into s_codec::level, `is_negative` and `run`. There are three forms: a code
// that stands for both and a bit for the sign, a code after which both follow in full, and the code for "only zeros from here on". That one
// gives a value of 0 and a run up to the last place, leaves `is_negative` as it was, and ends the loops of channel_read_spectrum.
// `bits_counted` is not used.
// Returns k_decoder_no_data if the data has run out, where the call can be repeated, or another error of the reader of bits; any number
// that is not negative is success. As in the original a repeated call reads on at the wrong bit if the data has run out between a code
// and its sign, which can happen only in streams without superframe headers (bits_peek_some).
// @retail 0x38f46b
long __stdcall channel_read_pair(s_decoder *decoder, s_channel *channel, dword *bits_counted)
{
	s_codec *codec = decoder->codec;
	long result = 0;
	dword rest = 0, code = 0;
	dword value;                                  // the length of the code, later the level, the run and the sign in full
	word pair_bits, run_and_sign_bits;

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
			pair_bits = (word)codec->frame_bits + (word)codec->level_bits + 1;
			result = bits_need(&decoder->bits, pair_bits);
			if (result < 0)
				break;
			result = bits_read(&decoder->bits, pair_bits, &value);
			if (result < 0)
				break;
			run_and_sign_bits = (word)decoder->codec->frame_bits + 1;
			codec->level = (short)(value >> run_and_sign_bits);
			codec->is_negative = (value & 1) - 1;
			codec->run = ((short)(0xffffffff >> (32 - run_and_sign_bits)) >> 1) & ((short)value >> 1) & 0x7fffffff;
			decoder->pair_state = k_pair_code;
		}
		else if (code == k_code_end)
		{
			codec->level = 0;
			codec->last_index = -1;                      // these two are for channel_read_spectrum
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
// have been cleared. Returns k_decoder_no_data if the data has run out, where the next call goes on at the same place (channel_read_pair
// says when that fails), k_decoder_bad_data if the zeros reach the end, or another error of channel_read_pair; any number that is not
// negative is success.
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

// Reads a coded channel's values up to value_count and returns 0 without reading bits for an uncoded channel.
// @retail 0x390118
long __stdcall channel_read_values(s_decoder *decoder, s_channel *channel, dword *bits_counted)
{
	long result = 0;

	if (channel->is_coded)
		result = channel_read_values_to(decoder, channel, 0, channel->value_count, bits_counted);
	return result;
}

// Reads the values of all channels that are coded. A retry resumes at the same value except for the
// missing sign described in channel_read_pair. The results are those of channel_read_values_to.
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
// bands, may come from an earlier block of another size; the names that begin with old_ belong to that one. Before the first call for a
// channel s_codec::value_position must be first_line - 1, one line in front of the first value, and the lines from first_line to before
// last_line must be 0. The others are cleared here. Returns k_decoder_no_data if the data has run out (see channel_read_pair for
// retries), k_decoder_bad_data if there are no exponents yet or if the block has no size, or another error of channel_read_pair.
// @retail 0x38c180
long __stdcall channel_read_spectrum(s_codec *codec, s_decoder *decoder, s_channel *channel, dword *bits_counted)
{
	long result;
	float *spectrum = channel->spectrum;
	short *position = &codec->value_position;
	long *band_end = &codec->band_end;
	long *old_edges;
	long ratio, shift, old_band_count, size_index, first_line, old_band, i;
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
	// The bands of the block that the exponents came with. A line of this block times `ratio`, shifted down by k_ratio_bits, is a line of
	// that block.
	ratio = (codec->exponents_size << k_ratio_bits) / codec->this_frame.sizes[codec->block_index];
	GET_LOG(shift, ratio);
	GET_LOG(size_index, codec->frame_samples / codec->exponents_size);
	old_edges = codec->all_band_edges + k_band_edges * size_index;
	GET_LOG(size_index, codec->frame_samples / codec->exponents_size);        // the same number again
	old_band_count = codec->band_counts[size_index];
	old_band = 0;
	codec->level = 0;
	// As in the original this counts from line 0, though the values begin at first_line: in version 1, where that is line 3 of a whole frame,
	// values in as many lines at the end are not read, and if there are any the next channel is read from a wrong bit on.
	codec->last_index = channel->value_count - 1;
	*band_end = -1;
	// the first band and the first value
	while ((*position * ratio) >> k_ratio_bits >= old_edges[old_band + 1])
		old_band++;
	result = codec->read_pair(decoder, channel, bits_counted);
	if (result < 0)
		goto done;
	*position += (short)codec->run + 1;
	// band by band; each round begins with a value that the round before has read
	while (*position < codec->last_index && old_band < old_band_count)
	{
		while ((*position * ratio) >> k_ratio_bits >= old_edges[old_band + 1])
			old_band++;
		if (old_band >= old_band_count)
			break;
		if (*position == *band_end)                      // still a value of the band before, so with the old weight
		{
			value = (float)codec->level * weight;
			weight = channel_band_factor(codec, channel, old_band);
		}
		else
		{
			weight = channel_band_factor(codec, channel, old_band);
			value = (float)((double)codec->level * weight);
		}
		// the end of the band, in lines of this block
		if (shift > k_ratio_bits)
			*band_end = (old_edges[old_band + 1] + (1 << (shift - (k_ratio_bits + 1)))) >> (shift - k_ratio_bits);
		else
			*band_end = old_edges[old_band + 1] << (k_ratio_bits - shift);
		(*band_end)--;
		if (*band_end > codec->last_index)
			*band_end = codec->last_index;
		// Writes the values before the last line of the band, which have the same weight. The next value is always read in advance: one that
		// is on the last line itself is left to the next round, which still gives it this weight.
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
		old_band++;
	}
	// The loop above ends before a value on last_index, so that one is not written yet. After the code for "only zeros" last_index is -1,
	// so there is none.
	if (*position == codec->last_index)
	{
		if (*position >= *band_end)
		{
			while (old_band - 1 < old_band_count && (*position * ratio) >> k_ratio_bits >= old_edges[old_band])
				old_band++;
			old_band--;
			if (old_band <= old_band_count)
				weight = channel_band_factor(codec, channel, old_band);
		}
		value = (float)codec->level * weight;
		spectrum[*position] = codec->is_negative ? -value : value;
	}
	// the lines that never have values
	first_line = codec->first_line;
	for (i = 0; i < first_line; i++)
		((long *)spectrum)[i] = 0;
	memset(spectrum + codec->last_line, 0, (codec->block_samples - codec->last_line) * sizeof(float));
done:
	// Size errors and failed reads skip the final clearing of the uncoded lines.
	return result;
}
