// Chat codec: the synthesis. decoder_synthesize_halves makes two blocks of 80 samples; for each harmonics_synthesize finds level and phase
// of every harmonic and adds them up.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);

#define k_loudest_sample 32767.0f
#define k_max_harmonics 100              // sines that are added up at most
#define k_cycle_order 8                  // the period that they make has 2^8 = 256 samples
#define k_cycle_size 256
#define k_quarter_circle 1.57079637f     // radians
#define k_unvoiced_level_offset 5.045318604f    // a binary logarithm, see unvoiced_get_level; where the number comes from is not known

extern const float g_cycle_correction[];         // for cycle_from_harmonics, see there
extern const float g_unvoiced_levels[6];         // binary logarithms: one above each of the borders below, and one for the rest
extern const float g_unvoiced_level_pitches[5];  // samples, from long to short

// Makes two blocks of 80 samples and adds the number of samples to `count`. A block ends at the half or at the end of the frame: the
// first one has pitch and voicing of the frame's first half, and levels half way between those of the last frame and of this one;
// the second one has the second half and the levels of this frame. A block that ends in the first quarter would have the second
// half of the last frame; that does not happen.
// @retail 0x34b4e0
void decoder_synthesize_halves(s_decoder_state *decoder, s_frame_parameters *params, float *output, float *levels, float *phases,
	int *count)
{
	float *out = output;
	float work[k_split_harmonics];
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
			int *before_count;         // the count of the block's half stands behind this one: the four of last_block_counts and block_counts
			                           // lie in a row, the first and second half of the last frame, then those of this one

			// where the block ends in the frame says which pitch and voicing it gets
			position = decoder->position / length;
			if (position < 0.25f)
			{
				half = &decoder->last_half;
				before_count = &decoder->last_block_counts[0];
			}
			else
			{
				if (position < 0.75f)
				{
					half = &params->first;
					before_count = &decoder->last_block_counts[1];
				}
				else
				{
					half = &params->second;
					before_count = &decoder->block_counts[0];
				}
				restart = decoder->restarts_phases;
			}
			before_count[1]++;
			if (restart > 0)
			{
				begins = 1;
				decoder->restarts_phases = 0;
			}
			// the samples of the block
			harmonics_synthesize(decoder->phases, 1, out, work, decoder->overlap, half->pitch, half->voicing[0], levels, decoder->last_levels,
				phases, decoder->last_phases, position, begins, &decoder->seed);
			out += k_chat_codec_block;
			*count += k_chat_codec_block;
			decoder->position += k_chat_codec_block;
		}
	}
	// the frame is used up
	if (decoder->position > length)
	{
		decoder->needs_frame = 1;
		decoder->position -= length;
	}
}

// Makes 80 samples by adding the harmonics of the pitch. The harmonics are 512 / pitch places apart in the spectrum.
// `voicing` says which part of the 256 places up to 4000 Hz is voiced, from 0 Hz on. Above this part each harmonic becomes a group
// of sines with random phases. Their spacing is the harmonic spacing divided by the number of sines in a group.
// `output` gets the samples and `overlap` holds the samples that fade out in the next block. `position` is where the block
// ends in the frame, from 0 to 1.
// The decoder always passes 1 for `keep_phase`. The phase of the fundamental continues from the last block, and `work`
// and `restart` have no effect. With 0, `work` holds the phases of the first k_split_harmonics harmonics.
// harmonics_split_phases finds the part they have in common.
// @retail 0x357e00
void harmonics_synthesize(s_harmonic_phases *state, int keep_phase, float *output, float *work, float *overlap, float pitch, float voicing,
	float *spectrum_levels, float *old_levels, float *spectrum_phases, float *old_phases, float position, int restart, int *seed)
{
	float amplitudes[k_max_harmonics];
	float phases[k_max_harmonics];
	float spacing = (float)k_spectrum_circle / pitch;
	float limit, edge, step, factor, phase, offset;
	int count = (int)(pitch * 0.5f);
	int regenerated;                 // so many harmonics, from the first on, also get a phase of their own from `work`
	int parts, total, voiced, voiced_total, i;

	if (round_to_int(count * spacing) >= k_spectrum_size)
		count--;
	if (count > k_max_harmonics)
		count = k_max_harmonics;
	// how many harmonics are voiced, and how many sines each unvoiced one becomes
	limit = voicing * (float)k_spectrum_size;
	if (keep_phase == 1)
	{
		regenerated = 0;
		edge = limit;
	}
	else
	{
		regenerated = count;
		if (regenerated >= k_split_harmonics)
			regenerated = k_split_harmonics;
		edge = (regenerated + 0.5f) * spacing;
		edge = edge > limit ? edge : limit;
	}
	if (limit < (float)k_spectrum_size)
		parts = k_max_harmonics / count;
	else
		parts = 1;
	total = parts * count;
	step = spacing / parts;
	voiced = (int)(edge * pitch * (1.0f / k_spectrum_circle));
	voiced_total = voiced * parts;
	// levels and phases, first of the harmonics, then of all sines
	factor = unvoiced_get_level(pitch, step);
	harmonics_get_levels(factor, spacing, amplitudes, phases, count, voiced, spectrum_levels, old_levels, spectrum_phases, old_phases,
		position);
	harmonics_make_phases(state, work, spacing, amplitudes, phases, count, &phase, &offset, keep_phase, k_chat_codec_block, restart);
	phases_add_excitation(phase, offset, work, phases, count, regenerated);
	phases_disperse(pitch, phases, regenerated, count);
	for (i = 0; i < count; i++)
		amplitudes[i] = exp2_fast(amplitudes[i]);
	harmonics_split(amplitudes, phases, count, total, parts, voiced);
	phases_randomize(phases, total, voiced_total, seed);
	harmonics_overlap_add(amplitudes, step, phases, total, k_chat_codec_block, output, overlap);
}

// Turns phases into places in g_sine_table and g_cosine_table, a quarter of a circle further on.
// @retail 0x358090
static void phases_to_indices(const float *phases, int *indices, int count)
{
	int i;

	for (i = 0; i < count; i++)
		indices[i] = round_to_int((phases[i] + k_quarter_circle) * k_circle_per_radian) & k_circle_mask;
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

// Makes one period of the voice with 256 samples and reads it `length` samples long, at the speed that `spacing` asks for.
// The middle of `out` is the beginning of the period.
// @retail 0x358160
static void harmonics_make_cycle(const float *phases, int count, int length, float spacing, const float *amplitudes, float *out)
{
	int indices[k_max_harmonics];
	float cycle[1 + k_cycle_size + 3];     // cycle_resample wants one value in front of the period and three after it
	float step;                            // of one sample, as a part of the period

	phases_to_indices(phases, indices, count);
	cycle_from_harmonics(amplitudes, indices, count, cycle + 1, k_cycle_order, g_cycle_correction, g_sine_table, g_cosine_table);
	step = spacing * (1.0f / k_spectrum_circle);
	cycle_resample(out, length, cycle + 1, k_cycle_order, step * (float)k_cycle_size, -(length >> 1) * step);
}

// Makes two blocks of `length` samples each. It fades the first block in over the samples that the last call left in
// `overlap` and saves the second block there for the next call. `length` must be at most 80 samples.
// @retail 0x3581f0
void harmonics_overlap_add(float *amplitudes, float spacing, float *phases, int count, int length, float *output, float *overlap)
{
	float buffer[2 * k_chat_codec_block];
	int size = length * 2;

	memset(buffer, 0, size * sizeof(float));
	harmonics_limit(amplitudes, count);
	harmonics_make_cycle(phases, count, size, spacing, amplitudes, buffer);
	memset(output, 0, length * sizeof(float));
	overlap_add(overlap, buffer, (short)length, (short)length, output);
	memcpy(overlap, buffer + length, length * sizeof(float));
}

// Finds level and phase of each harmonic: between those of the last and of this frame by `position`, from 0 to 1. The four arrays of
// both frames have k_chat_codec_levels values; those of this frame get their last one here. `factor` is added to the unvoiced
// levels, those from `voiced` on; all levels are binary logarithms, so that makes a factor.
// @retail 0x3671f0
void harmonics_get_levels(float factor, float spacing, float *levels, float *phases, int count, int voiced, float *spectrum_levels,
	const float *old_levels, float *spectrum_phases, const float *old_phases, float position)
{
	float frequency = spacing;
	float place, before, now;
	int i, index;

	// one more value, at 4000 Hz, repeats the last
	spectrum_levels[k_envelope_size] = spectrum_levels[k_envelope_size - 1];
	spectrum_phases[k_envelope_size] = spectrum_phases[k_envelope_size - 1];
	for (i = 0; i < count; i++)
	{
		place = frequency_warp(frequency) * ((float)k_envelope_size / k_spectrum_size);
		frequency += spacing;
		index = (int)place;
		place -= index;
		before = (old_levels[index + 1] - old_levels[index]) * place + old_levels[index];
		now = (spectrum_levels[index + 1] - spectrum_levels[index]) * place + spectrum_levels[index];
		levels[i] = (now - before) * position + before;
		before = (old_phases[index + 1] - old_phases[index]) * place + old_phases[index];
		now = (spectrum_phases[index + 1] - spectrum_phases[index]) * place + spectrum_phases[index];
		phases[i] = (now - before) * position + before;
	}
	for (i = voiced; i < count; i++)
		levels[i] += factor;
}

// Puts `parts` neighbors in place of each harmonic. All have its level if it is unvoiced; of a voiced one only the last sounds,
// which has the harmonic's own frequency.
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

// Returns by how much, as a binary logarithm, the levels of unvoiced harmonics must be changed for their distance and pitch.
// @retail 0x3676b0
float unvoiced_get_level(float pitch, float spacing)
{
	int i;

	for (i = 0; i < 5; i++)
	{
		if (pitch > g_unvoiced_level_pitches[i])
			break;
	}
	return log2_fast(spacing) * 0.5f + g_unvoiced_levels[i] - k_unvoiced_level_offset;
}
