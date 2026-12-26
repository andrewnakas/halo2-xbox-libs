// Low-rate speech codec, synthesis: search for the pitch that fits the peaks, levels and phases of the harmonics, overlapping of two blocks,
// one cycle of the voice from its spectrum and its resampling.
// @flags /O2 /QIf
#include "nelly_lib.h"

void *memset(void *, int, unsigned int);

float fLog2(float value);
float CalcWarpedFreq(float frequency);
int NuRand(int *seed);
void ippNellyRealInverseFft(float *data, int order, int scale);

extern const float *const data_4652dc;  // cosine, 256 values for a circle
extern const float data_43b4c0[6];
extern const float data_43b4d8[5];
extern const float data_43b4f0[64][4];  // interpolation, four values for each of 64 positions

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

void corrfunc(float step, float low, float high, float *best, int count, const float *heights, float total, const int *frequencies, float *pitch)
{
	float sum;
	int factor, i;

	for (; low <= high; low += step)
	{
		factor = round_to_int(low * 4096.0f);
		sum = total;
		for (i = 0; i < count; i++)
			sum += data_4652dc[(dword)(frequencies[i] * factor + 0x800000) >> 24] * heights[i];
		if (sum > *best)
		{
			*best = sum;
			*pitch = low;
		}
	}
}

float fQuadRoot(float value)
{
	float factor = 1.0f;

	value += 1e-07f;
	while (value < 0.1f)
	{
		value *= 10.0f;
		factor *= 0.562341332f;
	}
	return ((1.000097156f - value * 0.480156243f) * value + 0.464491546f) * factor;
}

void UnvoicedPhase(float *phases, int total, int voiced, int *seed)
{
	int i;

	for (i = voiced; i < total; i++)
		phases[i] = NuRand(seed) * 2.92583624e-09f;
}

void SetAmpAndPhase(float factor, float spacing, float *levels, float *phases, int count, int voiced, float *magnitude,
	const float *old_magnitude, float *phase, const float *old_phase, float position)
{
	float frequency = spacing;
	float place, before, now;
	int i, index;

	magnitude[64] = magnitude[63];
	phase[64] = phase[63];
	for (i = 0; i < count; i++)
	{
		place = CalcWarpedFreq(frequency) * 0.25f;
		frequency += spacing;
		index = (int)place;
		place -= index;
		before = (old_magnitude[index + 1] - old_magnitude[index]) * place + old_magnitude[index];
		now = (magnitude[index + 1] - magnitude[index]) * place + magnitude[index];
		levels[i] = (now - before) * position + before;
		before = (old_phase[index + 1] - old_phase[index]) * place + old_phase[index];
		now = (phase[index + 1] - phase[index]) * place + phase[index];
		phases[i] = (now - before) * position + before;
	}
	for (i = voiced; i < count; i++)
		levels[i] += factor;
}

void AddSubHarmonics(float *amplitudes, float *phases, int count, int total, int parts, int voiced)
{
	int to = total - 1;
	int i, j;

	for (i = count - 1; i >= voiced; i--)
	{
		for (j = 0; j < parts; j++)
		{
			amplitudes[to] = amplitudes[i];
			phases[to] = phases[i];
			to--;
		}
	}
	for (; i >= 0; i--)
	{
		amplitudes[to] = amplitudes[i];
		phases[to] = phases[i];
		to--;
		for (j = 1; j < parts; j++)
		{
			amplitudes[to] = 0.0f;
			phases[to] = 0.0f;
			to--;
		}
	}
}

void PhaseJitter(float pitch, float *phases, int regenerated, int count)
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

void ExcitationPhase(float step, float phase, float *work, float *phases, int count, int regenerated)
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

float fSetKLFactor(float pitch, float spacing)
{
	int i;

	for (i = 0; i < 5; i++)
	{
		if (pitch > data_43b4d8[i])
			break;
	}
	return fLog2(spacing) * 0.5f + data_43b4c0[i] - 5.045318604f;
}

void OlAdd(const float *a, const float *b, int count, int size, float *out)
{
	int rest = size - count;
	int i;
	float step, up, down;

	if (rest & 1)
		*out++ += *a++;
	rest >>= 1;
	for (i = rest; i > 0; i--)
		*out++ += *a++;
	step = count > 0 ? 1.0f / count : 0.0f;
	up = 0.0f;
	down = 1.0f;
	for (i = count; i > 0; i--)
	{
		*out++ += (*a++ * down) + (*b++ * up);
		up += step;
		down -= step;
	}
	for (i = rest; i > 0; i--)
		*out++ += *b++;
}

float PolyCycleIntp(float *out, int count, float *cycle, int order, float step, float start)
{
	int size = 1 << order;
	int mask = (1 << (order + 16)) - 1;
	int increment, position;
	float value;
	const float *from, *factors;

	cycle[size] = cycle[0];
	cycle[size + 1] = cycle[1];
	cycle[size + 2] = cycle[2];
	cycle[-1] = cycle[size - 1];
	increment = (int)(step * 65536.0f);
	position = (int)(size * start * 65536.0f) & mask;
	while (count-- > 0)
	{
		factors = data_43b4f0[(position >> 10) & 63];
		from = cycle + (position >> 16) - 1;
		value = (float)(*from++ * *factors++);
		value += (float)(*from++ * *factors++);
		*out++ = (value + (float)(from[0] * factors[0])) + (float)(from[1] * factors[1]);
		position = (position + increment) & mask;
	}
	return (position >> order) * 1.52587891e-05f;
}

void NellyFHTkrnl(const float *amplitudes, const int *phases, int count, float *out, int order, const float *table, const float *sines,
	const float *cosines)
{
	int size = 1 << order;
	int i, j;
	float value;

	memset(out, 0, (size + 2) * sizeof(float));
	for (i = 0, j = 2; i < count; i++, j += 2)
	{
		value = amplitudes[i] * table[i];
		out[j] = value * sines[phases[i]];
		out[j + 1] = -(value * cosines[phases[i]]);
	}
	ippNellyRealInverseFft(out, order, 8);
}
