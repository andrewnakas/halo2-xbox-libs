// Low-rate speech codec: phases of the harmonics in the decoder.
// @flags /O2 /QIf
#include "nelly_lib.h"

double atan2(double, double);
void *memset(void *, int, unsigned int);

float fInvLog2(float value);

typedef struct                  // 0x14 bytes
{
	float phase;                 // 0x0   of the last frame
	float offset;                // 0x4
	float offset_change;         // 0x8
	float phase_change;          // 0xc
	float frequency;             // 0x10
} s_harmonics;

extern const float *const data_4652d8;  // sine and cosine, 256 values for a circle
extern const float *const data_4652dc;

// to the nearest integer
#define ROUND(to, from) \
	__asm fld from \
	__asm fistp to

short NellyInitHFRegen(s_harmonics **out)
{
	short result = 0;
	s_harmonics *state = NCISysAlloc(sizeof(s_harmonics), 0x800d);

	*out = state;
	if (state == 0)
		result = 1;
	else
		state->frequency = 5.0f;
	return result;
}

void NellyFreeHFRegen(s_harmonics **state)
{
	if (*state != 0)
		NCISysFree(*state, 0x800d);
}

// the step of the phase from harmonic to harmonic
static float function_34aca0(int count, const float *x, const float *y)
{
	float imaginary[8];
	float real[8];
	float first, second, turns;
	float circle = 6.283185482f;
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
	turns = (first * 2.0f - second) * 0.159154937f;
	ROUND(n, turns)
	return ((n * circle + second) * 0.5f + first) * 0.5f;
}

// the phase they have in common
static float function_34af00(int count, const float *phases, const float *weights, float step)
{
	float cosines = 0.0f;
	float sines = 0.0f;
	float phase = 0.0f;
	float x;
	int i, k;

	for (i = 0; i < count; i++)
	{
		phase += step;
		x = (phases[i] - phase) * 40.743663788f;
		ROUND(k, x)
		k &= 0xff;
		cosines += data_4652dc[k] * weights[i];
		sines += data_4652d8[k] * weights[i];
	}
	return (float)atan2(sines, cosines);
}

static void function_34afa0(s_harmonics *state, float *phases, int count, float frequency, int steps, int restart, const float *levels,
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
		f = phases[i] * 40.743663788f;
		ROUND(k, f)
		k &= 0xff;
		weights[i] = fInvLog2(levels[i] * 0.25f);
		x[i] = data_4652dc[k] * weights[i];
		y[i] = data_4652d8[k] * weights[i];
	}
	step = function_34aca0(used, x, y);
	common = function_34af00(used, phases, weights, step);
	sum = common;
	for (i = 0; i < number; i++)
	{
		sum += step;
		phases[i] -= sum;
	}
	if (restart)
	{
		state->phase_change = (frequency + state->frequency) * steps * 0.00613592332f + state->phase - step;
		state->offset_change = state->offset - common;
	}
	common += state->offset_change;
	state->offset = common;
	*phase = step + state->phase_change;
	*offset = common;
}

void NellyHFRegeneration(s_harmonics *state, float *phases, float frequency, const float *levels, const float *offsets, int count,
	float *phase_out, float *offset_out, int keep, int steps, int restart)
{
	float phase, offset, x;
	int turns;

	if (keep == 1)
	{
		offset = state->offset;
		phase = (frequency + state->frequency) * steps * 0.00613592332f + state->phase;
	}
	else
		function_34afa0(state, phases, count, frequency, steps, restart, levels, offsets, &phase, &offset);
	x = phase * 0.159154937f;
	ROUND(turns, x)
	phase = phase - turns * 6.283185482f;
	*phase_out = phase;
	*offset_out = offset;
	state->frequency = frequency;
	state->phase = phase;
}
