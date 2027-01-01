// Turns the values of a block into its spectrum, for streams with exponents and noise. Begin with channel_make_spectrum, at the end. For
// the other streams see channel_read_spectrum (values.c) and codec_dequantize_low_rate (src/dsound/audio_decoder.c).
// @flags /O1 /Oi /Ob1
// @symbol __CIpow 0x372d48
#include "wmadec_lib.h"

double __cdecl sqrt(double);
double __cdecl pow(double, double);
#pragma intrinsic(sqrt, pow)

// The weight of an exponent x is 10 ^ (x / 16). For x up to 0 it comes from g_exponents_down.
// For x from 1 to 50 at [x - 1]: 10 ^ (x / 16) / 2 ^ (x >> 2)
extern const float g_exponents_up[50];
// The factor of a gain, 10 ^ (gain / 20), is the product of two numbers. For gains from 18 dB on, at [gain - 18]: the factor divided by
// g_gain_powers[gain >> 3]
extern const float g_gain_fractions[128];
extern const float g_gain_powers[19];         // 2 ^ (n + 4)

#define k_ratio_bits  6                         // of the fraction, in s_block_ratio::ratio
#define k_first_gain  18                        // dB: the gains from here to before k_gains_end are in g_gain_fractions
#define k_gains_end   146
#define k_most_noise_bands 10                   // that channel_noise_levels has room for

// Returns the factor for a gain in decibels: 10 ^ (gain / 20) from 18 on. Below that it is a rough value, which doubles in steps of eight
// decibels on either side of zero. As in the original it is wrong for negative gains, which only noise bands have: 13 dB too small for a gain of
// -1 and 7 dB for -7, so that such bands are quieter than the stream says; from about -40 on it can also be too large.
// @retail 0x38c0d5
float __stdcall decoder_gain_factor(long gain)
{
	if (gain < k_first_gain)
	{
		if (gain < 0)
			return 0.382943869f / (1 << ((-gain >> 3) + 1));
		return 0.869439781f * (1 << ((gain >> 3) + 1));
	}
	if (gain < k_gains_end)
		return g_gain_fractions[gain - k_first_gain] * g_gain_powers[gain >> 3];
	return (float)pow(10.0, gain * 0.05f);
}

// Returns the weight of an exponent, 10 ^ (x / 16). Numbers outside of -71 to 50 count as these two, all but -72, see
// channel_make_spectrum.
__forceinline float exponent_weight(long x)
{
	if (x <= 0)
	{
		if (x < -72)
			x = -71;
		return g_exponents_down[-x] / (float)(1 << (-x >> 2));
	}
	if (x >= 50)
		x = 50;
	return g_exponents_up[x - 1] * (float)(1 << (x >> 2));
}

// Turns a line of the block that the exponents came with into the line of the current block for the same frequency, rounded to the nearest
// one if the current block is smaller. `log` is s_block_ratio::log. The other way it is (line << log) >> k_ratio_bits.
__forceinline long map_line(long line, long log)
{
	if (log > k_ratio_bits)
		return (line + (1 << (log - (k_ratio_bits + 1)))) >> (log - k_ratio_bits);
	return line << (k_ratio_bits - log);
}

// Calculates how loud the noise bands of a channel are against its last one, which gets 1. A band's own weight is the square root of the
// mean square of the weights of its lines. The exponents may come from an older block of another size, with bands of its own (old_edges).
// There is room for ten noise bands; at the seven sample rates that asf_get_info allows there are never more than seven.
// @retail 0x3901ab
void __stdcall channel_noise_levels(s_codec *codec, s_channel *channel, long *edges, long *old_edges, s_block_ratio ratio)
{
	float *levels = channel->band_levels;
	byte *noise_flags = channel->noise_flags;
	long *exponents = channel->exponents;
	byte *noise_flag;
	long *edge;
	long band_exponents[k_most_noise_bands];
	float energies[k_most_noise_bands];           // the mean square of the weights
	long uses_one_exponent, first_band, old_last_line, first, last;
	long begin, end, middle, old_middle, old_end, old_begin, old_first_band, old_last_band, k;
	float first_weight, last_weight;
	byte count = 0;

	// if the sizes are equal, and at some sample rates always, the exponent at the beginning of the band counts for all of it
	if (ratio.log == k_ratio_bits || (codec->version != 1 && codec->sample_rate >= 32000 && codec->sample_rate < 44100))
		uses_one_exponent = 1;
	else
		uses_one_exponent = 0;
	first_band = codec->noise_band;
	old_last_band = 0;
	old_first_band = 0;
	if (uses_one_exponent == 0)
		old_last_line = ((codec->block_samples << ratio.log) >> k_ratio_bits) * codec->frame_last_line / codec->frame_samples;
	first = codec->noise_line;
	last = codec->last_line;
	noise_flag = noise_flags + first_band;
	edge = edges + first_band;
	for (;;)      // Visit bands from the noise threshold up to the last coded line. Only flagged bands get a level.
	{
		begin = *edge > first ? *edge : first;
		if (begin >= last)
			break;
		if (*noise_flag == 1)
		{
			old_begin = (begin << ratio.log) >> k_ratio_bits;      // Locate the first line in the older bands.
			while (old_edges[old_first_band + 1] <= old_begin)
				old_first_band++;
			if (uses_one_exponent)
				band_exponents[count] = exponents[old_first_band];
			else
			{
				end = last < edge[1] ? last : edge[1];
				old_middle = old_edges[old_first_band + 1] < old_last_line ? old_edges[old_first_band + 1] : old_last_line;
				old_end = (end << ratio.log) >> k_ratio_bits < old_last_line ? (end << ratio.log) >> k_ratio_bits : old_last_line;
				while (old_edges[old_last_band + 1] <= old_end - 1)
					old_last_band++;
				// The older bands at the two ends of this one give the weights. Where the first one ends (`middle`) the weight of the
				// last one begins; bands between them are not looked at.
				if (old_last_band == old_first_band)
				{
					first_weight = exponent_weight(exponents[old_first_band]);
					energies[count] = first_weight * first_weight;
				}
				else
				{
					middle = map_line(old_middle, ratio.log);
					first_weight = exponent_weight(exponents[old_first_band]);
					last_weight = exponent_weight(exponents[old_last_band]);
					energies[count] = ((middle - begin) * first_weight * first_weight + (end - middle) * last_weight * last_weight)
						/ (end - begin);
				}
			}
			count++;
		}
		noise_flag++;
		edge++;
	}
	for (k = 0; k < count - 1; k++)      // Express every level relative to the last noise band, whose level is one.
	{
		if (uses_one_exponent)
			levels[k] = exponent_weight(band_exponents[k] - band_exponents[count - 1]);
		else
			levels[k] = (float)sqrt(energies[k] / energies[count - 1]);
	}
	if (count > 0)
		levels[count - 1] = 1.0f;
	*noise_flags = count;
}

// Returns the line of the current block at which a band of the older one ends, or `limit` if it ends later. If there is no such band it
// returns the number of bands, which is no line; but every line of a block lies in one of the bands.
__forceinline long get_old_band_end(long band, long *edges, long bands, long log, long limit)
{
	long end;

	if (band >= bands)
		return bands;
	end = map_line(edges[band + 1], log);
	if (end > limit)
		end = limit;
	return end;
}

// Three steps of channel_make_spectrum, on its variables.
//
// Moves old_band on to the band in which the current line lies.
#define FIND_OLD_BAND \
	old_line = (line << log) >> k_ratio_bits; \
	while (old_line >= old_edges[old_band + 1]) \
		old_band++;

// Writes the lines up to `old_band_end`: each value, with a little noise added, times the factor of old_band.
#define WRITE_VALUES \
	scale = channel_band_factor(codec, channel, old_band); \
	for (; line < old_band_end; line++, value_index++) \
		to[line] = (input[value_index] + get_noise(codec) * (k_noise_unit * k_noise_share)) * scale;

// Leaves old_band when its lines are done; `line` is then the first line behind them. It asks for the line after that one because the end of
// a band was rounded to the nearest line, while FIND_OLD_BAND compares without rounding: if the end was rounded down, `line` itself still lies
// in old_band, and the loop would get no further.
#define LOOK_AHEAD \
	if (((line + 1) << log) >> k_ratio_bits >= old_edges[old_band + 1]) \
		old_band++;

// Turns the values of a channel into its spectrum: each one, with a little noise added, times the factor of its band. Noise bands get
// noise alone, at the level of the band. The exponents, and with them the factors, may come from an older block with bands of its own: so
// `band` runs through the bands of the current block and old_band through those of the older one. Returns 0.
// The first set of exponents must be available before a block can reuse it.
// As in the original exponent_weight limits differences greater than 72 steps below
// the largest exponent to 71 steps. It leaves a difference of exactly 72 unchanged.
// As in the original the last line of an older band gets the factor of the
// next one if a band of the current block ends right in front of it, because LOOK_AHEAD then leaves the older band one line too early.
// @retail 0x39091b
long __stdcall channel_make_spectrum(s_codec *codec, s_channel *channel, float *unused)
{
	long old_size_index, band = 0, old_band = 0, value_index = 0, noise_band = 0, line = 0, log = 0;
	short *input = channel->values;
	byte *noise_flags = channel->noise_flags;
	long *gains = channel->band_gains;
	float *levels = channel->band_levels;
	long *exponents = channel->exponents;
	long largest = channel->largest_exponent;
	float *to = channel->spectrum;
	s_block_ratio ratio;
	long *edges, *old_edges, *edge;
	long old_band_end, band_end, old_blocks, count;
	long old_line;                                // the line of the older block for the same frequency as `line`
	double gain;
	float scale, weight;

	// Match frequencies across the two block sizes before measuring the noise bands.
	ratio.ratio = (codec->exponents_size << k_ratio_bits) / codec->this_frame.sizes[codec->block_index];
	GET_LOG(log, ratio.ratio);
	ratio.log = log;
	old_blocks = codec->frame_samples / codec->exponents_size;      // how many blocks of the older size a frame has
	GET_LOG(old_size_index, old_blocks);
	old_edges = codec->all_band_edges + old_size_index * k_band_edges;
	GET_LOG(old_size_index, old_blocks);          // the same number again
	ratio.bands = codec->band_counts[old_size_index];
	edges = codec->all_band_edges + codec->size_index * k_band_edges;
	channel_noise_levels(codec, channel, edges, old_edges, ratio);
	old_line = (0 << log) >> k_ratio_bits;                   // for line 0
	while (old_line >= old_edges[old_band + 1])
		old_band++;
	while (edges[band + 1] <= 0)
		band++;
	// below first_line: only noise
	if (line < codec->first_line)
	{
		gain = codec->gain_factor;
		for (; line < codec->first_line; line++)
			to[line] = (float)(codec->noise_level * (get_noise(codec) * k_noise_unit)
				* pow(10.0, (exponents[old_band] - largest) * 0.0625f) * gain);
	}
	// up to noise_line every band has values
	while (line < codec->noise_line)
	{
		FIND_OLD_BAND
		old_band_end = get_old_band_end(old_band, old_edges, ratio.bands, log, codec->noise_line);
		WRITE_VALUES
		LOOK_AHEAD
		while (line >= edges[band + 1])
			band++;
	}
	// from noise_line on band by band
	while (line < codec->last_line)
	{
		if (noise_flags[band] == 1)
		{
			weight = TIMES(decoder_gain_factor(gains[noise_band]), levels[noise_band]);
			edge = &edges[band + 1];
			band_end = *edge < codec->last_line ? *edge : codec->last_line;
			// Keep this band's gain and scale each stretch of noise by the older band's exponent.
			while (line < band_end)
			{
				scale = exponent_weight(exponents[old_band] - largest) * weight;
				FIND_OLD_BAND
				old_band_end = get_old_band_end(old_band, old_edges, ratio.bands, log, band_end);
				for (; line < old_band_end; line++)
					to[line] = scale * (get_noise(codec) * k_noise_unit);
				LOOK_AHEAD
			}
			noise_band++;
		}
		else
		{
			// For coded values, stop at whichever band ends first so the next pass can choose a new weight.
			FIND_OLD_BAND
			old_band_end = get_old_band_end(old_band, old_edges, ratio.bands, log, codec->last_line);
			edge = &edges[band + 1];
			if (old_band_end > *edge)
				old_band_end = *edge;
			WRITE_VALUES
		}
		LOOK_AHEAD
		while (line >= edges[band + 1])
			band++;
	}
	// from last_line on: only noise, with the factor of the older band in which line last_line - 1 lies
	count = codec->block_samples;
	if (line < count)
	{
		old_line = ((codec->last_line - 1) << log) >> k_ratio_bits;
		while (old_line < old_edges[old_band])
			old_band--;
		scale = channel_band_factor(codec, channel, old_band) * k_noise_share;
		for (; line < count; line++)
			to[line] = scale * (get_noise(codec) * k_noise_unit);
	}
	return 0;
}
