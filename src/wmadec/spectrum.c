// Turns values into the spectrum: begin with channel_make_spectrum, at the end.
// @flags /O1 /Oi /Ob1
// @symbol __CIpow 0x372d48
#include "wmadec_lib.h"

double __cdecl sqrt(double);
double __cdecl pow(double, double);
#pragma intrinsic(sqrt, pow)

extern const float g_gain_fractions[];        // 10 ^ ((n + 18) / 20), divided by a power of two
extern const float g_gain_powers[];           // powers of two from 16 on
extern const float g_exponents_down[];        // 10 ^ (-n / 16), times a power of two
extern const float g_exponents_up[];          // 10 ^ (n / 16), divided by a power of two

#define k_first_gain  18                        // the gains from here to before k_gains_end stand in g_gain_fractions
#define k_gains_end   146
#define k_noise_share 0.02f                     // of the noise that is mixed into values
#define k_noise_unit 1.862645149e-9f            // 2^-29: brings the random numbers to about -2.5 .. 2.5

// A product, rounded to float.
#define MUL(a, b) ((float)((a) * (b)))

// A gain from its two parts. The parameter is a double only for the compiler.
static __forceinline float times_power(double value, long power)
{
	return (float)value * g_gain_powers[power];
}

// Returns the factor of a gain in decibels: 10 ^ (step / 20) from 18 on, below that a rough value for each eight decibels.
// @retail 0x38c0d5
float __stdcall decoder_gain_factor(long step)
{
	if (step < k_first_gain)
	{
		if (step < 0)
			return 0.382943869f / (1 << ((-step >> 3) + 1));
		return 0.869439781f * (1 << ((step >> 3) + 1));
	}
	if (step < k_gains_end)
		return times_power(g_gain_fractions[step - k_first_gain], step >> 3);
	return (float)pow(10.0, step * 0.05f);
}

// The weight of an exponent: 10 ^ (x / 16), for -71 to 50. As in the original -72 reads one entry too far.
__forceinline float get_power(long x)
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

// Calculates the levels of a channel's noise bands against the last one, from the exponents. These may come from a block of
// another size, with bands of its own. There is room for ten noise bands; nothing checks that.
// @retail 0x3901ab
void __stdcall channel_noise_levels(s_codec *codec, s_channel *channel, long *edges, long *old_edges, s_block_ratio ratio)
{
	float *to = channel->band_levels;
	byte *bands = channel->is_empty;
	long *exponents = channel->exponents;
	byte *band;
	long *edge;
	long band_exponents[10];
	float energies[10];
	long is_same, first_band, old_last, first, last;
	long begin, end, middle, old_middle, old_end, old_begin, i, j, k;
	float a, b;
	byte count = 0;

	// if the sizes are equal, and in some streams always, the exponent at the beginning of the band counts for all of it
	if (ratio.log == 6 || (codec->version != 1 && codec->sample_rate >= 32000 && codec->sample_rate < 44100))
		is_same = 1;
	else
		is_same = 0;
	first_band = codec->noise_band;
	j = 0;
	i = 0;
	if (is_same == 0)
		old_last = ((codec->block_samples << ratio.log) >> 6) * codec->frame_last_line / codec->frame_samples;
	first = codec->noise_line;
	last = codec->last_line;
	band = bands + first_band;
	edge = edges + first_band;
	for (;;)
	{
		begin = *edge > first ? *edge : first;
		if (begin >= last)
			break;
		if (*band == 1)
		{
			old_begin = (begin << ratio.log) >> 6;
			while (old_edges[i + 1] <= old_begin)
				i++;
			if (is_same)
				band_exponents[count] = exponents[i];
			else
			{
				end = last < edge[1] ? last : edge[1];
				old_middle = old_edges[i + 1] < old_last ? old_edges[i + 1] : old_last;
				old_end = (end << ratio.log) >> 6 < old_last ? (end << ratio.log) >> 6 : old_last;
				while (old_edges[j + 1] <= old_end - 1)
					j++;
				// i and j are the older bands at the two ends of this one
				if (j == i)
				{
					a = get_power(exponents[i]);
					energies[count] = a * a;
				}
				else
				{
					if (ratio.log > 6)
						middle = (old_middle + (1 << (ratio.log - 7))) >> (ratio.log - 6);
					else
						middle = old_middle << (6 - ratio.log);
					a = get_power(exponents[i]);
					b = get_power(exponents[j]);
					energies[count] = ((middle - begin) * a * a + (end - middle) * b * b) / (end - begin);
				}
			}
			count++;
		}
		band++;
		edge++;
	}
	for (k = 0; k < count - 1; k++)
	{
		if (is_same)
			to[k] = get_power(band_exponents[k] - band_exponents[count - 1]);
		else
			to[k] = (float)sqrt(energies[k] / energies[count - 1]);
	}
	if (count > 0)
		to[count - 1] = 1.0f;
	*bands = count;
}

// Turns a line of the older block, with which the exponents came, into a line of this one. `log` is s_block_ratio::log.
__forceinline long map_line(long line, long log)
{
	if (log > 6)
		return (line + (1 << (log - 7))) >> (log - 6);
	return line << (6 - log);
}

// Returns a random number: 5/16 of the generator's new number less the same of the one before.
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

// The line of this block at which a band of the older one ends, at most `limit`. As in the original it returns the number of bands
// if there is no such band.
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

// Turns the values of a channel into its spectrum: times the factor of the band, with a little noise. Bands without values get
// noise at their own level. For streams with exponents and noise. Returns 0. As in the original it divides by zero if no block
// with exponents came before; channel_read_spectrum checks that.
// @retail 0x39091b
long __stdcall channel_make_spectrum(s_codec *codec, s_channel *channel, float *unused)
{
	long i, band = 0, old_band = 0, n = 0, noise_band = 0, line = 0, log = 0;
	short *input = channel->values;
	byte *bands = channel->is_empty;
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
	GET_LOG(i, count);
	ratio.bands = codec->band_counts[i];
	edges = codec->all_band_edges + codec->size_index * k_band_edges;
	channel_noise_levels(codec, channel, edges, old_edges, ratio);
	position = (0 << log) >> 6;                   // line 0 in the lines of the older block
	while (position >= old_edges[old_band + 1])
		old_band++;
	while (edges[band + 1] <= 0)
		band++;
	// below the first line: only noise
	if (line < codec->first_line)
	{
		gain = codec->gain_factor;
		for (; line < codec->first_line; line++)
			to[line] = (float)(codec->noise_level * (get_noise(codec) * k_noise_unit) * pow(10.0, (exponents[old_band] - largest) * 0.0625f) * gain);
	}
	// up to here every band has values
	while (line < codec->noise_line)
	{
		position = (line << log) >> 6;
		while (position >= old_edges[old_band + 1])
			old_band++;
		end = get_end(old_band, old_edges, ratio.bands, log, codec->noise_line);
		scale = channel_band_factor(codec, channel, old_band);
		for (; line < end; line++, n++)
			to[line] = (input[n] + get_noise(codec) * (k_noise_unit * k_noise_share)) * scale;
		if (((line + 1) << log) >> 6 >= old_edges[old_band + 1])
			old_band++;
		while (line >= edges[band + 1])
			band++;
	}
	// from here on band by band
	while (line < codec->last_line)
	{
		if (bands[band] == 1)
		{
			weight = MUL(decoder_gain_factor(gains[noise_band]), levels[noise_band]);
			edge = &edges[band + 1];
			stop = *edge < codec->last_line ? *edge : codec->last_line;
			while (line < stop)
			{
				scale = get_power(exponents[old_band] - largest) * weight;
				position = (line << log) >> 6;
				while (position >= old_edges[old_band + 1])
					old_band++;
				end = get_end(old_band, old_edges, ratio.bands, log, stop);
				for (; line < end; line++)
					to[line] = scale * (get_noise(codec) * k_noise_unit);
				if (((line + 1) << log) >> 6 >= old_edges[old_band + 1])
					old_band++;
			}
			noise_band++;
		}
		else
		{
			position = (line << log) >> 6;
			while (position >= old_edges[old_band + 1])
				old_band++;
			end = get_end(old_band, old_edges, ratio.bands, log, codec->last_line);
			edge = &edges[band + 1];
			if (end > *edge)
				end = *edge;
			scale = channel_band_factor(codec, channel, old_band);
			for (; line < end; line++, n++)
				to[line] = (input[n] + get_noise(codec) * (k_noise_unit * k_noise_share)) * scale;
		}
		if (((line + 1) << log) >> 6 >= old_edges[old_band + 1])
			old_band++;
		while (line >= edges[band + 1])
			band++;
	}
	// from the last line on: only noise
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
