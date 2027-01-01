// Reads the header of a block: its size and that of its neighbors, which channels are coded, the gain, the noise bands, and where the
// weights come from. Begin with block_read_header, at the end. block_set_size needs a static copy of float_truncate (3901a2).
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

double __cdecl sqrt(double);

#define k_gain_bits         7                   // of a piece of the block's gain, and of the first noise band's gain
#define k_gain_goes_on      0x7f                // another piece of the gain follows; the pieces are added
#define k_first_noise_gain  -19                 // added to the first noise band's gain
#define k_same_noise_gain   18                  // code for a difference of 0
#define k_same_exponent     60                  // code for a difference of 0
#define k_exponent_before   36                  // in version 2 the first exponent is a difference to this
#define k_first_exponent_bits 5                 // in version 1 it is written in full, with this many bits,
#define k_first_exponent      10                // and this is added
#define k_size_bits         3                   // of the size of a block, at most
#define k_values_per_line   2                   // how many values, each a short, fit into the memory of a line, a float

// Turns a number into an integer and cuts the fraction off, as in codec_setup.c. A copy, because the compiler must see it when it
// compiles block_set_size.
// @retail 0x3901a2
static dword __stdcall float_truncate(float value)
{
	__asm cvttss2si eax, value
}

// Notes the size of the block after the current one, and sets is_frame_done if the current block is the last one of its frame. `before`
// and `current` are the sizes of the block before and of the current one; only the first block of a superframe brings them, else they are
// 0. In streams whose blocks have one size `after` is 0, and each block is a whole frame. Returns 0, or k_decoder_bad_data if the next
// block belongs to this frame but reaches over its end.
// @retail 0x38aaef
long __stdcall frame_add_block(s_decoder *decoder, long after, long before, long current)
{
	s_codec *codec = decoder->codec;
	s_blocks *frame = &codec->this_frame;
	long index;

	if (after == 0)
	{
		decoder->is_frame_done = 1;
		return 0;
	}
	if (before != 0)
	{
		codec->last_frame.count = 1;
		codec->last_frame.sizes[0] = before;
	}
	if (current != 0)
	{
		frame->starts[0] = 0;
		frame->sizes[0] = current;
		frame->count = 1;
	}
	index = codec->block_index;
	if (codec->this_frame.starts[index] + codec->this_frame.sizes[index] >= codec->frame_samples)     // the next block begins a new frame
	{
		decoder->is_frame_done = 1;
		codec->next_frame.starts[0] = 0;
		codec->next_frame.sizes[0] = after;
		codec->next_frame.count = 1;
	}
	else
	{
		frame->starts[index + 1] = frame->starts[index] + frame->sizes[index];
		frame->sizes[index + 1] = after;
		if (frame->starts[index + 1] + after > codec->frame_samples)
			return k_decoder_bad_data;
		frame->count++;
	}
	return 0;
}

// Sets everything in s_codec that depends on the size of the current block and of its neighbors: bands, lines, where it fades in and out,
// the windows. Returns 0, or k_decoder_bad_data if the block is smaller than the stream's smallest.
// As in the original this function ignores an error from codec_choose_windows, which has no window for a block
// of more than 2,048 samples.
// codec_allocate in codec_setup.c sets the pointers to the window tables.
// @retail 0x38bdfe
long __stdcall block_set_size(s_codec *codec)
{
	long result = 0;
	long *size = &codec->this_frame.sizes[codec->block_index];
	long index, before, after, current;
	s_channel *channel;

	// the bands of this size
	current = *size;
	codec->size = current;
	if (codec->this_frame.count > 1)
	{
		GET_LOG(index, codec->frame_samples / current);
		codec->size_index = index;
		if (index >= codec->size_count)
		{
			result = k_decoder_bad_data;
			goto done;
		}
		codec->band_count = codec->band_counts[index];
		codec->band_edges = codec->all_band_edges + k_band_edges * index;
	}
	else
	{
		codec->size_index = 0;
		codec->band_count = codec->band_counts[0];
		codec->band_edges = codec->all_band_edges;
	}
	// the lines that have values, as many as this size has of those of a whole frame, and where the spectra are
	codec->first_line = codec->frame_first_line * *size / codec->frame_samples;
	codec->last_line = codec->frame_last_line * *size / codec->frame_samples;
	codec->block_size = *size;
	codec->double_block = codec->block_size * 2;
	codec->half_block = codec->block_size / 2;
	codec->block_samples = codec->block_size;
	channel = &codec->channels[0];
	channel->value_count = codec->last_line - codec->first_line;
	channel->output = channel->spectrum = codec->spectra + (codec->frame_samples - codec->block_size);     // the end of its memory
	if (codec->channel_count == 2)
	{
		channel = &codec->channels[1];
		channel->value_count = codec->channels[0].value_count;
		channel->output = channel->spectrum = codec->spectra + (codec->frame_samples * 2 - codec->block_size);
	}
	if (codec->has_noise == 1)
	{
		// line i stands for the frequency i * sample_rate / double_block
		codec->noise_line = float_truncate(((float)codec->double_block * codec->noise_frequency) / ((float)codec->sample_rate) + 0.5f);
		if (codec->noise_line > codec->block_samples)
			codec->noise_line = codec->block_samples;
		codec->noise_band = codec->noise_bands[codec->size_index];
	}
	// the neighbors, in this frame or in the ones beside it
	if (codec->block_index > 0)
		before = codec->this_frame.sizes[codec->block_index - 1];
	else
		before = codec->last_frame.sizes[codec->last_frame.count - 1];
	codec->previous_size = before;
	if (codec->block_index < codec->this_frame.count - 1)
		after = codec->this_frame.sizes[codec->block_index + 1];
	else
		after = codec->next_frame.sizes[0];
	codec->next_size = after;
	// The overlap with a neighbor is as long as the smaller one of the two blocks, and lies in the middle of the half that it belongs to.
	if (codec->previous_size >= codec->size)
	{
		codec->rise_begin = 0;
		codec->rise_end = codec->size;
	}
	else
	{
		codec->rise_begin = (codec->size - codec->previous_size) / 2;
		codec->rise_end = (codec->size + codec->previous_size) / 2;
	}
	if (codec->next_size >= codec->size)
	{
		codec->fall_begin = codec->block_size;
		codec->fall_end = codec->double_block;
	}
	else
	{
		codec->fall_begin = (codec->size - codec->next_size) / 2 + codec->block_size;
		codec->fall_end = (codec->size + codec->next_size) / 2 + codec->block_size;
	}
	codec_choose_windows(codec);
done:
	// An unknown size skips the spectrum and window setup.
	return result;
}

// Chooses how many bits a level has that is written in full: the larger the gain of the block, the fewer. As in the original the limits 5
// and 55 make no difference: the number is 13 on both sides of the first, and 9 on both sides of the second.
// @retail 0x38c069
void __stdcall codec_choose_level_bits(s_codec *codec, long gain)
{
	if (gain < 5)
		codec->level_bits = 13;
	else if (gain < 15)
		codec->level_bits = 13;
	else if (gain < 32)
		codec->level_bits = 12;
	else if (gain < 40)
		codec->level_bits = 11;
	else if (gain < 45)
		codec->level_bits = 10;
	else if (gain < 55)
		codec->level_bits = 9;
	else
		codec->level_bits = 9;
	codec->level_mask = (1 << codec->level_bits) - 1;
}

// Chooses the code tree of the second channel. If it holds the difference of the two channels it has a tree of its own, else it takes
// that of the first channel.
// @retail 0x38f63f
void __stdcall channel_choose_tree(s_decoder *decoder, s_channel *channel)
{
	s_codec *codec = decoder->codec;

	if (codec->tree_index == k_tree_high)
	{
		if (codec->is_sum_difference == 1)
			SET_CODE_TREE(channel, g_difference_, high)
		else
			SET_CODE_TREE(channel, g_, high)
	}
	else if (codec->tree_index == k_tree_low)
	{
		if (codec->is_sum_difference == 1)
			SET_CODE_TREE(channel, g_difference_, low)
		else
			SET_CODE_TREE(channel, g_, low)
	}
	else if (codec->tree_index == k_tree_middle)
	{
		if (codec->is_sum_difference == 1)
			SET_CODE_TREE(channel, g_difference_, middle)
		else
			SET_CODE_TREE(channel, g_, middle)
	}
}

// Sets the weights of a block in a stream with filters. If the block brings filters, ten numbers are read for each coded channel and turned
// into a weight for each line, and a silent channel gets the weight 1 for all lines. If it brings none, all channels keep the weights of
// the block before, stretched or shrunk to the size of this one; but the first block of a frame leaves them as they are. Returns 0,
// k_decoder_no_data if the data has run out, where the call can be repeated, E_FAIL if all weights are 0, or another error of the reader of
// bits.
// @retail 0x38f70e
long __stdcall block_read_filters(s_decoder *decoder, dword *bits_counted)
{
	s_codec *codec = decoder->codec;
	short *channel_index = &decoder->channel;
	short *filter_index = &decoder->index;
	long result = 0;
	long has_own = codec->this_frame.has_own_weights[codec->block_index];
	s_channel *channel;
	byte *indices;
	float *weights;
	float values[k_filter_order];
	dword value;
	dword n;
	short i, count;

	while (*channel_index < codec->channel_count)
	{
		channel = &codec->channels[*channel_index];
		// a channel with sound: ten numbers and the weights that follow from them, or the weights of the block before
		if (channel->is_coded)
		{
			if (has_own == 1)
			{
				indices = (byte *)channel->weights_2;           // they are there until the weights overwrite them
				while (*filter_index < k_filter_order)
				{
					if (*filter_index == 0 || *filter_index == 8 || *filter_index == 9)      // of these rows of g_line_spectrum only the first 8 entries are used
						n = 3;
					else
						n = 4;
					result = bits_read(&decoder->bits, n, &value);
					if (result < 0)
						goto done;
					indices[*filter_index] = (byte)value;
					*bits_counted += n;
					(*filter_index)++;
				}
				filter_from_indices(codec, indices, values, k_filter_order);
				result = filter_to_weights(codec, values, channel);
				if (result < 0)
					goto done;
			}
			else if (codec->block_index > 0)
				channel_stretch_weights(codec, channel);
		}
		// a silent channel
		else if (has_own == 1)
		{
			weights = channel->weights;
			channel->divisor = 1.0f;
			count = (short)codec->block_samples;
			for (i = 0; i < count; i++)
				weights[i] = 1.0f;
		}
		else if (codec->block_index > 0)
			channel_stretch_weights(codec, channel);
		*filter_index = 0;
		(*channel_index)++;
	}
done:
	return result;
}

// Reads for each coded channel which bands are noise bands, and how loud these are: the gain of the first one in full, of the others the
// difference to the one before. The flags have a place for each band, the gains one for each noise band (see s_channel). Also counts the
// values that the other bands will have. Returns k_decoder_no_data if the data has run out, where the next call goes on with the same
// number, or another error of the reader of bits.
// @retail 0x38f83c
long __stdcall block_read_noise_bands(s_decoder *decoder, dword *bits_counted)
{
	s_codec *codec = decoder->codec;
	short *channel_index = &decoder->channel;
	short *index = &decoder->index;           // of a band, then of a noise band
	long result = 0;
	s_channel *channel;
	byte *noise_flags;
	long *gains;
	long *edge;
	long first, last;
	dword value, count, code;

	// Read the flags for all coded channels before their gains. The saved state selects the pass.
	switch (decoder->header_state)
	{
	case _header_noise_bands:
		// a bit for each band from noise_band on that begins before last_line
		while (*channel_index < codec->channel_count)
		{
			channel = &codec->channels[*channel_index];
			result = bits_need(&decoder->bits, codec->band_count - codec->noise_band);
			if (result < 0)
				goto done;
			if (channel->is_coded)
			{
				noise_flags = channel->noise_flags;
				noise_flags[0] = 0;                             // counts the noise bands; band 0 itself is never one
				channel->value_count = codec->noise_line - codec->first_line;     // below the noise every line has a value
				for (;;)
				{
					edge = &codec->band_edges[*index];
					first = codec->noise_line > edge[0] ? codec->noise_line : edge[0];
					if (first >= codec->last_line)
						break;
					last = codec->last_line < edge[1] ? codec->last_line : edge[1];
					result = bits_read(&decoder->bits, 1, &value);
					if (result < 0)
						goto done;
					noise_flags[*index] = (byte)value;
					(*bits_counted)++;
					if (noise_flags[*index])
						noise_flags[0]++;
					else
						channel->value_count += last - first;
					(*index)++;
				}
				if (*index < codec->band_count)
					noise_flags[*index] = 0;
			}
			else
				channel->value_count = 0;
			*index = (short)codec->noise_band;
			(*channel_index)++;
		}
		decoder->header_state = _header_noise_gains;
		*channel_index = 0;
		*index = 0;
		// falls through to the next case
	case _header_noise_gains:
		// how loud the noise bands are; a silent channel, or one without them, has nothing here
		while (*channel_index < codec->channel_count)
		{
			channel = &codec->channels[*channel_index];
			if (channel->is_coded)
			{
				noise_flags = channel->noise_flags;
				gains = channel->band_gains;
				if (noise_flags[0] > 0)
				{
					// Read the first gain in full. Each later code gives the change from the previous noise band.
					if (*index == 0)
					{
						result = bits_read(&decoder->bits, k_gain_bits, &value);
						if (result < 0)
							goto done;
						gains[0] = value + k_first_noise_gain;
						(*index)++;
						*bits_counted += k_gain_bits;
					}
					while (*index < noise_flags[0])
					{
						result = tree_read_code(g_noise_gain_codes, &decoder->bits, &count, &code, 0);
						if (result < 0)
							goto done;
						result = bits_skip(&decoder->bits, count);
						if (result < 0)
							goto done;
						gains[*index] = gains[*index - 1] + code - k_same_noise_gain;
						(*index)++;
					}
				}
			}
			*index = 0;
			(*channel_index)++;
		}
	}
done:
	// A failed read leaves the channel and index at the unfinished part.
	return result;
}

// Calculates how loud the noise bands of each channel are against its last one, which gets 1: the square root of the mean square of the
// weights of its lines, divided by that of the last one. For streams with filters; channel_noise_levels does it for exponents.
// @retail 0x38fa5c
void __stdcall block_noise_levels(s_decoder *decoder)
{
	float energies[k_critical_bands];
	float *weights, *weight, *levels;
	float sum;
	byte *noise_flags;
	long *edge;
	long i, j, n;
	long first, last, begin, end, k;
	byte count;

	for (i = 0; i < decoder->codec->channel_count; i++)
	{
		if (decoder->codec->channels[i].is_coded)
		{
			levels = decoder->codec->channels[i].band_levels;
			weights = decoder->codec->channels[i].weights_2;
			noise_flags = decoder->codec->channels[i].noise_flags;
			first = decoder->codec->noise_line;
			count = 0;
			last = decoder->codec->last_line;
			k = decoder->codec->noise_band;
			edge = decoder->codec->band_edges;
			for (;; k++)
			{
				begin = first > edge[k] ? first : edge[k];
				if (begin >= last)
					break;
				end = last < edge[k + 1] ? last : edge[k + 1];
				if (noise_flags[k] == 1)
				{
					// the mean square of its lines
					n = end - begin;
					sum = 0.0f;
					weight = &weights[begin];
					for (j = 0; j < n; j++, weight++)
						sum += *weight * *weight;
					energies[count++] = sum / n;
				}
			}
			for (j = 0; j < count - 1; j++)
				levels[j] = (float)sqrt(energies[j] / energies[count - 1]);
			if (count > 0)
				levels[count - 1] = 1.0f;
			noise_flags[0] = count;       // this entry stands for no band, but for their number
		}
	}
}

// Puts the list of a channel's values at the end of its memory for the spectrum, and clears it. `end` is where that memory ends, counted
// in values from the beginning of the memory of all channels.
static __forceinline void channel_place_values(s_codec *codec, s_channel *channel, long end)
{
	long count = channel->value_count;
	short *values = (short *)codec->spectra + (end - count);

	channel->values = values;
	memset(values, 0, count * sizeof(short));
}

// Returns the largest of `count` numbers; there must be at least one.
static __forceinline long largest_of(const long *values, long count)
{
	long largest = values[0];
	short i;

	for (i = 1; i < count; i++)
	{
		if (values[i] > largest)
			largest = values[i];
	}
	return largest;
}

// Reads the header of a block, part by part: each case falls through to the next one, and header_state says which part comes next. If no
// channel is coded only the first part is there. When all is read header_state is _header_done, and the result is not negative. Returns
// k_decoder_no_data if the data has run out, where the next call goes on with the same part, k_decoder_bad_data for a block size that
// cannot be, or another error of the parts.
// As in the original a call that runs out of data in the middle of the exponents of version 1 cannot be repeated well: the next call
// reads the first exponent once more, from bits that belong to the others, so that this block comes out wrong. In a stream without block
// sizes the same can happen to the flags in the first part.
// @retail 0x38fb92
long __stdcall block_read_header(s_decoder *decoder, dword *bits_counted)
{
	s_codec *codec = decoder->codec;
	long after = 0, before = 0, current = 0;
	long result = 0;
	dword value;
	long bits, last_size, highest_bit, is_silent;
	long *has_own, *exponents;
	s_channel *channel;

	// Resume at the unfinished part. Each completed part sets the starting point for the next read.
	switch (decoder->header_state)
	{
	case _header_sizes:
		// the sizes: 0 stands for the whole frame, 1 for half of it, and so on
		if (codec->has_block_sizes)
		{
			GET_LOG(last_size, codec->max_blocks);              // the number that stands for the smallest size
			GET_LOG(highest_bit, last_size);
			bits = highest_bit + 1;
			result = bits_need(&decoder->bits, 3 * k_size_bits + 3);     // three sizes, and the three flags below
			if (result < 0)
				goto done;
			// At the start, read all three sizes. Later blocks need only the next size.
			if (codec->reads_three_sizes)
			{
				result = bits_read(&decoder->bits, bits, &value);
				if (result < 0)
					goto done;
				before = codec->frame_samples / (1 << value);
				result = bits_read(&decoder->bits, bits, &value);
				if (result < 0)
					goto done;
				current = codec->frame_samples / (1 << value);
				codec->reads_three_sizes = 0;
				if (before < codec->smallest_block || before > codec->frame_samples
					|| current < codec->smallest_block || current > codec->frame_samples)
					return k_decoder_bad_data;
			}
			result = bits_read(&decoder->bits, bits, &value);
			if (result < 0)
				goto done;
			after = codec->frame_samples / (1 << value);
			if (after < codec->smallest_block || after > codec->frame_samples)
				return k_decoder_bad_data;
		}
		result = frame_add_block(decoder, after, before, current);
		if (result < 0)
			goto done;
		result = block_set_size(codec);
		if (result < 0)
			goto done;
		// the flags: are the channels a sum and a difference, and which ones are coded
		if (codec->channel_count == 1)
		{
			result = bits_read(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			codec->channels[0].is_coded = value;
			is_silent = codec->channels[0].is_coded == 0;
		}
		else if (codec->channel_count == 2)
		{
			result = bits_read(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			codec->is_sum_difference = value;
			result = bits_read(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			codec->channels[0].is_coded = value;
			result = bits_read(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			codec->channels[1].is_coded = value;
			is_silent = (codec->channels[1].is_coded == 0) & (codec->channels[0].is_coded == 0);
			channel_choose_tree(decoder, &codec->channels[1]);
		}
		codec->gain = 1;
		if (is_silent)
		{
			// A silent block has nothing more to read. With filters this brings the old weights to its size, unless it is the first one of
			// its frame, because the next block may take them over. But in a stream without superframe headers has_own_weights of an older
			// block is still in this_frame, and if that is 1 all weights become 1; there each block that is not silent brings its own.
			if (codec->has_exponents == 0)
				result = block_read_filters(decoder, bits_counted);
			if (result < 0)
				goto done;
			break;
		}
		decoder->header_state = _header_gain;
		// falls through to the next case
	case _header_gain:
		// The gain: pieces that are added; the first one that is not k_gain_goes_on is the last. Three must be there before it begins,
		// though one is enough, and nothing limits their number.
		result = bits_need(&decoder->bits, 3 * k_gain_bits);
		if (result < 0)
			goto done;
		for (;;)
		{
			result = bits_read(&decoder->bits, k_gain_bits, &value);
			if (result < 0)
				goto done;
			if (value != k_gain_goes_on)
				break;
			codec->gain += value;
		}
		codec->gain += value;
		codec_choose_level_bits(codec, codec->gain);
		decoder->channel = 0;
		decoder->index = (short)codec->noise_band;
		decoder->header_state = _header_noise_bands;
		// falls through to the next case
	case _header_noise_bands:
	case _header_noise_gains:
		// both parts are read by the same function
		if (codec->has_noise == 1)
		{
			result = block_read_noise_bands(decoder, bits_counted);
			if (result < 0)
				goto done;
		}
		decoder->header_state = _header_has_exponents;
		// falls through to the next case
	case _header_has_exponents:
		result = bits_need(&decoder->bits, 1);
		if (result < 0)
			goto done;
		// The values will be at the end of the memory for the spectrum. They are only half as large as its lines, so the spectrum can
		// be written over them from the front.
		channel_place_values(codec, &codec->channels[0], codec->frame_samples * k_values_per_line);
		if (codec->channel_count == 2)
			channel_place_values(codec, &codec->channels[1], codec->frame_samples * 2 * k_values_per_line);
		// a block that is a whole frame always has weights of its own, for others a bit tells
		has_own = &codec->this_frame.has_own_weights[codec->block_index];
		*has_own = 1;
		if (codec->has_block_sizes && codec->this_frame.count > 1)
		{
			result = bits_read(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			*has_own = value;
			(*bits_counted)++;
		}
		decoder->channel = 0;
		decoder->index = 0;
		decoder->header_state = _header_exponents;
		// falls through to the next case
	case _header_exponents:
		// Where the weights come from: exponents for each band, or filters. A block without exponents of its own leaves those of the block
		// before in the channels, and the largest one with them.
		has_own = &codec->this_frame.has_own_weights[codec->block_index];
		if (codec->has_exponents == 1)
		{
			while (decoder->channel < codec->channel_count)
			{
				channel = &codec->channels[decoder->channel];
				if (channel->is_coded)
				{
					exponents = channel->exponents;
					if (*has_own == 1)
					{
						// each exponent comes as the difference to the one before it; only the first one of version 1 comes in full
						if (codec->version == 1)
						{
							result = bits_read(&decoder->bits, k_first_exponent_bits, &value);
							if (result < 0)
								goto done;
							exponents[0] = value + k_first_exponent;
							*bits_counted += k_first_exponent_bits;
							decoder->index++;
						}
						while (decoder->index < codec->band_count)
						{
							dword code;

							result = tree_read_code(g_exponent_codes, &decoder->bits, &value, &code, 0);
							if (result < 0)
								goto done;
							result = bits_skip(&decoder->bits, value);
							if (result < 0)
								goto done;
							code -= k_same_exponent;
							exponents[decoder->index] = (decoder->index == 0 ? k_exponent_before : exponents[decoder->index - 1]) + code;
							decoder->index++;
						}
						codec->exponents_size = codec->this_frame.sizes[codec->block_index];
						decoder->index = 0;
					}
					// the largest one, against which channel_band_factor measures the others
					if (*has_own != 0)
					{
						channel->largest_exponent = largest_of(exponents, codec->band_count);
					}
				}
				else if (*has_own == 1)                 // a silent channel does not keep its old ones then
				{
					memset(channel->exponents, 0, codec->band_count * sizeof(long));
					channel->largest_exponent = 0;
				}
				decoder->channel++;
			}
		}
		else                                            // the weights come from filters
		{
			result = block_read_filters(decoder, bits_counted);
			if (result < 0)
				goto done;
			// Noise levels depend on the weights just read or carried over.
			if (codec->has_noise == 1)
				block_noise_levels(decoder);
		}
	}
	decoder->header_state = _header_done;
done:
	// Read errors leave the unfinished part selected. Silent blocks join the other completed headers here.
	return result;
}
