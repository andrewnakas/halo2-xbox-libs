// Chat codec: the synthesis. decoder_synthesize_halves makes two blocks of 80 samples; for each harmonics_synthesize finds level and phase
// of every harmonic and adds them up.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);

#define k_loudest_sample 32767.0f

extern const float g_cycle_correction[];         // levels for the interpolation in cycle_resample
extern const float g_unvoiced_levels[6];
extern const float g_unvoiced_level_pitches[5];

// Makes 80 samples twice: the first ones with the first half of the frame, half way between the levels of the last frame and its own,
// the others with its second half. The second half of the last frame would be used only at a position that does not happen. `count`
// grows by the samples made.
// @retail 0x34b4e0
void decoder_synthesize_halves(s_decoder_state *decoder, s_frame_parameters *params, float *output, float *magnitude, float *phase,
	int *count)
{
	float *out = output;
	float work[8];
	float position;
	float length = decoder->time_scale * k_chat_codec_frame;
	int restart = 0;
	int i;

	for (i = 0; i < 2; i++)
	{
		int begins = 0;

		if (decoder->position <= length)
		{
			s_half_frame *half;
			int *counts;

			position = decoder->position / length;
			if (position < 0.25f)
			{
				half = (s_half_frame *)decoder->last_half;
				counts = &decoder->last_block_counts[0];
			}
			else
			{
				if (position < 0.75f)
				{
					half = (s_half_frame *)&params->first_pitch;
					counts = &decoder->last_block_counts[1];
				}
				else
				{
					half = (s_half_frame *)&params->pitch;
					counts = &decoder->block_counts[0];
				}
				restart = decoder->restarts_phases;
			}
			counts[1]++;
			if (restart > 0)
			{
				begins = 1;
				decoder->restarts_phases = 0;
			}
			harmonics_synthesize(decoder->phases, 1, out, work, decoder->overlap, half->pitch, half->voicing[0], magnitude, decoder->last_levels,
				phase, decoder->last_phases, position, begins, &decoder->seed);
			out += k_chat_codec_block;
			*count += k_chat_codec_block;
			decoder->position += k_chat_codec_block;
		}
	}
	if (decoder->position > length)
	{
		decoder->needs_frame = 1;
		decoder->position -= length;
	}
}

// Makes 80 samples as a sum of all harmonics of the pitch. Above the part that `voicing` calls voiced each harmonic becomes a
// group of neighbours with random phases.
// @retail 0x357e00
void harmonics_synthesize(s_harmonic_phases *state, int keep, float *output, float *work, float *from, float pitch, float voicing,
	float *magnitude, float *old_magnitude, float *phase, float *old_phase, float position, int restart, int *seed)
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
	factor = unvoiced_get_level(pitch, step);
	harmonics_get_levels(factor, spacing, amplitudes, phases, count, voiced, magnitude, old_magnitude, phase, old_phase, position);
	harmonics_make_phases(state, work, spacing, amplitudes, phases, count, &common, &offset, keep, k_chat_codec_block, restart);
	phases_add_excitation(common, offset, work, phases, count, regenerated);
	phases_disperse(pitch, phases, regenerated, count);
	for (i = 0; i < count; i++)
		amplitudes[i] = exp2_fast(amplitudes[i]);
	harmonics_split(amplitudes, phases, count, total, parts, voiced);
	phases_randomize(phases, total, voiced_total, seed);
	harmonics_overlap_add(amplitudes, step, phases, total, k_chat_codec_block, output, from);
}

// Phases as places in a circle of 256.
// @retail 0x358090
static void phases_to_indices(const float *phases, int *indices, int count)
{
	int i;

	for (i = 0; i < count; i++)
		indices[i] = round_to_int((phases[i] + 1.57079637f) * 40.7436638f) & 0xff;
}

// Makes the levels smaller if their sum could be too loud for 16 bits.
// @retail 0x3580e0
static void harmonics_limit(float *amplitudes, int count)
{
	float sum = 0.0f;
	float factor = 1.0f;
	int i;

	for (i = 0; i < count; i++)
		sum += amplitudes[i];
	if (sum > k_loudest_sample)
		factor = k_loudest_sample / sum;
	vector_scale(amplitudes, count, factor, amplitudes);
}

// Makes one period of the voice with 256 samples and reads it with the right speed.
// @retail 0x358160
static void harmonics_make_cycle(const float *phases, int count, int length, float spacing, const float *amplitudes, float *out)
{
	int indices[101];
	float cycle[259];
	float step;

	phases_to_indices(phases, indices, count);
	cycle_from_harmonics(amplitudes, indices, count, cycle, 8, g_cycle_correction, g_sine_table, g_cosine_table);
	step = spacing * 0.001953125f;
	cycle_resample(out, length, cycle, 8, step * 256.0f, -(length >> 1) * step);
}

// Makes twice the samples that are needed: the first half is faded in over what the last call has left in `from`, the second
// half is left there.
// @retail 0x3581f0
void harmonics_overlap_add(float *amplitudes, float spacing, float *phases, int count, int length, float *output, float *from)
{
	float buffer[160];
	int size = length * 2;

	memset(buffer, 0, size * sizeof(float));
	harmonics_limit(amplitudes, count);
	harmonics_make_cycle(phases, count, size, spacing, amplitudes, buffer);
	memset(output, 0, length * sizeof(float));
	overlap_add(from, buffer, (short)length, (short)length, output);
	memcpy(from, buffer + length, length * sizeof(float));
}

// Level and phase of each harmonic, between those of the last and of this frame by `position`. The unvoiced ones are multiplied
// by 2^`factor`.
// @retail 0x3671f0
void harmonics_get_levels(float factor, float spacing, float *levels, float *phases, int count, int voiced, float *magnitude,
	const float *old_magnitude, float *phase, const float *old_phase, float position)
{
	float frequency = spacing;
	float place, before, now;
	int i, index;

	magnitude[64] = magnitude[63];
	phase[64] = phase[63];
	for (i = 0; i < count; i++)
	{
		place = frequency_warp(frequency) * 0.25f;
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

// Puts `parts` neighbours in place of each harmonic: for a voiced one only one of them sounds.
// @retail 0x367350
void harmonics_split(float *amplitudes, float *phases, int count, int total, int parts, int voiced)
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

// By how much, as a binary logarithm, the levels of unvoiced harmonics must be changed for their distance and pitch.
// @retail 0x3676b0
float unvoiced_get_level(float pitch, float spacing)
{
	int i;

	for (i = 0; i < 5; i++)
	{
		if (pitch > g_unvoiced_level_pitches[i])
			break;
	}
	return log2_fast(spacing) * 0.5f + g_unvoiced_levels[i] - 5.045318604f;
}
