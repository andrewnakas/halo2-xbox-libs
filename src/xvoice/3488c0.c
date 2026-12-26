// Low-rate speech codec: finds where speech starts in the next samples and moves the analysis window there.
// @flags /O2 /QIf
#include "nelly_lib.h"

double fabs(double);
void *memset(void *, int, unsigned int);

typedef struct                  // 0x30 bytes
{
	float energy[4];             // 0x0   smoothed, of the last four pairs of samples
	float correlation[4];        // 0x10
	float energy_sum;            // 0x20
	float correlation_sum;       // 0x24
	int index;                   // 0x28
	int best;                    // 0x2c
} s_onset;

void GetFrameSpCBM(s_circular_buffer *buffer, int offset, int count, float *samples);

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

int EstOnset(s_onset *state, s_circular_buffer *buffer, int offset, int count, float *samples)
{
	int index = state->index;
	float energy = state->energy[index];
	float correlation = state->correlation[index];
	float energy_sum = state->energy_sum;
	float correlation_sum = state->correlation_sum;
	int last = state->best - 150;
	int best = 0;
	float best_change = 0.16f;
	float best_level = 1.0f;
	int i, shift;

	GetFrameSpCBM(buffer, offset, 161, samples);

	for (i = 0; i < 160; i += 2)
	{
		float change, level, a, b, scaled;

		index = (index + 1) % 4;
		scaled = samples[0] * 0.031005859f;
		energy = scaled * samples[0] + energy * 0.968994141f;
		correlation = scaled * samples[1] + correlation * 0.968994141f;
		change = (float)fabs(energy_sum * correlation - correlation_sum * energy);
		level = energy_sum * energy;
		energy_sum = energy_sum + energy - state->energy[index];
		correlation_sum = correlation_sum + correlation - state->correlation[index];
		state->energy[index] = energy;
		state->correlation[index] = correlation;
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
		shift = round_to_int((float)(offset - (count >> 1)) * (160 - best) * 0.0125f);
		if (shift > 40)
			shift = 40;
	}
	else
	{
		shift = -round_to_int((offset - (count >> 1)) * best * 0.0125f);
		if (shift < -40)
			shift = -40;
	}
	return shift;
}

short NellyInitEstOnset(s_onset **out)
{
	s_onset *state = NCISysAlloc(sizeof(s_onset), 0x800a);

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

short NellyFreeEstOnset(s_onset **state)
{
	if (*state != 0)
		NCISysFree(*state, 0x800a);
	return 0;
}
