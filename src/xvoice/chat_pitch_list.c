// Chat codec: the pitches of a frame that are worth a closer look. pitch_list_candidates gives all 89 pitches of the table a
// score, by the peaks of the spectrum, and lists the best; a higher score is better. The two functions that make the scores
// were hand-written SSE in the original: one block of inline assembly each.
// @flags /O2 /QIf
#include "chat_codec.h"

extern const float g_circle[];              // sine and cosine, 256 values for a circle; g_sine_table and g_cosine_table point into it
#define COSINE g_circle[64 * 4]             // where the cosine begins; the assembler counts bytes
extern const float g_float_128;             // constants for the assembly: 128, 64 and so on
extern const float g_float_64;
extern const float g_float_tiny;            // 1e-16, in place of 0
extern const float g_float_1;
extern const float g_float_half;
extern const float g_float_3_8;             // 0.375
extern const short g_pitches_times_64[];    // the pitches of the table, times 64
extern const int g_pitch_distances[];       // 2^28 divided by twice these

// Finds the best pitch near that of the last frame, three quarters to four thirds of it, and returns its place in the table.
// `result` gets its score, raised if the last one was better.
// @retail 0x356210
static int pitch_find_near_last(const float *scores, float last_pitch, float last_score, float *result)
{
	float high = last_pitch * 1.333f;
	float low = last_pitch * 0.75f;
	float best;
	int i, at;

	for (i = 0; g_pitches[i] < low; i++)
		;
	best = scores[i];
	at = i;
	do
	{
		if (best < scores[i])
		{
			best = scores[i];
			at = i;
		}
		i++;
	} while (i < k_pitch_count && g_pitches[i] <= high);
	if (last_score > best)
		best = (best + last_score) * 0.5f;
	*result = best;
	return at;
}

// Finds up to five pitches: the best of all, then again and again the best of those that are shorter by a sixth or more and lie
// beyond the slope of the last one, as long as it has 78 percent of the score before. `found` gets their places in the table,
// `chosen` which of them is preferred: the last one that has 84 percent of the score before it. Returns their number.
// @retail 0x3562b0
static int pitch_find_maxima(const float *scores, int *found, int *chosen)
{
	int best = 0;
	int count = 0;
	int i = k_pitch_count - 1;
	float last = -1.0f;
	float limit;

	while (count < 5)
	{
		float value;
		int index;

		vector_find_largest(scores, i + 1, &value, &index);
		if (last * 0.78f > value)
			break;
		i = index;
		found[count] = i;
		if (last * 0.84f <= value)
			best = count;
		last = value;
		count++;
		limit = g_pitches[i] * 0.833333313f;
		if (limit < g_pitches[0])
			break;
		while (g_pitches[i] > limit)
			i--;
		while (i >= 0 && scores[i] < scores[i + 1])
			i--;
		if (i < 0)
			break;
	}
	*chosen = best;
	return count;
}

// Takes out the shortest pitch if its period is at most 30 samples (267 Hz) and the scores near twice or near three times that
// are below a fifth of its own, which would be odd for a real one. If it was the only one, the best pitch from three times its
// period on takes its place.
// @retail 0x3563b0
static void pitch_drop_short(const float *scores, int *found, int *found_count, int *chosen)
{
	int best = *chosen;
	int count = *found_count;
	int i = found[count - 1];
	float pitch = g_pitches[i];
	float limit, multiple;
	int weak_at_twice_period;   // 1: the scores there are too low

	if (pitch <= 30.0f)
	{
		limit = scores[i] * 0.2f;
		weak_at_twice_period = 0;
		multiple = pitch * 2.0f;
		do
			i++;
		while (multiple > g_pitches[i]);
		if (limit > scores[i - 1] && limit > scores[i])
			weak_at_twice_period = 1;
		multiple = pitch * 3.0f;
		do
			i++;
		while (multiple > g_pitches[i]);
		if ((limit > scores[i - 1] && limit > scores[i]) || weak_at_twice_period == 1)
		{
			if (count == 1)
			{
				float value;
				int index;

				vector_find_largest(&scores[i], k_pitch_count - i, &value, &index);
				found[0] = index + i;
			}
			else
			{
				count--;
				if (best == count)
					best = 0;
			}
		}
	}
	*chosen = best;
	*found_count = count;
}

// Puts the pitch near that of the last frame, at place `index` of the table, into the list, if it is not there yet and passes
// one of two tests: it is shorter than all others and has 72 percent of the score of the first, the longest one; or it is
// shorter than the chosen one and has 84 percent of its score. With these 84 percent it becomes the chosen one.
// @retail 0x3564c0
static void pitch_add_near_last(int *found, const float *scores, int index, int *found_count, int *chosen)
{
	int best = *chosen;
	int count = *found_count;
	int present = 0;
	int i, k;
	float value, limit;

	i = 0;
	if (count)                               // this test, the first store to `chosen` and the volatile read are here for the compiler only
	{
		for (; i < count; i++)
		{
			if (index == found[i])
				present = 1;
			if (index > found[i])
				break;
		}
	}
	*chosen = best;
	if (!present)
	{
		value = scores[index];
		limit = scores[found[best]] * 0.84f;
		if ((i == count && value >= scores[found[0]] * 0.72f) || (i > best && value >= limit))
		{
			for (k = count; k > i; k--)
				found[k] = found[k - 1];
			found[i] = *(volatile int *)&index;
			if (value >= limit)
				best = i;
			count++;
		}
	}
	*chosen = best;
	*found_count = count;
}

// Tries the values half way to the neighbors of entry `index` in the table, too, and returns the best pitch. `best_score` is the
// score of the entry itself, and gets that of the best.
// @retail 0x356590
static float pitch_try_neighbors(int index, const int *peaks, int peak_count, const float *levels, int count, float scale,
	float *best_score)
{
	float tries[2];
	float pitch = g_pitches[index];
	float score, value;
	int n = 0;
	int i;

	if (index > 0)
	{
		tries[0] = (pitch + g_pitches[index - 1]) * 0.5f;
		n = 1;
	}
	index++;
	if (index < k_pitch_count)
	{
		tries[n] = (pitch + g_pitches[index]) * 0.5f;
		n++;
	}
	for (i = 0; i < n; i++)
	{
		value = tries[i];
		score = pitch_rate(value, peaks, peak_count, levels, count, scale);
		if (score > *best_score)
		{
			*best_score = score;
			pitch = value;
		}
	}
	return pitch;
}

// Finds at most three pitches that are worth a closer look, from the longest to the shortest: the two ends of the list, and
// the preferred one. `chosen` tells which of them that is. Returns their number. `last_pitch` and `last_score` are those of
// the frame before. `levels` has `count` values of the spectrum, `peaks` the places of its peaks and k_no_peak after them.
// @retail 0x356650
int pitch_list_candidates(const float *levels, int count, const int *peaks, int peak_count, float *pitches, float *pitch_scores,
	float last_pitch, float last_score, int *chosen)
{
	float scores[k_pitch_count];
	int found[6];
	float scale, score, raised;
	float kept;                 // the one of the two scores that is not in `scores`: first the raised one, then the pitch's own
	int found_count, selected, at, i, n, index, last;

	scale = 10.0f / (vector_dot_product(levels, levels, count) + 1e-06f);
	pitch_rate_all(scores, peaks, peak_count, levels, count, scale);
	// for the choice the pitch near the last one gets the raised score: the two change places, and after the choice its own comes back
	at = pitch_find_near_last(scores, last_pitch, last_score, &kept);
	raised = kept;
	kept = scores[at];
	scores[at] = raised;
	found_count = pitch_find_maxima(scores, found, &selected);
	pitch_drop_short(scores, found, &found_count, &selected);
	pitch_add_near_last(found, scores, at, &found_count, &selected);
	scores[at] = kept;
	n = 0;
	// the two ends of the list and the preferred one; their neighbors half way are tried, too
	last = found_count - 1;
	for (i = 0; i < found_count; i++)
	{
		if (i == 0 || i == last || i == selected)
		{
			if (i == selected)
				*chosen = n;
			index = found[i];
			score = scores[index];
			pitches[n] = pitch_try_neighbors(index, peaks, peak_count, levels, count, scale, &score);
			if (index == at && last_score > score)
				score = (score + last_score) * 0.5f;
			pitch_scores[n] = score;
			n++;
		}
	}
	return n;
}

// Gives a pitch a score: how well its harmonics, 512 / pitch places apart, meet the peaks of the spectrum. Each harmonic below
// place `count` looks at the peaks up to half way to its neighbors: a peak counts with its level times 1 plus a cosine, which is
// 2 at the harmonic and 0 half way to the next, and the best one is taken. With p for that and m for the level at the harmonic
// itself, the score is the sum of p * m / 2 - m * m * 3 / 8 over all harmonics, times `scale`. Places are fixed-point numbers:
// `position` and `distance` of the harmonics (esi) in 1/4096, those of the peaks (edx) times pitch * 64, so that 2^15 is the
// distance of two harmonics. Each window takes peaks up to its upper edge. Put k_no_peak after the last peak so the search
// stops there even if the window extends farther. The search ignores `peak_count`.
// @asm 0x366890
// @retail 0x366890
float pitch_rate(float pitch, const int *peaks, int peak_count, const float *levels, int count, float scale)
{
	float score;
	int index;
	int distance;
	int factor;
	int position;

	__asm
	{
		// distance = 2^28 / (pitch * 128), factor = pitch * 64
		fld pitch
		fld st(0)
		fmul g_float_128
		fistp position
		fmul g_float_64
		fistp factor
		mov eax, 10000000h
		cdq
		idiv position
		mov distance, eax
		mov esi, eax
		movss xmm6, g_float_tiny
		movss xmm7, g_float_1
		movaps xmm4, xmm6
		movaps xmm5, xmm6
		mov ebx, factor
		mov edi, peaks
		mov edx, [edi]
		imul edx, ebx
		mov ecx, 4000h          // half way to the first harmonic: there its window begins
		cmp edx, ecx
		jge first
		// passes over the peaks below the first window
	skip:
		mov edx, [edi + 4]
		add edi, 4
		imul edx, ebx
		cmp edx, ecx
		jl skip
	first:
		add esi, 800h           // rounds to whole places
		mov position, esi
		sar esi, 12
		cmp esi, count
		mov index, esi
		jge done
		mov eax, levels
		// for each harmonic: the best peak of its window, times the level at the harmonic
	multiple:
		add ecx, 8000h          // the end of its window
		movaps xmm1, xmm6
		cmp edx, ecx
		jge weigh
		mov esi, [edi]
	peak:
		// where the peak lies between two harmonics gives the place in the table of 256 cosines
		and edx, 7fffh
		sar edx, 7
		movss xmm0, COSINE[edx * 4]
		addss xmm0, xmm7
		mulss xmm0, [eax + esi * 4]
		mov esi, [edi + 4]
		add edi, 4
		mov edx, esi
		imul edx, ebx
		maxss xmm1, xmm0
		cmp edx, ecx
		jl peak
		// the two sums of the score, and on to the next harmonic
	weigh:
		mov esi, index
		movss xmm0, [eax + esi * 4]
		mov esi, position
		mulss xmm1, xmm0
		add esi, distance
		mov position, esi
		addss xmm4, xmm1
		sar esi, 12
		mulss xmm0, xmm0
		cmp esi, count
		mov index, esi
		addss xmm5, xmm0
		jl multiple
	done:
		mulss xmm4, g_float_half
		mulss xmm5, g_float_3_8
		subss xmm4, xmm5
		mulss xmm4, scale
		movss score, xmm4
		fld score                // the result; there is no `return`
	}
}

// Gives all 89 pitches of the table a score, from the last to the first, as pitch_rate does.
// @asm 0x3669a0
// @retail 0x3669a0
void pitch_rate_all(float *scores, const int *peaks, int peak_count, const float *levels, int count, float scale)
{
	int index;
	int position;
	int distance;
	int entry;

	__asm
	{
		mov eax, 58h            // the last of the 89 pitches
		movss xmm6, g_float_tiny
		movss xmm7, g_float_1
		movss xmm2, g_float_half
		movss xmm3, g_float_3_8
		// each pitch, in the same way as pitch_rate
	pitches:
		mov entry, eax
		mov esi, g_pitch_distances[eax * 4]
		movsx ebx, word ptr g_pitches_times_64[eax * 2]
		mov distance, esi
		movaps xmm4, xmm6
		movaps xmm5, xmm6
		mov edi, peaks
		mov edx, [edi]
		imul edx, ebx
		mov ecx, 4000h
		cmp edx, ecx
		jge first
	skip:
		mov edx, [edi + 4]
		add edi, 4
		imul edx, ebx
		cmp edx, ecx
		jl skip
		mov peaks, edi          // the next pitches are higher: these peaks lie below their windows, too
	first:
		add esi, 800h
		mov position, esi
		sar esi, 12
		cmp esi, count
		mov index, esi
		jge done
		mov eax, levels
		// for each harmonic: the best peak of its window, times the level at the harmonic
	multiple:
		add ecx, 8000h
		movaps xmm1, xmm6
		cmp edx, ecx
		jge weigh
		mov esi, [edi]
	peak:
		and edx, 7fffh
		sar edx, 7
		movss xmm0, COSINE[edx * 4]
		addss xmm0, xmm7
		mulss xmm0, [eax + esi * 4]
		mov esi, [edi + 4]
		add edi, 4
		mov edx, esi
		imul edx, ebx
		maxss xmm1, xmm0
		cmp edx, ecx
		jl peak
	weigh:
		mov esi, index
		movss xmm0, [eax + esi * 4]
		mov esi, position
		mulss xmm1, xmm0
		add esi, distance
		mov position, esi
		addss xmm4, xmm1
		sar esi, 12
		mulss xmm0, xmm0
		cmp esi, count
		mov index, esi
		addss xmm5, xmm0
		jl multiple
	done:
		mulss xmm4, xmm2
		mov eax, entry
		mulss xmm5, xmm3
		mov esi, scores
		subss xmm4, xmm5
		mulss xmm4, scale
		movss [esi + eax * 4], xmm4
		dec eax
		jge pitches
	}
}
