// Chat codec: finds where the voice changes near the middle of the analysis window (onset_find), and tells how far the window
// should move away from there.
// @flags /O2 /QIf
#include "chat_codec.h"

double fabs(double);
void *memset(void *, int, unsigned int);

#define k_new_share 0.031005859f         // of each pair of samples in the smoothed energy and correlation
#define k_old_share 0.968994141f         // 1 - k_new_share
#define k_least_change 0.16f             // a smaller change does not count
#define k_least_distance 10              // samples between the change of the last frame and that of this one
#define k_most_shift 40                  // samples

// Finds where the voice changes most in the 160 samples around the middle of the window, which lies `offset` before the
// newest one. Returns by how many samples the window of `count` should be moved away from there, so that it covers as little
// as possible of the other side: -40 to 40, a positive number means to an earlier place. What counts is how much two
// neighboring samples resemble each other, compared with the last four pairs. Returns 0 if no change is large enough
// (k_least_change) and far enough behind that of the last frame (k_least_distance). `samples` is work space for 161 values.
// @retail 0x3488c0
int onset_find(s_onset_finder *state, s_sample_ring *buffer, int offset, int count, float *samples)
{
	float *energies = state->energy;
	float *correlations = state->correlation;
	int index = state->index;
	float energy = energies[index];
	float correlation = correlations[index];
	float energy_sum = state->energy_sum;
	int best = 0;
	int earliest = state->best - (k_chat_codec_frame - k_least_distance); // k_least_distance samples after the change of the last frame
	float correlation_sum = state->correlation_sum;
	float best_level = 1.0f;
	float best_change = k_least_change;
	int i, shift;
	float exact_shift;

	sample_ring_get(buffer, offset, k_chat_codec_frame + 1, samples);

	for (i = 0; i < k_chat_codec_frame; i += 2)
	{
		float change, level, current_change_scaled, best_change_scaled, scaled;

		index = (index + 1) % 4;
		scaled = samples[0] * k_new_share;
		energy = scaled * samples[0] + energy * k_old_share;
		correlation = scaled * samples[1] + correlation * k_old_share;
		// change / level is how far correlation / energy is from the same quotient of the last four pairs
		change = (float)fabs(energy_sum * correlation - correlation_sum * energy);
		level = energy_sum * energy;
		energy_sum = energy_sum + energy - energies[index];
		correlation_sum = correlation_sum + correlation - correlations[index];
		energies[index] = energy;
		correlations[index] = correlation;
		if (i >= earliest)
		{
			// change / level > best_change / best_level, without the divisions; positive numbers compare as their bits do
			current_change_scaled = change * best_level;
			best_change_scaled = best_change * level;
			if (*(int *)&current_change_scaled > *(int *)&best_change_scaled)
			{
				best_level = level;
				best = i;
				best_change = change;
			}
		}
		samples += 2;
	}
	state->energy_sum = energy_sum;
	state->index = index;
	state->correlation_sum = correlation_sum;
	state->best = best;

	// the nearer the change lies to the middle, the further the window moves
	if (best > k_chat_codec_block)
	{
		exact_shift = (float)(offset - (count >> 1)) * (k_chat_codec_frame - best) * (1.0f / k_chat_codec_block);
		ROUND(shift, exact_shift)
		if (shift > k_most_shift)
			shift = k_most_shift;
	}
	else
	{
		exact_shift = (offset - (count >> 1)) * best * (1.0f / k_chat_codec_block);
		ROUND(shift, exact_shift)
		shift = -shift;
		if (shift < -k_most_shift)
			shift = -k_most_shift;
	}
	return shift;
}

// Makes the state of onset_find. Returns 1 without memory, else 0.
// @retail 0x348a80
short onset_finder_create(s_onset_finder **out)
{
	s_onset_finder *state = chat_codec_allocate(sizeof(s_onset_finder), k_chat_memory_onset);

	*out = state;
	if (state == 0)
		return 1;
	state->best = 0;
	state->energy_sum = 0.0f;
	state->correlation_sum = 0.0f;
	state->index = 0;
	memset(state->energy, 0, sizeof(state->energy));
	memset(state->correlation, 0, sizeof(state->correlation));
	return 0;
}

// Frees the state that tracks changes in speech energy and correlation, leaving the caller's pointer unchanged.
// @retail 0x348ad0
short onset_finder_free(s_onset_finder **state)
{
	if (*state != 0)
		chat_codec_free(*state, k_chat_memory_onset);
	return 0;
}
