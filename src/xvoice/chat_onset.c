// Chat codec: finds where the voice changes near the middle of the analysis window, and moves the window away from there.
// @flags /O2 /QIf
#include "chat_codec.h"

double fabs(double);
void *memset(void *, int, unsigned int);

// Finds where the voice changes most in the 160 samples around the middle of the window, which lies `offset` before the newest one, by
// comparing neighbouring samples. Returns by how many samples the window of `count` should be moved so that it does not cover both
// sides, -40 to 40; a positive number means to an earlier place. `samples` is work space for 161 values.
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
	int last = state->best - 150;
	float correlation_sum = state->correlation_sum;
	float best_level = 1.0f;
	float best_change = 0.16f;
	int i, shift;
	float x;

	sample_ring_get(buffer, offset, 161, samples);

	for (i = 0; i < 160; i += 2)
	{
		float change, level, a, b, scaled;

		index = (index + 1) % 4;
		scaled = samples[0] * 0.031005859f;
		energy = scaled * samples[0] + energy * 0.968994141f;
		correlation = scaled * samples[1] + correlation * 0.968994141f;
		change = (float)fabs(energy_sum * correlation - correlation_sum * energy);
		level = energy_sum * energy;
		energy_sum = energy_sum + energy - energies[index];
		correlation_sum = correlation_sum + correlation - correlations[index];
		energies[index] = energy;
		correlations[index] = correlation;
		if (i >= last)
		{
			a = change * best_level;
			b = best_change * level;
			if (*(int *)&a > *(int *)&b)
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

	if (best > 80)
	{
		x = (float)(offset - (count >> 1)) * (160 - best) * 0.0125f;
		ROUND(shift, x)
		if (shift > 40)
			shift = 40;
	}
	else
	{
		x = (offset - (count >> 1)) * best * 0.0125f;
		ROUND(shift, x)
		shift = -shift;
		if (shift < -40)
			shift = -40;
	}
	return shift;
}

// Makes the state of onset_find. 1 without memory.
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

// Frees it. Returns 0.
// @retail 0x348ad0
short onset_finder_free(s_onset_finder **state)
{
	if (*state != 0)
		chat_codec_free(*state, k_chat_memory_onset);
	return 0;
}
