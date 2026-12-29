// Turns the values of a block into its spectrum, for streams with exponents and noise. Begin with channel_make_spectrum, at the end. For
// the other streams see channel_read_spectrum (values.c) and codec_dequantize_low_rate (src/dsound/audio_decoder.c).
// @flags /O1 /Oi /Ob1
// @symbol __CIpow 0x372d48
#include "wmadec_lib.h"

double __cdecl sqrt(double);
double __cdecl pow(double, double);
#pragma intrinsic(sqrt, pow)

extern const float g_gain_fractions[];        // [n]: 10 ^ ((n + 18) / 20), divided by g_gain_powers[(n + 18) >> 3]
extern const float g_gain_powers[];           // powers of two from 16 on
extern const float g_exponents_down[];        // [n]: 10 ^ (-n / 16) * 2 ^ (n >> 2), for n from 0 to 71
extern const float g_exponents_up[];          // [n]: 10 ^ (n / 16) / 2 ^ (n >> 2) for n = 1 to 50; [0] is the last one of the table above

#define k_first_gain  18                        // dB: the gains from here to before k_gains_end stand in g_gain_fractions
#define k_gains_end   146
#define k_noise_share 0.02f                     // how loud the noise is that is mixed into values, against a value of 1
#define k_noise_unit 1.862645149e-9f            // 2 ^ -29: brings the random numbers to about -2.5 .. 2.5
#define k_most_noise_bands 10                   // that channel_noise_levels has room for

// A product, rounded to float. Worded for the compiler.
#define MUL(a, b) ((float)((a) * (b)))

// Returns a gain that is made of two parts, a table's value and a power of two. The parameter is a double only for the compiler.
static __forceinline float times_power(double value, long power)
{
	return (float)value * g_gain_powers[power];
}

// Returns the factor for a gain in decibels: 10 ^ (gain / 20) from 18 on. Below that it is a rough value, which only changes every eight
// decibels, by a factor of 2. As in the original it is too small for negative gains: by about 10 dB from -1 to -7.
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
		return times_power(g_gain_fractions[gain - k_first_gain], gain >> 3);
	return (float)pow(10.0, gain * 0.05f);
}

// Returns the weight of an exponent, 10 ^ (x / 16). Numbers outside of -71 to 50 count as these two; but as in the original -72 is let
// through and reads one entry too far.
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
	return g_exponents_up[x] * (float)(1 << (x >> 2));
}

// Turns a line of the block that the exponents came with into the line of the current block for the same frequency, rounded to the nearest
// one if the current block is smaller. `log` is s_block_ratio::log. The other way it is (line << log) >> 6.
__forceinline long map_line(long line, long log)
{
	if (log > 6)
		return (line + (1 << (log - 7))) >> (log - 6);
	return line << (6 - log);
}

// Calculates how loud the noise bands of a channel are against its last one, which gets 1. A band's own weight is the square root of the
// mean square of the weights of its lines. The exponents may come from an older block of another size, with bands of its own (old_edges).
// As in the original there is room for ten noise bands, and nothing checks that.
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
	if (ratio.log == 6 || (codec->version != 1 && codec->sample_rate >= 32000 && codec->sample_rate < 44100))
		uses_one_exponent = 1;
	else
		uses_one_exponent = 0;
	first_band = codec->noise_band;
	old_last_band = 0;
	old_first_band = 0;
	if (uses_one_exponent == 0)
		old_last_line = ((codec->block_samples << ratio.log) >> 6) * codec->frame_last_line / codec->frame_samples;
	first = codec->noise_line;
	last = codec->last_line;
	noise_flag = noise_flags + first_band;
	edge = edges + first_band;
	for (;;)
	{
		begin = *edge > first ? *edge : first;
		if (begin >= last)
			break;
		if (*noise_flag == 1)
		{
			old_begin = (begin << ratio.log) >> 6;
			while (old_edges[old_first_band + 1] <= old_begin)
				old_first_band++;
			if (uses_one_exponent)
				band_exponents[count] = exponents[old_first_band];
			else
			{
				end = last < edge[1] ? last : edge[1];
				old_middle = old_edges[old_first_band + 1] < old_last_line ? old_edges[old_first_band + 1] : old_last_line;
				old_end = (end << ratio.log) >> 6 < old_last_line ? (end << ratio.log) >> 6 : old_last_line;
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
	for (k = 0; k < count - 1; k++)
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

// Returns a random number: 5/16 of the next number of a simple generator (a linear congruential one) less the same of the number before.
__forceinline long get_noise(s_codec *codec)
{
	long value, noise;

	codec->noise_seed = codec->noise_seed * 1664525 + 1013904223;
	value = codec->noise_seed >> 2;
	value += value >> 2;
	noise = value - codec->last_noise;
	codec->last_noise = value;
	return noise;
}

// Returns the line of the current block at which a band of the older one ends, or `limit` if it ends later. As in the original it returns
// the number of bands, which is no line, if there is no such band.
__forceinline long get_end(long band, long *edges, long bands, long log, long limit)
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
	position = (line << log) >> 6; \
	while (position >= old_edges[old_band + 1]) \
		old_band++;

// Writes the lines up to `end`: each value, with a little noise added, times the factor of old_band.
#define WRITE_VALUES \
	scale = channel_band_factor(codec, channel, old_band); \
	for (; line < end; line++, value_index++) \
		to[line] = (input[value_index] + get_noise(codec) * (k_noise_unit * k_noise_share)) * scale;

// Moves old_band on if the line after the current one lies in the next band.
#define LOOK_AHEAD \
	if (((line + 1) << log) >> 6 >= old_edges[old_band + 1]) \
		old_band++;

// Turns the values of a channel into its spectrum: each one, with a little noise added, times the factor of its band. Noise bands get
// noise alone, at the level of the band. The exponents, and with them the factors, may come from an older block with bands of its own: so
// `band` runs through the bands of the current block and old_band through those of the older one. Returns 0. As in the original it
// divides by zero if no block with exponents came before. Only channel_read_spectrum, which takes its place in streams without noise, has
// a check for that.
// @retail 0x39091b
long __stdcall channel_make_spectrum(s_codec *codec, s_channel *channel, float *unused)
{
	long i, band = 0, old_band = 0, value_index = 0, noise_band = 0, line = 0, log = 0;
	short *input = channel->values;
	byte *noise_flags = channel->noise_flags;
	long *gains = channel->band_gains;
	float *levels = channel->band_levels;
	long *exponents = channel->exponents;
	long largest = channel->largest_exponent;
	float *to = channel->spectrum;
	s_block_ratio ratio;
	long *edges, *old_edges, *edge;
	long end, stop, count, position;
	double gain;
	float scale, weight;

	ratio.ratio = (codec->exponents_size << 6) / codec->this_frame.sizes[codec->block_index];
	GET_LOG(log, ratio.ratio);
	ratio.log = log;
	count = codec->frame_samples / codec->exponents_size;
	GET_LOG(i, count);
	old_edges = codec->all_band_edges + i * k_band_edges;
	GET_LOG(i, count);                            // the same number again: without it the compiler gives other code
	ratio.bands = codec->band_counts[i];
	edges = codec->all_band_edges + codec->size_index * k_band_edges;
	channel_noise_levels(codec, channel, edges, old_edges, ratio);
	position = (0 << log) >> 6;                   // line 0 in the lines of the older block
	while (position >= old_edges[old_band + 1])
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
		end = get_end(old_band, old_edges, ratio.bands, log, codec->noise_line);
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
			weight = MUL(decoder_gain_factor(gains[noise_band]), levels[noise_band]);
			edge = &edges[band + 1];
			stop = *edge < codec->last_line ? *edge : codec->last_line;
			while (line < stop)
			{
				scale = exponent_weight(exponents[old_band] - largest) * weight;
				FIND_OLD_BAND
				end = get_end(old_band, old_edges, ratio.bands, log, stop);
				for (; line < end; line++)
					to[line] = scale * (get_noise(codec) * k_noise_unit);
				LOOK_AHEAD
			}
			noise_band++;
		}
		else
		{
			FIND_OLD_BAND
			end = get_end(old_band, old_edges, ratio.bands, log, codec->last_line);
			edge = &edges[band + 1];
			if (end > *edge)
				end = *edge;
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
		stop = ((codec->last_line - 1) << log) >> 6;
		while (stop < old_edges[old_band])
			old_band--;
		scale = channel_band_factor(codec, channel, old_band) * k_noise_share;
		for (; line < count; line++)
			to[line] = scale * (get_noise(codec) * k_noise_unit);
	}
	return 0;
}
