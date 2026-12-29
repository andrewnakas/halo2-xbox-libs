// Finds and codes the gains of the excitation: begin with gain_quantize_pair for speech with pitch.
// @flags /O1 /Oi
#include "wmav_lib.h"

double log10(double);

void convolve_sparse(float *out, const float *a, const float *b, short count);
float speech_dot_product(const float *a, const float *b, short count);


extern const float g_unvoiced_gain_limits[];        // borders between the gains of the table below
extern const float g_unvoiced_gains[];
extern const float g_silence_level_limits[];
extern const float g_silence_levels[];              // the decimal logarithms of g_silence_gains
extern const float g_silence_gains[];
extern const float g_code_gain_factors[];           // pairs with one index: the factor of the code vector's gain, the gain of the pitch part
extern const float g_pitch_gains[];

// Computes the best gain of the pitch part, limited to 0 to 1.36, from its product with the target (`cross`) and its energy.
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

// Replaces a value by the nearest entry of a table and gives its index. `limits` has the borders between the entries, which
// are searched by halving, so `count` must be a power of two.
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

// Codes the gain of the noise of a silent part, by its logarithm. `gain` becomes the value that the decoder will have.
// @retail 0x358b99
void gain_quantize_silence(float *gain, short *index)
{
	float level = (float)log10(*gain);

	gain_quantize(g_silence_levels, g_silence_level_limits, k_silence_gains, &level, index);
	*gain = g_silence_gains[*index];
}

// Codes the gain of the noise of an unvoiced part. `gain` becomes the value that the decoder will have.
// @retail 0x358bdb
void gain_quantize_unvoiced(float *gain, short *index)
{
	gain_quantize(g_unvoiced_gains, g_unvoiced_gain_limits, k_unvoiced_gains, gain, index);
}

// Codes the gains of the pitch part and of the code vector together: finds the one of 128 pairs that leaves the least of the
// target. `pitch` is the pitch part behind the filter and `energy` its energy, `impulse` the response of the filter, `code`
// the code vector in front of it, `scale` the predicted gain of the code vector.
// It gives both gains, the index for the packet, how much of the target's energy they take away (`match`), and the factor
// from which the next gains are predicted.
// @retail 0x358bf8
void gain_quantize_pair(float energy, const float *pitch, const float *impulse, const float *target, const float *code, short count,
	float *pitch_gain, float *code_gain, short *index, float *match, float scale, float *factor)
{
	float filtered[k_most_frame_samples];
	float code_energy, target_pitch, target_code, pitch_code, best, value, new_pitch_gain, new_code_gain;
	short i, best_index = 0;

	convolve_sparse(filtered, impulse, code, count);
	code_energy = speech_dot_product(filtered, filtered, count);
	// The outer parentheses are for the compiler: without them the pushes stand elsewhere.
	target_pitch = (speech_dot_product(target, pitch, count) * 2.0f);
	target_code = (speech_dot_product(target, filtered, count) * 2.0f);
	pitch_code = (speech_dot_product(pitch, filtered, count) * 2.0f);
	best = k_lowest_float;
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
