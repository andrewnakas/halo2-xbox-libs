// Chat codec: the phases of the harmonics, so that the voice goes on without a jump and does not sound too sharp.
// @flags /O2 /QIf
#include "chat_codec.h"

double atan2(double, double);
void *memset(void *, int, unsigned int);

// Makes the state of harmonics_make_phases. 1 without memory.
// @retail 0x34ac50
short harmonic_phases_create(s_harmonic_phases **out)
{
	short result = 0;
	s_harmonic_phases *state = chat_codec_allocate(sizeof(s_harmonic_phases), k_chat_memory_phases);

	*out = state;
	if (state == 0)
		result = 1;
	else
		state->spacing = 5.0f;
	return result;
}

// Frees it.
// @retail 0x34ac80
void harmonic_phases_free(s_harmonic_phases **state)
{
	if (*state != 0)
		chat_codec_free(*state, k_chat_memory_phases);
}

// By how much the phase grows from harmonic to harmonic, estimated from neighbours and next neighbours.
// @retail 0x34aca0
static float harmonics_get_step(int count, const float *x, const float *y)
{
	float imaginary[8];
	float real[8];
	float first, second, turns;
	float circle = k_two_pi;
	int i, j, k, n;

	memset(real, 0, sizeof(real));
	memset(imaginary, 0, sizeof(imaginary));
	for (i = 0; i < count; i++)
	{
		for (j = i + 1, k = 1; j < count; j++, k++)
		{
			real[k] += y[j] * y[i] + x[j] * x[i];
			imaginary[k] += y[j] * x[i] - x[j] * y[i];
		}
	}
	first = (float)atan2(imaginary[1], real[1]);
	second = (float)atan2(imaginary[2], real[2]);
	turns = (first * 2.0f - second) * k_turns_per_radian;
	ROUND(n, turns)
	return ((n * circle + second) * 0.5f + first) * 0.5f;
}

// The phase that the harmonics have in common when `step` for each is taken away.
// @retail 0x34af00
static float harmonics_get_offset(int count, const float *phases, const float *weights, float step)
{
	float cosines = 0.0f;
	float sines = 0.0f;
	float phase = 0.0f;
	float x;
	int i, k;

	for (i = 0; i < count; i++)
	{
		phase += step;
		x = (phases[i] - phase) * k_circle_per_radian;
		ROUND(k, x)
		k &= 0xff;
		cosines += g_cosine_table[k] * weights[i];
		sines += g_sine_table[k] * weights[i];
	}
	return (float)atan2(sines, cosines);
}

// Splits the phases of the first eight harmonics into a step, a common part and a rest. Only for `keep` 0, which the codec does
// not use.
// @retail 0x34afa0
static void harmonics_split_phases(s_harmonic_phases *state, float *phases, int count, float frequency, int steps, int restart,
	const float *levels,
	const float *offsets, float *phase, float *offset)
{
	float weights[8];
	float x[8];
	float y[8];
	float f, step, common, sum;
	int number, used, i, k;

	if (count < 8)
		number = count;
	else
		number = 8;
	used = 0;
	f = frequency;
	for (i = 0; i < number; i++)
	{
		if (f > 192.0f)
			break;
		f += frequency;
	}
	used = i;
	for (i = 0; i < number; i++)
	{
		phases[i] -= offsets[i];
		f = phases[i] * k_circle_per_radian;
		ROUND(k, f)
		k &= 0xff;
		weights[i] = exp2_fast(levels[i] * 0.25f);
		x[i] = g_cosine_table[k] * weights[i];
		y[i] = g_sine_table[k] * weights[i];
	}
	step = harmonics_get_step(used, x, y);
	common = harmonics_get_offset(used, phases, weights, step);
	sum = common;
	for (i = 0; i < number; i++)
	{
		sum += step;
		phases[i] -= sum;
	}
	if (restart)
	{
		state->phase_change = (frequency + state->spacing) * steps * 0.00613592332f + state->phase - step;
		state->offset_change = state->offset - common;
	}
	common += state->offset_change;
	state->offset = common;
	*phase = step + state->phase_change;
	*offset = common;
}

// The phase of the fundamental at the end of this block, so that it goes on without a jump: the mean of old and new frequency
// times `steps` samples.
// @retail 0x34b2c0
void harmonics_make_phases(s_harmonic_phases *state, float *phases, float frequency, const float *levels, const float *offsets, int count,
	float *phase_out, float *offset_out, int keep, int steps, int restart)
{
	float phase, offset, x;
	int turns;

	if (keep == 1)
	{
		offset = state->offset;
		phase = (frequency + state->spacing) * steps * 0.00613592332f + state->phase;
	}
	else
		harmonics_split_phases(state, phases, count, frequency, steps, restart, levels, offsets, &phase, &offset);
	x = phase * k_turns_per_radian;
	ROUND(turns, x)
	phase = phase - turns * k_two_pi;
	*phase_out = phase;
	*offset_out = offset;
	state->spacing = frequency;
	state->phase = phase;
}

// Gives all harmonics from `voiced` on random phases, 0 to 2 pi.
// @retail 0x3671b0
void phases_randomize(float *phases, int total, int voiced, int *seed)
{
	int i;

	for (i = voiced; i < total; i++)
		phases[i] = random_next(seed) * 2.92583624e-09f;
}

// Adds to the phase of every second harmonic, which makes the pulses less sharp: 0.32 radians, and more and more above 1500 Hz.
// @retail 0x367490
void phases_disperse(float pitch, float *phases, int regenerated, int count)
{
	float amount = 0.318309873f;
	int first = (int)(pitch * 0.1875f);
	int i;

	if (first < regenerated)
		amount = (regenerated - first) * 0.015915494f + 0.318309873f;
	for (i = regenerated; i < count; i++)
	{
		if (i >= first)
			amount += 0.015915494f;
		if ((i & 1) == 0)
			phases[i] += amount;
	}
}

// Adds the phase of the pulses, which grows by `step` with each harmonic.
// @retail 0x3675a0
void phases_add_excitation(float step, float phase, float *work, float *phases, int count, int regenerated)
{
	int i;
	float value;

	value = phase + step;
	for (i = 0; i < count; i++)
	{
		phases[i] += value;
		value += step;
	}
	for (i = 0; i < regenerated; i++)
		phases[i] += work[i];
}
