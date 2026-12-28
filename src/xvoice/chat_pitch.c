// Chat codec: finds the pitch of a frame in its spectrum. pitch_find asks chat_pitch_list.c for up to three candidates and takes the one
// that explains the lower harmonics best.
// @flags /O2 /QIf
#include "chat_codec.h"

#define k_peak_levels 102                // values of the spectrum that are looked at, up to 1600 Hz

// The table of the 89 pitches that are tried, and their number.
// @retail 0x349010
void pitch_get_table(const float **table, int *count)
{
	*table = g_pitches;
	*count = k_pitch_count;
}

// Makes the state of pitch_find. 1 without memory.
// @retail 0x349030
short pitch_finder_create(s_pitch_finder **state)
{
	*state = chat_codec_allocate(sizeof(s_pitch_finder), k_chat_memory_pitch);
	if (*state == 0)
		return 1;
	(*state)->pitch = 100.0f;
	(*state)->rate = 0.0f;
	return 0;
}

// Frees it. Returns 0.
// @retail 0x349070
short pitch_finder_free(s_pitch_finder **state)
{
	if (*state != 0)
		chat_codec_free(*state, k_chat_memory_pitch);
	return 0;
}

// How many values of the spectrum, at least 76, hold 95 percent of the energy.
// @retail 0x349090
static int spectrum_find_bandwidth(const float *values, int count)
{
	float sum = 0.0f;
	float limit;
	int last = count - 1;
	int i;

	for (i = last; i >= 0; i--)
		sum += values[i];
	limit = sum * 0.05f;
	sum = 0.0f;
	for (i = last; i >= 0; i--)
	{
		sum += values[i];
		if (sum >= limit)
			break;
	}
	i += 2;
	return i < 76 ? 76 : i;
}

// Finds the pitch of a frame in its spectrum: at most three candidates are compared by how well they explain the lower
// harmonics. `spectrum` has complex values; the result is a period in samples, and the state keeps it for the next frame.
// @retail 0x349170
float pitch_find(const float *spectrum, s_pitch_finder *state)
{
	float magnitudes[k_peak_levels];
	int peaks[51];
	float values[3];
	float pitches[3];
	float voicing[3];
	float scale;
	int i, count, peak_count, last, chosen, band, best;

	spectrum_energies_of_pairs(spectrum, k_peak_levels, magnitudes);
	ippsMinIndx_32f(magnitudes, k_peak_levels, &scale, &i);
	count = spectrum_find_bandwidth(magnitudes, 96);
	peaks_select(magnitudes, count, peaks, &peak_count, scale);
	if (scale > 0.0f)
		scale = 1.0f / scale;
	for (i = count - 1; i >= 0; i--)
	{
		magnitudes[i] *= scale;
		magnitudes[i] = spectrum_compress(magnitudes[i]);
	}
	last = pitch_list_candidates(magnitudes, count, peaks, peak_count, pitches, values, state->pitch, state->rate, &chosen);
	band = voicing_get_band(count, pitches[last - 1]);
	for (i = last - 1; i >= 0; i--)
		voicing[i] = voicing_of_pitch(pitches[i], (const s_complex *)spectrum, band);
	last--;
	best = 0;
	if (chosen < last)
	{
		if (chosen == 0 || voicing[0] * 0.75f <= voicing[chosen])
		{
			if (voicing[chosen] * 1.1f <= voicing[last])
				best = last;
			else
				best = chosen;
		}
	}
	else if (voicing[0] * 0.88f <= voicing[last])
		best = last;
	state->pitch = pitches[best];
	state->rate = values[best];
	return state->pitch;
}

// The pitch between two frames: the mean if they are similar, else that of the frame with more voicing. If that one is short (above
// 267 Hz) and hardly voiced, the longer of the two.
// @retail 0x34a0c0
float pitch_between(float previous_pitch, float pitch, float previous_voicing, float voicing)
{
	float best, best_voicing;

	if (previous_pitch * 1.25f >= pitch && previous_pitch * 0.8f <= pitch)
		return (previous_pitch + pitch) * 0.5f;
	if (previous_voicing > voicing)
	{
		best = previous_pitch;
		best_voicing = previous_voicing;
	}
	else
	{
		best = pitch;
		best_voicing = voicing;
	}
	if (best < 30.0f && best_voicing * best * 0.5f < 1.0f)
		return pitch > previous_pitch ? pitch : previous_pitch;
	return best;
}

// Tries all pitches from `low` to `high` and keeps the one whose multiples meet the peaks best, if it is better than `best`.
// @retail 0x366ff0
void pitch_search(float step, float low, float high, float *best, int count, const float *heights, float total, const int *frequencies,
	float *pitch)
{
	float sum;
	int factor, i;

	for (; low <= high; low += step)
	{
		factor = round_to_int(low * 4096.0f);
		sum = total;
		for (i = 0; i < count; i++)
			sum += g_cosine_table[(dword)(frequencies[i] * factor + 0x800000) >> 24] * heights[i];
		if (sum > *best)
		{
			*best = sum;
			*pitch = low;
		}
	}
}
