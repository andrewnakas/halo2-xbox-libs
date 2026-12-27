// The gains of the excitation and their tables: begin with gain_quantize_pair for speech with pitch.
// @flags /O1 /Oi
#include "wmav_lib.h"

double log10(double);

void convolve_sparse(float *out, const float *a, const float *b, short count);
float speech_dot_product(const float *a, const float *b, short count);

#define k_gain_pairs 128

extern const float g_unvoiced_gain_limits[];        // limits and levels of the gains
extern const float g_unvoiced_gains[];
extern const float g_silence_level_limits[];
extern const float g_silence_levels[];
extern const float g_silence_gains[];
extern const float g_code_gain_factors[];       // pairs of gains
extern const float g_pitch_gains[];

// The best gain of the pitch part, from 0 to 1.36: `cross` is its product with the target, `energy` its own energy.
// @retail 0x3597fc
void adaptive_gain(float energy, float cross, float *gain)
{
	float value;

	if (energy == 0.0f || cross == 0.0f)
		value = 0.0f;
	else
		value = cross / energy;
	if ((value > 0.0f ? value : 0.0f) < k_most_pitch_gain)
		value = value > 0.0f ? value : 0.0f;
	else
		value = k_most_pitch_gain;
	*gain = value;
}

// Replaces a value by the entry of a table that comes nearest and gives its index, by halving the list of limits between the entries; the
// count must be a power of two.
// @retail 0x358b42
void gain_quantize(const float *levels, const float *limits, short count, float *value, short *index)
{
	short limit;

	*index = 0;
	while (count >= 2)
	{
		count /= 2;
		limit = count - 1;
		if (*value > limits[limit])
		{
			*index += count;
			limits += count;
		}
	}
	*value = levels[*index];
}

// Quantises the gain of the noise of silence, by its logarithm.
// @retail 0x358b99
void gain_quantize_silence(float *gain, short *index)
{
	float level = (float)log10(*gain);

	gain_quantize(g_silence_levels, g_silence_level_limits, 256, &level, index);
	*gain = g_silence_gains[*index];
}

// Quantises the gain of the noise of an unvoiced part.
// @retail 0x358bdb
void gain_quantize_unvoiced(float *gain, short *index)
{
	gain_quantize(g_unvoiced_gains, g_unvoiced_gain_limits, 64, gain, index);
}

// Quantises the gains of the pitch part and of the code vector together: of 128 pairs the one that leaves the least of the target. `energy`
// and `pitch` belong to the filtered pitch part, `scale` is the predicted gain of the code vector. Gives both gains, the index, how much of
// the target's energy they take away (`match`), and the factor to remember for the next prediction.
// @retail 0x358bf8
void gain_quantize_pair(float energy, const float *pitch, const float *code, const float *target, const float *filter, short count,
	float *pitch_gain, float *code_gain, short *index, float *match, float scale, float *factor)
{
	float filtered[160];
	float code_energy, target_pitch, target_code, pitch_code, best, value, new_pitch_gain, new_code_gain;
	short i, best_index = 0;

	convolve_sparse(filtered, code, filter, count);
	code_energy = speech_dot_product(filtered, filtered, count);
	// The outer parentheses are for the compiler: without them the pushes stand elsewhere.
	target_pitch = (speech_dot_product(target, pitch, count) * 2.0f);
	target_code = (speech_dot_product(target, filtered, count) * 2.0f);
	pitch_code = (speech_dot_product(pitch, filtered, count) * 2.0f);
	best = -3.402823466e+38f;
	for (i = 0; i < k_gain_pairs; i++)
	{
		new_pitch_gain = g_pitch_gains[i];
		new_code_gain = scale * g_code_gain_factors[i];
		value = (target_code - code_energy * new_code_gain - pitch_code * new_pitch_gain) * new_code_gain
			+ (target_pitch - new_pitch_gain * energy) * new_pitch_gain;
		if (value > best)
		{
			best = value;
			best_index = i;
		}
	}
	*pitch_gain = g_pitch_gains[best_index];
	*code_gain = (scale * g_code_gain_factors[best_index]);
	*index = best_index;
	*match = best;
	*factor = g_code_gain_factors[best_index];
}
