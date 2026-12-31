// Chat codec: finds the pitch of a frame in its spectrum. Begin with pitch_find: it gets up to three candidates from
// chat_pitch_list.c and compares how well they explain the lower harmonics.
// @flags /O2 /QIf
#include "chat_codec.h"

#define k_peak_levels 102                // values of the spectrum that are looked at, up to 1600 Hz
#define k_bandwidth_levels (k_low_levels - 1)    // of these spectrum_find_bandwidth looks at this many,
#define k_least_bandwidth 76             // and gives at least this
#define k_pitch_scale 4096.0f            // pitch_search has the pitches times this, as whole numbers

// Gives out the table of the 89 pitches that are tried, and their number.
// @retail 0x349010
void pitch_get_table(const float **table, int *count)
{
	*table = g_pitches;
	*count = k_pitch_count;
}

// Makes the state of pitch_find. Returns 1 without memory, else 0.
// @retail 0x349030
short pitch_finder_create(s_pitch_finder **state)
{
	*state = chat_codec_allocate(sizeof(s_pitch_finder), k_chat_memory_pitch);
	if (*state == 0)
		return 1;
	(*state)->pitch = k_initial_pitch;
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

// Returns the width of the low end of the spectrum to use for the pitch search. Starting at the highest frequency, it adds energies until it
// reaches at least 5 percent of the total. It includes that frequency and one more above it in the width. The result is at least k_least_bandwidth
// and can reach `count` + 1, as it does for silence.
// @retail 0x349090
static int spectrum_find_bandwidth(const float *energies, int count)
{
	float total = 0.0f;
	float sum, limit;
	int last = count - 1;
	int i;

	for (i = last; i >= 0; i--)
		total += energies[i];
	limit = total * 0.05f;
	sum = 0.0f;
	for (i = last; i >= 0; i--)
	{
		sum += energies[i];
		if (sum >= limit)
			break;
	}
	i += 2;
	return i < k_least_bandwidth ? k_least_bandwidth : i;
}

// Finds the pitch of a frame in its spectrum: at most three candidates are compared by how well they explain the lower harmonics.
// `spectrum` has complex values, those of a transform of 512 samples. Returns a period in samples; the state keeps it for the
// next frame, with its score. As in the original `peaks` has one place too few for the most that peaks_select could give,
// k_max_low_peaks peaks and four times k_no_peak; that would take a peak at every second place of the spectrum, which one of 291
// samples hardly has.
// @retail 0x349170
float pitch_find(const float *spectrum, s_pitch_finder *state)
{
	float levels[k_peak_levels];           // first energies, then the eighth roots of these
	int peaks[k_max_low_peaks + 3];        // one too few, see above
	float scores[3];
	float pitches[3];
	float voicing[3];
	float scale;
	int i, count, peak_count, candidates, last, chosen, band, best;

	spectrum_energies_of_pairs(spectrum, k_peak_levels, levels);
	vector_find_largest(levels, k_peak_levels, &scale, &i);
	count = spectrum_find_bandwidth(levels, k_bandwidth_levels);
	peaks_select(levels, count, peaks, &peak_count, scale);
	if (scale > 0.0f)
		scale = 1.0f / scale;
	for (i = count - 1; i >= 0; i--)
	{
		levels[i] *= scale;
		levels[i] = spectrum_compress(levels[i]);
	}
	candidates = pitch_list_candidates(levels, count, peaks, peak_count, pitches, scores, state->pitch, state->score, &chosen);
	band = voicing_get_band(count, pitches[candidates - 1]);
	for (i = candidates - 1; i >= 0; i--)
		voicing[i] = voicing_of_pitch(pitches[i], (const s_complex *)spectrum, band);
	// They are from the longest to the shortest. If the shortest is the chosen one, it wins if it explains at least 0.88 times as much as
	// the longest; if not, the longest. Else the longest wins if the chosen one explains less than 0.75 times as much; if not, the shortest
	// if it explains at least 1.1 times as much as the chosen one; if not, the chosen one.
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

// Tries all pitches from `low` to `high`, `step` samples apart, and keeps the one whose harmonics meet the peaks best, if it is
// better than `best`; then `best` and `pitch` change. `frequencies` are the places of the `count` peaks in the spectrum, times
// k_peak_scale. The score of a pitch is `total`, the sum of all heights, and for each peak its height times a cosine, which is 1
// at a harmonic and -1 half way between two: twice `total` at most. A peak and a pitch whose product is 512 give a whole turn of
// the cosine; with both scales that is 2^32, so the upper 8 bits, rounded, are the place in the table.
// @retail 0x366ff0
void pitch_search(float step, float low, float high, float *best, int count, const float *heights, float total, const int *frequencies,
	float *pitch)
{
	float sum;
	int factor, i;

	for (; low <= high; low += step)
	{
		factor = round_to_int(low * k_pitch_scale);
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
