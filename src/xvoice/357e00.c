// Low-rate speech codec: synthesis of 80 samples from the harmonics.
// @flags /O2 /QIf
#include "nelly_lib.h"

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);

float fInvLog2(float value);
void ScaleVector(const float *in, int count, float factor, float *out);
float fSetKLFactor(float pitch, float spacing);
void SetAmpAndPhase(float factor, float spacing, float *levels, float *phases, int count, int voiced, const float *magnitude,
	const float *old_magnitude, const float *phase, const float *old_phase, float position);
void NellyHFRegeneration(void *state, float *phases, float frequency, const float *levels, const float *offsets, int count,
	float *phase_out, float *offset_out, int keep, int steps, int restart);
void ExcitationPhase(float phase, float offset, float *work, float *phases, int count, int regenerated);
void PhaseJitter(float pitch, float *phases, int regenerated, int count);
void AddSubHarmonics(float *amplitudes, float *phases, int count, int total, int parts, int voiced);
void UnvoicedPhase(float *phases, int total, int voiced, int *seed);
void FHTOverlapAdd(float *amplitudes, float spacing, float *phases, int count, int length, float *output, float *from);
void NellyFHTkrnl(const float *amplitudes, const int *phases, int count, float *out, int order, const float *table, const float *sines,
	const float *cosines);
float PolyCycleIntp(float *out, int count, float *cycle, int order, float step, float start);
void OlAdd(const float *a, const float *b, int count, int size, float *out);

extern const float *const data_4652d8;  // sine and cosine, 256 values for a circle
extern const float *const data_4652dc;
extern const float data_43b008[];

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

void NellySWSynth(void *state, int keep, float *output, float *work, float *from, float pitch, float voicing, float *magnitude, float *old_magnitude,
	float *phase, float *old_phase, float position, int restart, int *first)
{
	float amplitudes[100];
	float phases[100];
	float spacing = 512.0f / pitch;
	float limit, edge, step, factor, common, offset;
	int count = (int)(pitch * 0.5f);
	int regenerated, parts, total, voiced, voiced_total, i;

	if (round_to_int(count * spacing) >= 256)
		count--;
	if (count > 100)
		count = 100;
	limit = voicing * 256.0f;
	if (keep == 1)
	{
		regenerated = 0;
		edge = limit;
	}
	else
	{
		regenerated = count;
		if (regenerated >= 8)
			regenerated = 8;
		edge = (regenerated + 0.5f) * spacing;
		edge = edge > limit ? edge : limit;
	}
	if (limit < 256.0f)
		parts = 100 / count;
	else
		parts = 1;
	total = parts * count;
	step = spacing / parts;
	voiced = (int)(edge * pitch * 0.001953125f);
	voiced_total = voiced * parts;
	factor = fSetKLFactor(pitch, step);
	SetAmpAndPhase(factor, spacing, amplitudes, phases, count, voiced, magnitude, old_magnitude, phase, old_phase, position);
	NellyHFRegeneration(state, work, spacing, amplitudes, phases, count, &common, &offset, keep, 80, restart);
	ExcitationPhase(common, offset, work, phases, count, regenerated);
	PhaseJitter(pitch, phases, regenerated, count);
	for (i = 0; i < count; i++)
		amplitudes[i] = fInvLog2(amplitudes[i]);
	AddSubHarmonics(amplitudes, phases, count, total, parts, voiced);
	UnvoicedPhase(phases, total, voiced_total, first);
	FHTOverlapAdd(amplitudes, step, phases, total, 80, output, from);
}

// phases as indices into a circle of 256
static void function_358090(const float *phases, int *indices, int count)
{
	int i;

	for (i = 0; i < count; i++)
		indices[i] = round_to_int((phases[i] + 1.57079637f) * 40.7436638f) & 0xff;
}

static void function_3580e0(float *amplitudes, int count)
{
	float sum = 0.0f;
	float factor = 1.0f;
	int i;

	for (i = 0; i < count; i++)
		sum += amplitudes[i];
	if (sum > 32767.0f)
		factor = 32767.0f / sum;
	ScaleVector(amplitudes, count, factor, amplitudes);
}

static void function_358160(const float *phases, int count, int length, float spacing, const float *amplitudes, float *out)
{
	int indices[101];
	float cycle[259];
	float step;

	function_358090(phases, indices, count);
	NellyFHTkrnl(amplitudes, indices, count, cycle, 8, data_43b008, data_4652d8, data_4652dc);
	step = spacing * 0.001953125f;
	PolyCycleIntp(out, length, cycle, 8, step * 256.0f, -(length >> 1) * step);
}

void FHTOverlapAdd(float *amplitudes, float spacing, float *phases, int count, int length, float *output, float *from)
{
	float buffer[160];
	int size = length * 2;

	memset(buffer, 0, size * sizeof(float));
	function_3580e0(amplitudes, count);
	function_358160(phases, count, size, spacing, amplitudes, buffer);
	memset(output, 0, length * sizeof(float));
	OlAdd(from, buffer, (short)length, (short)length, output);
	memcpy(from, buffer + length, length * sizeof(float));
}
