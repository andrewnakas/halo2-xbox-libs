// Chat codec: the phases of the harmonics, so that the voice goes on without a jump and does not sound too sharp.
// @flags /O2 /QIf
#include "chat_codec.h"

double atan2(double, double);
void *memset(void *, int, unsigned int);

#define k_half_step_angle 0.00613592332f // pi / 512: half the angle by which a sine of the lowest of 512 frequencies goes on in a sample
#define k_last_frequency 192.0f          // in steps of a spectrum with 512 values: 3000 Hz
#define k_radians_per_random 2.92583624e-09f // 2 pi / 2^31: random_next gives 31 bits
#define k_dispersion 0.318309873f        // radians, 1 / pi
#define k_dispersion_rise 0.015915494f   // a twentieth of it, for each harmonic above 1500 Hz

// Makes the state of harmonics_make_phases. Returns 1 without memory, else 0.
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

// Releases the decoder's saved harmonic phase and spacing if present, leaving the caller's pointer unchanged.
// @retail 0x34ac80
void harmonic_phases_free(s_harmonic_phases **state)
{
	if (*state != 0)
		chat_codec_free(*state, k_chat_memory_phases);
}

// Estimates by how much the phase grows from harmonic to harmonic, from neighbors and next neighbors.
// @retail 0x34aca0
static float harmonics_get_step(int count, const float *cosines, const float *sines)
{
	float imaginary[k_split_harmonics];
	float real[k_split_harmonics];
	float first, second, turns;
	float circle = k_two_pi;
	int i, j, k, n;

	memset(real, 0, sizeof(real));
	memset(imaginary, 0, sizeof(imaginary));
	for (i = 0; i < count; i++)
	{
		for (j = i + 1, k = 1; j < count; j++, k++)
		{
			real[k] += sines[j] * sines[i] + cosines[j] * cosines[i];
			imaginary[k] += sines[j] * cosines[i] - cosines[j] * sines[i];
		}
	}
	first = (float)atan2(imaginary[1], real[1]);
	second = (float)atan2(imaginary[2], real[2]);
	turns = (first * 2.0f - second) * k_turns_per_radian;
	ROUND(n, turns)
	return ((n * circle + second) * 0.5f + first) * 0.5f;
}

// Finds the phase that the harmonics have in common when `step` for each is taken away.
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
		k &= k_circle_mask;
		cosines += g_cosine_table[k] * weights[i];
		sines += g_sine_table[k] * weights[i];
	}
	return (float)atan2(sines, cosines);
}

// Splits the phases of the first eight harmonics into a step from one to the next, a common part and a rest, which stays in
// `phases`. Only for `keep_phase` 0, which the codec does not use.
// @retail 0x34afa0
static void harmonics_split_phases(s_harmonic_phases *state, float *phases, int count, float spacing, int steps, int restart,
	const float *levels, const float *offsets, float *phase, float *offset)
{
	float weights[k_split_harmonics];
	float cosines[k_split_harmonics];
	float sines[k_split_harmonics];
	float frequency, circle, step, common, sum;
	int number, used, i, k;

	// how many of the first eight there are, and how many of them do not lie above k_last_frequency
	if (count < k_split_harmonics)
		number = count;
	else
		number = k_split_harmonics;
	frequency = spacing;
	for (i = 0; i < number; i++)
	{
		if (frequency > k_last_frequency)
			break;
		frequency += spacing;
	}
	used = i;
	// as points on a circle, the loud ones farther out
	for (i = 0; i < number; i++)
	{
		phases[i] -= offsets[i];
		circle = phases[i] * k_circle_per_radian;
		ROUND(k, circle)
		k &= k_circle_mask;
		weights[i] = exp2_fast(levels[i] * 0.25f);
		cosines[i] = g_cosine_table[k] * weights[i];
		sines[i] = g_sine_table[k] * weights[i];
	}
	// the step, the common part, and what is left
	step = harmonics_get_step(used, cosines, sines);
	common = harmonics_get_offset(used, phases, weights, step);
	sum = common;
	for (i = 0; i < number; i++)
	{
		sum += step;
		phases[i] -= sum;
	}
	// after a restart the split goes on where the last frame ended
	if (restart)
	{
		state->phase_change = (spacing + state->spacing) * steps * k_half_step_angle + state->phase - step;
		state->offset_change = state->offset - common;
	}
	common += state->offset_change;
	state->offset = common;
	*phase = step + state->phase_change;
	*offset = common;
}

// Finds the phase of the fundamental at the end of this block (`phase_out`), and the part that all harmonics have in common
// (`offset_out`). The decoder passes 1 for `keep_phase`: the voice goes on without a jump, because the phase grows by the mean of old and
// new frequency for `steps` samples, and the common part stays. `spacing`, the distance of the harmonics in steps of a spectrum with 512
// values, is the new frequency.
// With `keep_phase` 0 both come from `phases`, the phases of the first harmonics, which keep only what is left, see
// harmonics_split_phases; `restart` counts only then.
// @retail 0x34b2c0
void harmonics_make_phases(s_harmonic_phases *state, float *phases, float spacing, const float *levels, const float *offsets, int count,
	float *phase_out, float *offset_out, int keep_phase, int steps, int restart)
{
	float phase, offset, x;
	int turns;

	if (keep_phase == 1)
	{
		offset = state->offset;
		phase = (spacing + state->spacing) * steps * k_half_step_angle + state->phase;
	}
	else
		harmonics_split_phases(state, phases, count, spacing, steps, restart, levels, offsets, &phase, &offset);
	x = phase * k_turns_per_radian;
	ROUND(turns, x)
	phase = phase - turns * k_two_pi;
	*phase_out = phase;
	*offset_out = offset;
	state->spacing = spacing;
	state->phase = phase;
}

// Gives all harmonics from `voiced` on random phases, 0 to 2 pi.
// @retail 0x3671b0
void phases_randomize(float *phases, int total, int voiced, int *seed)
{
	int i;

	for (i = voiced; i < total; i++)
		phases[i] = random_next(seed) * k_radians_per_random;
}

// Adds to the phase of every second harmonic, which makes the pulses less sharp: k_dispersion, and more and more above 1500 Hz.
// The first `regenerated` harmonics stay as they are.
// @retail 0x367490
void phases_disperse(float pitch, float *phases, int regenerated, int count)
{
	float amount = k_dispersion;
	int first = (int)(pitch * (1500.0f / k_chat_codec_rate));     // harmonic
	int i;

	if (first < regenerated)
		amount = (regenerated - first) * k_dispersion_rise + k_dispersion;
	for (i = regenerated; i < count; i++)
	{
		if (i >= first)
			amount += k_dispersion_rise;
		if ((i & 1) == 0)
			phases[i] += amount;
	}
}

// Adds the phase of the voice pulses to each harmonic. Harmonic 1 gets the common offset plus the fundamental phase,
// harmonic 2 gets the offset plus twice that phase, and so on. The first `regenerated` harmonics also get their
// individual residual phases from harmonics_split_phases.
// @retail 0x3675a0
void phases_add_excitation(float fundamental_phase, float common_offset, float *residual_phases, float *phases, int count, int regenerated)
{
	int i;
	float value;

	value = common_offset + fundamental_phase;
	for (i = 0; i < count; i++)
	{
		phases[i] += value;
		value += fundamental_phase;
	}
	for (i = 0; i < regenerated; i++)
		phases[i] += residual_phases[i];
}
