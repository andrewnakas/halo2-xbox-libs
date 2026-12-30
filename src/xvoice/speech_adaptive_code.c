// The adaptive code, or pitch part: the old excitation a pitch lag ago. With one lag for a part, begin with lag_search for the encoder and
// adaptive_code_decode for the decoder: lags go in steps of a quarter, a half or a whole sample there. With a lag that changes from sample
// to sample both take adaptive_code_along_lags, which rounds it to eighths. g_excitation_filters_4 and _8 have the filters that give
// values between samples.
// @flags /O1 /Oi
#include "wmav_functions.h"

#define k_filter_taps 16                                  // of the filters between samples,
#define k_taps_before 7                                   // so many of them for the samples before the place,
#define k_taps_after 8                                    // and so many for those after it
#define k_candidates 4
// How far a lag is below a whole number: `phase` in the search, and but for the last one a row of g_excitation_filters_4
#define k_half_less 0
#define k_three_quarters_less 1
#define k_quarter_less 2
#define k_whole_lag 3

extern const float g_excitation_filters_8[8][17];  // interpolation filters, an eighth of a sample apart
extern const float g_excitation_filters_4[3][k_filter_taps];      // the same, a quarter apart

// The loop of adaptive_code_decode and adaptive_code_store for SSE: each round makes one sample and writes it to both places. xmm0 to xmm3
// hold the 16 values of the filter and esi points at the first of the 16 old samples; edi and edx point one sample in front of the places, and
// ecx counts the samples.
#define MAKE_SAMPLES_SSE(next) \
	__asm next: \
	__asm xorps xmm7, xmm7 \
	__asm movups xmm4, [esi] \
	__asm mulps xmm4, xmm0 \
	__asm movups xmm5, [esi + 16] \
	__asm mulps xmm5, xmm1 \
	__asm addps xmm7, xmm4 \
	__asm movups xmm6, [esi + 32] \
	__asm mulps xmm6, xmm2 \
	__asm addps xmm7, xmm5 \
	__asm add edi, 4 \
	__asm add edx, 4 \
	__asm movups xmm4, [esi + 48] \
	__asm mulps xmm4, xmm3 \
	__asm addps xmm7, xmm6 \
	__asm add esi, 4 \
	__asm dec ecx \
	__asm addps xmm7, xmm4 \
	__asm movaps xmm5, xmm7 \
	__asm shufps xmm5, xmm5, 14 \
	__asm addps xmm7, xmm5 \
	__asm movaps xmm5, xmm7 \
	__asm shufps xmm5, xmm5, 1 \
	__asm addps xmm7, xmm5 \
	__asm movss [edi], xmm7 \
	__asm movss [edx], xmm7 \
	__asm jne next

// Goes on from lag i - 1 to lag i without SSE, for lag_search_range and lag_search_candidates: `last` is the filtered part of the lag before,
// `now` becomes the one of this lag, and `energy` and `cross` are its sums. They stay on the stack of floats until the end.
#define FILTER_NEXT_LAG_X87(now, last) \
	__asm mov ecx, excitation \
	__asm mov ebx, i \
	__asm neg ebx \
	__asm lea eax, [ecx + ebx*4] \
	__asm mov edi, now \
	__asm mov ebx, filter \
	__asm mov edx, target \
	__asm fld dword ptr [eax] \
	__asm fst dword ptr [edi] \
	__asm fmul st(0), st \
	__asm mov esi, last \
	__asm add ebx, 4 \
	__asm add edi, 4 \
	__asm fld dword ptr [eax] \
	__asm fmul dword ptr [edx] \
	__asm add edx, 4 \
	__asm mov ecx, count \
	__asm dec ecx \
	__asm one: \
	__asm fld dword ptr [eax] \
	__asm fmul dword ptr [ebx] \
	__asm add ebx, 4 \
	__asm fadd dword ptr [esi] \
	__asm fst dword ptr [edi] \
	__asm fld st(0) \
	__asm fmul dword ptr [edx] \
	__asm add esi, 4 \
	__asm add edi, 4 \
	__asm faddp st(2), st \
	__asm fmul st(0), st \
	__asm add edx, 4 \
	__asm dec ecx \
	__asm faddp st(2), st \
	__asm jne one \
	__asm fstp cross \
	__asm fstp energy

// Copies the old excitation from `whole` samples ago to `output`; a lag shorter than the part repeats the new samples.
#define REPEAT_WHOLE_LAG(old_samples) \
	old_samples = MIN(whole, count); \
	for (i = 0; i < old_samples; i++) \
		output[i] = excitation[i - whole]; \
	for (; i < count; i++) \
		output[i] = output[i - whole];

// Gives one sample of the old excitation as it was a pitch lag ago; `lag` may have a fraction, which is rounded to eighths.
// `excitation` points at the sample that is to be made, and the filter takes the 8 samples on each side of the place.
// @retail 0x343271
void excitation_at_lag(float *out, const float *excitation, float lag)
{
	short whole = (short)(lag + 0.5f);
	short eighths = (short)((whole - lag) * 8.0f + 4.5f);
	short i;

	whole -= eighths / 8;
	eighths %= 8;
	excitation += -8 - whole;
	*out = 0.0f;
	for (i = 0; i < 17; i++)
		*out += g_excitation_filters_8[eighths][16 - i] * excitation[16 - i];
}

// Makes `count` new samples from the old excitation, each with its own lag. `excitation` points just past the old samples and is
// written.
// @retail 0x34353e
void adaptive_code_along_lags(float *excitation, short count, const float *lags)
{
	short i;

	for (i = 0; i < count; i++)
		excitation_at_lag(excitation + i, excitation + i, lags[i]);
}

// Makes the decoder's pitch part in `output`: `count` samples of the excitation a lag ago. `lag` is in samples and may have a fraction, in
// quarters. For a fraction the result is written after the old excitation too, since a lag shorter than the part needs the new samples again.
// @retail 0x352043
void adaptive_code_decode(float *excitation, word count, float *output, float lag)
{
	short whole = (short)(lag + 0.8f);
	const float *filter;
	short row, i, j, old_samples;

	// `whole` is the lag rounded up; how far the lag is below it chooses the filter
	if (lag < whole - 0.6f)
		row = k_three_quarters_less;
	else if (lag < whole - 0.4f)
		row = k_half_less;
	else if (lag < whole - 0.2f)
		row = k_quarter_less;
	else
	{
		row = -1;
		REPEAT_WHOLE_LAG(old_samples)
	}
	if (row != -1)
	{
		filter = g_excitation_filters_4[row];
		if (cpu_has_sse())
		{
			__asm
			{
				mov ebx, excitation
				mov ecx, output
				lea edi, [ebx - 4]
				lea edx, [ecx - 4]
				mov esi, filter
				movups xmm0, xmmword ptr [esi]
				movups xmm1, xmmword ptr [esi + 0x10]
				movups xmm2, xmmword ptr [esi + 0x20]
				movups xmm3, xmmword ptr [esi + 0x30]
				mov eax, -k_taps_before
				movsx ecx, whole
				sub eax, ecx
				lea esi, [ebx + eax*4]
				movsx ecx, count
			}
			MAKE_SAMPLES_SSE(next_sample)
		}
		else
		{
			for (i = 0; i < count; i++)
			{
				excitation[i] = 0.0f;
				for (j = 0; j < k_filter_taps; j++)
					excitation[i] = (filter[j] * excitation[i - whole - k_taps_before + j]) + excitation[i];
				output[i] = excitation[i];
			}
		}
	}
}

// Turns the code of a pitch lag into the lag. `ranges` are four limits in samples: between the first two the lags go in
// quarters, then in halves, then in whole samples. Returns 0, and gives the longest lag, for a code that is too large, else
// 1.
// @retail 0x352212
int lag_from_code(short code, const short *ranges, float *lag)
{
	int found = 1;
	short quarters = (ranges[1] - ranges[0]) * 4;
	short halves = (ranges[2] - ranges[1]) * 2;
	short wholes = ranges[3] - ranges[2] + 1;

	if (code < quarters)
		*lag = code * 0.25f + ranges[0];
	else
	{
		code -= quarters;
		if (code < halves)
			*lag = code * 0.5f + ranges[1];
		else
		{
			code -= halves;
			if (code < wholes)
				*lag = (float)(ranges[2] + code);
			else
			{
				*lag = ranges[3];
				found = 0;
			}
		}
	}
	return found;
}

// Turns a pitch lag into its code, the reverse of lag_from_code: quarters of a sample first, then halves, then whole ones.
// @retail 0x35ad99
void lag_to_code(float lag, const float *limits, int *index)
{
	if (lag >= limits[2])
		*index = (int)((limits[1] - limits[0]) * 4.0f + (limits[2] - limits[1]) * 2.0f + (lag - limits[2]));
	else if (lag >= limits[1])
		*index = (int)((limits[1] - limits[0]) * 4.0f + (lag - limits[1]) * 2.0f);
	else
		*index = (int)((lag - limits[0]) * 4.0f);
}

// Writes the pitch part at the lag that was found to `output`, as the decoder will make it. If `phase` is k_whole_lag,
// `excitation` is the old excitation itself. For the others it holds the old excitation already moved by the fraction;
// `history` is then the old excitation, and the part is written after it too.
// @retail 0x35ae04
void adaptive_code_store(const float *excitation, float *output, float *history, float lag, int count, int phase)
{
	int whole = (int)(lag + 0.800000012f);
	const float *filter;
	int i, ready;
	short k;

	if (phase == k_whole_lag)
	{
		REPEAT_WHOLE_LAG(ready)
	}
	else
	{
		filter = g_excitation_filters_4[phase];
		// So many samples need no new ones and are ready
		ready = MIN(whole - k_taps_after, count);
		for (i = 0; i < ready; i++)
			output[i] = history[i] = excitation[i - whole];
		// The others need samples that this loop makes itself, so they come one by one, as in adaptive_code_decode
		if (cpu_has_sse())
		{
			__asm
			{
				mov ecx, count
				sub ecx, i
				jle done
				mov ebx, history
				mov eax, i
				lea edi, [ebx + eax*4 - 4]
				mov ebx, output
				lea edx, [ebx + eax*4 - 4]
				mov esi, filter
				movups xmm0, [esi]
				movups xmm1, [esi + 16]
				movups xmm2, [esi + 32]
				movups xmm3, [esi + 48]
				sub eax, k_taps_before
				sub eax, whole
				mov ebx, history
				lea esi, [ebx + eax*4]
			}
			MAKE_SAMPLES_SSE(next_sample)
			__asm done:
		}
		else
		{
			for (; i < count; i++)
			{
				history[i] = 0.0f;
				for (k = 0; k < k_filter_taps; k++)
					history[i] += history[i - whole - k_taps_before + k] * filter[k];
				output[i] = history[i];
			}
		}
	}
}

// Moves the old excitation by a fraction of a sample (`phase`, a row of g_excitation_filters_4), as much of it as a part of
// `count` samples needs for lags from `shortest` to `longest`: the places -longest to count - shortest - 1. A value has the same place in
// `output` as in `excitation`, of which the filter also reads k_taps_before samples before these places and k_taps_after behind them.
// @retail 0x35afbc
void excitation_interpolate(const float *excitation, float *output, int count, int shortest, int longest, int phase)
{
	const float *filter = g_excitation_filters_4[phase];
	int i;
	short k;

	if (cpu_has_sse())
	{
		// xmm0 to xmm3 hold the filter; each round makes one sample, the first one `longest` places back
		__asm
		{
			mov ebx, output
			mov eax, longest
			neg eax
			lea edi, [ebx + eax*4 - 4]
			mov esi, filter
			movups xmm0, [esi]
			movups xmm1, [esi + 16]
			movups xmm2, [esi + 32]
			movups xmm3, [esi + 48]
			mov ebx, excitation
			mov ecx, longest
			mov eax, -k_taps_before
			sub eax, ecx
			lea esi, [ebx + eax*4]
			add ecx, count
			sub ecx, shortest
		next:
			xorps xmm7, xmm7
			movups xmm4, [esi]
			mulps xmm4, xmm0
			movups xmm5, [esi + 16]
			mulps xmm5, xmm1
			addps xmm7, xmm4
			movups xmm6, [esi + 32]
			mulps xmm6, xmm2
			addps xmm7, xmm5
			movups xmm4, [esi + 48]
			mulps xmm4, xmm3
			addps xmm7, xmm6
			add edi, 4
			add esi, 4
			dec ecx
			addps xmm7, xmm4
			movaps xmm5, xmm7
			shufps xmm5, xmm5, 14
			addps xmm7, xmm5
			movaps xmm5, xmm7
			shufps xmm5, xmm5, 1
			addps xmm7, xmm5
			movss [edi], xmm7
			jne next
		}
	}
	else
	{
		for (i = -longest; i < count - shortest; i++)
		{
			output[i] = 0.0f;
			for (k = 0; k < k_filter_taps; k++)
				output[i] += filter[k] * excitation[i - k_taps_before + k];
		}
	}
}

// Compares the whole lags from `low` to `high`: how much of the target's energy can the old excitation at the lag take away, after the
// filter? If one of them does better than `best_value`, it replaces that and `best_lag`, and the result is 1, else 0. As in the original no
// later lag can win if the filtered excitation at `low` is all 0, whatever it has, because the comparison multiplies with the energy of
// that one. For fractions the caller moves the excitation and corrects the lag. `count` must be a multiple of 4, for SSE.
// @retail 0x35b0af
int lag_search_range(const float *target, const float *excitation, const float *filter, int count, int low, int high, float *best_value, int *best_lag)
{
	float filtered[2][k_most_frame_samples + 1];
	float energy, cross, best_energy, best_square, value, square;
	float *filtered_now, *filtered_last, *swap;
	int i, best_here;
	int better;

	// One value in front, 0, so that the last filtered part can be read one place earlier
	filtered[0][0] = 0.0f;
	filtered[1][0] = 0.0f;
	filtered_now = &filtered[0][1];
	filtered_last = &filtered[1][1];
	speech_convolve(filtered_last, excitation - low, filter, (short)count);
	cross = speech_dot_product(target, filtered_last, (short)count);
	best_energy = energy = speech_dot_product(filtered_last, filtered_last, (short)count);
	best_square = cross * cross;
	best_here = low;
	// One lag more: the filtered part moves on by a sample, and the response to the sample that is new in front is added. That gives energy
	// and `cross`, the product with the target, on the way
	for (i = low + 1; i <= high; i++)
	{
		if (cpu_has_sse())
		{
			__asm
			{
				mov ecx, excitation
				mov ebx, i
				neg ebx
				lea eax, [ecx + ebx*4]
				movss xmm0, [eax]
				shufps xmm0, xmm0, 0
				mov edi, filtered_now
				mov ebx, filter
				mov edx, target
				mov esi, filtered_last
				sub esi, 4
				mov ecx, count
				shr ecx, 2
				xorps xmm6, xmm6
				xorps xmm7, xmm7
			four:                   // new sample * filter + the last part one place earlier; xmm6 is the energy, xmm7 the product with the target
				movups xmm1, [ebx]
				mulps xmm1, xmm0
				add ebx, 16
				movups xmm4, [esi]
				addps xmm1, xmm4
				movups [edi], xmm1
				movaps xmm2, xmm1
				mulps xmm1, xmm1
				add esi, 16
				add edi, 16
				movups xmm5, [edx]
				mulps xmm2, xmm5
				addps xmm6, xmm1
				add edx, 16
				dec ecx
				addps xmm7, xmm2
				jne four
				// the four sums of each become one
				movaps xmm4, xmm6
				shufps xmm4, xmm4, 14
				addps xmm6, xmm4
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 14
				addps xmm7, xmm5
				movaps xmm4, xmm6
				shufps xmm4, xmm4, 1
				addps xmm6, xmm4
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 1
				addps xmm7, xmm5
				movss energy, xmm6
				movss cross, xmm7
			}
		}
		else
		{
			FILTER_NEXT_LAG_X87(filtered_now, filtered_last)
		}
		square = cross * cross;
		// Keep the largest cross * cross / energy; multiplied out, no division is needed
		if (square * best_energy > energy * best_square)
		{
			best_square = square;
			best_here = i;
			best_energy = energy;
		}
		swap = filtered_now;
		filtered_now = filtered_last;
		filtered_last = swap;
	}
	value = best_energy > 0.0f ? best_square / best_energy : 0.0f;
	better = 0;
	if (value > *best_value)
	{
		*best_value = value;
		*best_lag = best_here;
		better = 1;
	}
	return better;
}

// Lists the `number` whole lags of a range that fit best, the best one first, and their scores (`values`): how much of the target's energy
// each can take away, as in lag_search_range. Only peaks count, that is a lag that is better than the next one and not worse than the one
// before; at the ends of the range one neighbor is enough. The other lags get 0 and only fill places that are left. Only the search through
// all lags in lag_search calls this, and the encoder never asks for that one.
// @retail 0x35b2c2
void lag_search_candidates(const float *target, const float *excitation, const float *filter, int count, int low, int high, float *lags,
	int number, float *values)
{
	float scores[k_most_history];
	const float *next_score;
	int i, k, j;

	{
		float work[2][k_most_frame_samples];
		float energy, cross;
		float *now, *last, *swap;

		now = work[0];
		last = work[1];
		// 1. How well each lag fits, as in lag_search_range
		speech_convolve(last, excitation - low, filter, (short)count);
		cross = speech_dot_product(target, last, (short)count);
		energy = speech_dot_product(last, last, (short)count);
		if (energy > 0.0f)
			scores[low] = cross / energy * cross;
		else
			scores[low] = 0.0f;
		for (i = low + 1; i <= high; i++)
		{
			FILTER_NEXT_LAG_X87(now, last)
			if (energy > 0.0f)
				scores[i] = (cross * cross) / energy;
			else
				scores[i] = 0.0f;
			swap = now;
			now = last;
			last = swap;
		}
	}
	{
		// 2. The peaks among the scores; the other lags get 0
		float peaks[k_most_history];
		float was_rising = 1.0f;
		float *first_peak = &peaks[low];
		float *peak = first_peak;
		const float *score = &scores[low];

		for (i = low; i < high; i++)
		{
			next_score = score + 1;
			if (*score > *next_score)
			{
				*peak = *score * was_rising;
				was_rising = 0.0f;
			}
			else
			{
				*peak = 0.0f;
				was_rising = 1.0f;
			}
			peak++;
			score = next_score;
		}
		*peak = *score * was_rising;
		for (i = 0; i < number; i++)
		{
			lags[i] = (float)low;
			values[i] = -1.0f;
		}
		peak = first_peak;
		// 3. Sort them into the list
		for (i = low; i <= high; i++, peak++)
		{
			if (*peak > values[number - 1])
			{
				for (k = 0; k < number - 1; k++)
				{
					if (*peak > values[k])
						break;
				}
				for (j = number - 1; j > k; j--)
				{
					values[j] = values[j - 1];
					lags[j] = lags[j - 1];
				}
				values[k] = *peak;
				lags[k] = (float)i;
			}
		}
	}
}

// The lag for a code, as lag_from_code gives it, with the locals of lag_search.
#define LAG_OF_CODE(lag, code) \
	if (code < quarters) \
		lag = (float)(code * 0.25f + limits[0]); \
	else if (code < halves + quarters) \
		lag = (float)((code - quarters) * 0.5f + limits[1]); \
	else \
		lag = (float)(code - halves - quarters + limits[2]);

// Sets lowest and highest to the whole lags around the candidates that are not longer than `most`.
#define FIND_CANDIDATE_RANGE(most) \
	lowest = (int)limits[3]; \
	highest = 0; \
	for (i = 0; i < k_candidates; i++) \
	{ \
		if (candidates[i] <= most) \
		{ \
			if (candidates[i] < lowest) \
				lowest = (int)candidates[i]; \
			if (highest < candidates[i] + 1.0f) \
				highest = (int)(candidates[i] + 1.0f); \
		} \
	}

// Searches the lags that are `less` (a half, three quarters or a quarter) below the whole ones from lowest to highest. `row` is the filter that
// moves the excitation by that.
#define SEARCH_FRACTION(row, less) \
	excitation_interpolate(current, &phases[row][k_most_history], length, lowest, highest, row); \
	if (lag_search_range(target, &phases[row][k_most_history], filter, length, lowest, highest, &score, &best)) \
		best_lag = best - less;

// Finds the pitch lag of a part that fits the target best, in steps of a quarter, a half or a whole sample; `limits` as in lag_from_code. It
// gives the lag, its code (`index`) and the pitch part (`out`). `filter` is the impulse response that the part goes through before it is
// compared. It looks at the `range` codes around the first guess `lag`, and returns k_wmav_fail if that lies outside of the limits.
//
// `excitation` has k_most_history old samples and then the residual of the part, `count` samples, a multiple of 4 for SSE: a lag shorter
// than the part reads from there. If the lag has a fraction these are overwritten, though the parameter says const.
//
// `near_guess` must be k_search_near_guess. Without it all lags would be searched. As in the original that cannot work: `score` has room for
// one of the four scores that lag_search_candidates writes, and the others go over the variables next to it, among them `current`, the
// pointer to the old excitation; but no caller asks for it.
// @retail 0x35b4ec
HRESULT lag_search(const float *target, const float *excitation, const float *filter, short near_guess, word count, const float *limits, float *lag,
	short *index, float *out, word range)
{
	float phases[3][k_most_history + k_most_frame_samples];    // the old excitation moved by each fraction, see excitation_interpolate
	float candidates[k_candidates];
	float score;
	float best_lag, lowest_lag, highest_lag;
	int best, lowest, highest;                                 // codes in step 1, whole lags everywhere else
	int i, quarters, halves, wholes, half_range, phase, first_whole;
	int length;
	const float *current = excitation + k_most_history;

	if (near_guess == 0)
	{
		length = count;
		// All lags: the four best whole ones, then the fractions around them. Nobody calls it like that
		lag_search_candidates(target, current, filter, length, (int)limits[0], (int)limits[3], candidates, k_candidates, &score);
		best_lag = candidates[0];
		FIND_CANDIDATE_RANGE(limits[2])
		if (lowest <= highest)
		{
			// Halves. The same range is searched for each candidate, which finds nothing new after the first
			excitation_interpolate(current, &phases[k_half_less][k_most_history], length, lowest, highest, k_half_less);
			for (i = 0; i < k_candidates; i++)
			{
				if (candidates[i] <= limits[2]
					&& lag_search_range(target, &phases[k_half_less][k_most_history], filter, length, lowest, highest, &score, &best))
					best_lag = best - 0.5f;
			}
		}
		FIND_CANDIDATE_RANGE(limits[1])
		if (lowest <= highest)
		{
			// Quarters. The tests below ask for limits[2], though the range was made with limits[1]
			excitation_interpolate(current, &phases[k_three_quarters_less][k_most_history], length, lowest, highest, k_three_quarters_less);
			for (i = 0; i < k_candidates; i++)
			{
				if (candidates[i] <= limits[2]
					&& lag_search_range(target, &phases[k_three_quarters_less][k_most_history], filter, length, lowest, highest, &score, &best))
					best_lag = best - 0.75f;
			}
			excitation_interpolate(current, &phases[k_quarter_less][k_most_history], length, lowest, highest, k_quarter_less);
			for (i = 0; i < k_candidates; i++)
			{
				if (candidates[i] <= limits[2]
					&& lag_search_range(target, &phases[k_quarter_less][k_most_history], filter, length, lowest, highest, &score, &best))
					best_lag = best - 0.25f;
			}
		}
	}
	else
	{
		half_range = range >> 1;
		quarters = (int)((limits[1] - limits[0]) * 4.0f);
		halves = (int)((limits[2] - limits[1]) * 2.0f);
		wholes = (int)(limits[3] - limits[2]);
		if (*lag < limits[0] || *lag > limits[3])
			return k_wmav_fail;
		// 1. The range as codes, and from them its first and its last lag
		lag_to_code(*lag, limits, &best);
		lowest = best - half_range;
		if (lowest <= 0)
			lowest = 0;
		LAG_OF_CODE(lowest_lag, lowest)
		highest = best + half_range - 1;
		if (highest >= wholes + halves + quarters)
			highest = wholes + halves + quarters;
		LAG_OF_CODE(highest_lag, highest)
		// 2. The whole lags in it, then halves and quarters where the limits allow them; the best of all stays in best_lag. A search for a
		// fraction counts whole lags too, those of the moved excitation: the limits plus 0.5, 0.75 or 0.25, the lower one rounded up (0.8 more
		// and cut off)
		first_whole = (int)(lowest_lag + 0.800000012f);
		length = count;
		score = -1.0f;
		best = first_whole;
		lag_search_range(target, current, filter, length, first_whole, (int)highest_lag, &score, &best);
		best_lag = (float)best;
		if (limits[2] - 0.5f + 0.200000003f > lowest_lag)
		{
			lowest = (int)(lowest_lag + 1.29999995f);
			highest = (int)(highest_lag + 0.5f);
			highest = (int)MIN((float)highest, limits[2]);
			SEARCH_FRACTION(k_half_less, 0.5f)
			if (limits[1] - 0.600000024f > lowest_lag)
			{
				lowest = (int)(lowest_lag + 1.54999995f);
				highest = (int)(highest_lag + 0.75f);
				highest = (int)MIN((float)highest, limits[1]);
				SEARCH_FRACTION(k_three_quarters_less, 0.75f)
			}
			if (lowest_lag < limits[1])
			{
				lowest = (int)(lowest_lag + 1.04999995f);
				highest = (int)(highest_lag + 0.25f);
				highest = (int)MIN((float)highest, limits[1]);
				SEARCH_FRACTION(k_quarter_less, 0.25f)
			}
		}
	}
	{
		// 3. Which fraction it is, and the pitch part from the excitation moved by it
		float whole = (float)(int)(best_lag + 0.800000012f);
		const float *history;

		if (whole - 0.600000024f > best_lag)
			phase = k_three_quarters_less;
		else if (whole - 0.400000006f > best_lag)
			phase = k_half_less;
		else if (best_lag < whole - 0.200000003f)
			phase = k_quarter_less;
		else
			phase = k_whole_lag;
		if (phase == k_whole_lag)
			history = current;
		else
			history = &phases[phase][k_most_history];
		adaptive_code_store(history, out, (float *)current, best_lag, length, phase);
	}
	*lag = best_lag;
	lag_to_code(best_lag, limits, &best);
	*index = (short)best;
	return k_wmav_ok;
}
