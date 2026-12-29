// Chat codec: finds the pitch of a frame in its spectrum. pitch_find gets up to three candidates from chat_pitch_list.c and
// compares how well they explain the lower harmonics.
// @flags /O2 /QIf
#include "chat_codec.h"

#define k_peak_levels 102                // values of the spectrum that are looked at, up to 1600 Hz

// Gives out the table of the 89 pitches that are tried, and their number.
// @retail 0x349010
void pitch_get_table(const float **table, int *count)
{
	*table = g_pitches;
	*count = k_pitch_count;
}

// Makes the state of pitch_find. 1 without memory, else 0.
// @retail 0x349030
short pitch_finder_create(s_pitch_finder **state)
{
	*state = chat_codec_allocate(sizeof(s_pitch_finder), k_chat_memory_pitch);
	if (*state == 0)
		return 1;
	(*state)->pitch = 100.0f;
	(*state)->score = 0.0f;
	return 0;
}

// Frees the state of pitch_find. Returns 0.
// @retail 0x349070
short pitch_finder_free(s_pitch_finder **state)
{
	if (*state != 0)
		chat_codec_free(*state, k_chat_memory_pitch);
	return 0;
}

// Tells how many values of the spectrum from the lowest on hold 95 percent of the energy, and one more; at least 76, and up
// to `count` + 1.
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
// harmonics. `spectrum` has complex values, 512 for the whole circle. Returns a period in samples; the state keeps it for the
// next frame.
// @retail 0x349170
float pitch_find(const float *spectrum, s_pitch_finder *state)
{
	float magnitudes[k_peak_levels];
	int peaks[51];
	float scores[3];
	float pitches[3];
	float voicing[3];
	float scale;
	int i, count, peak_count, candidates, last, chosen, band, best;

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
	candidates = pitch_list_candidates(magnitudes, count, peaks, peak_count, pitches, scores, state->pitch, state->score, &chosen);
	band = voicing_get_band(count, pitches[candidates - 1]);
	for (i = candidates - 1; i >= 0; i--)
		voicing[i] = voicing_of_pitch(pitches[i], (const s_complex *)spectrum, band);
	// They stand from the longest to the shortest. The chosen one wins, but for the longest if that explains a third more, or the
	// shortest if that explains a tenth more. If the shortest is the chosen one, the longest needs only a seventh more.
	last = candidates - 1;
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
	state->score = scores[best];
	return state->pitch;
}

// Finds the pitch between two frames: the mean if they are similar, else that of the frame with more voicing. If that is a
// period shorter than 30 samples (above 267 Hz) and hardly voiced, the longer of the two.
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

// Tries all pitches from `low` to `high`, `step` samples apart, and keeps the one whose multiples meet the peaks best, if it
// is better than `best`. `frequencies` are places in a spectrum with 512 values for the whole circle, times 2048. To `total`,
// the sum of all heights, each peak adds its height times 1 at a multiple, down to -1 half way between two.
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
