// The adaptive code, or pitch part: the old excitation a pitch lag ago. Begin with lag_search for the encoder and
// adaptive_code_decode for the decoder. Lags go in steps of a quarter, a half or a whole sample; for the fractions
// g_excitation_filters_4 has the filters that give values between samples.
// @flags /O1 /Oi
#include "wmav_lib.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))

#define k_filter_taps 16                                  // of the filters between samples, 7 before the place, 8 after it
#define k_candidates 4
#define k_whole_lag 3                                     // `phase` of a lag without a fraction; the others are rows of g_excitation_filters_4

int cpu_has_sse(void);
void speech_convolve(float *out, const float *a, const float *b, short count);
float speech_dot_product(const float *a, const float *b, short count);

extern const float g_excitation_filters_8[8][17];  // interpolation filters, an eighth of a sample apart
extern const float g_excitation_filters_4[3][k_filter_taps];      // the same, for a half (0), three quarters (1) and a quarter (2)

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

// Makes the decoder's pitch part in `output`: `count` samples of the excitation a lag ago, the lag in quarters of a sample.
// For a fraction the result is written after the old excitation too, since a lag shorter than the part needs the new samples
// again.
// @retail 0x352043
void adaptive_code_decode(float *excitation, word count, float *output, float lag)
{
	short whole = (short)(lag + 0.8f);
	const float *filter;
	short row, i, j, old_samples;

	// `whole` is the lag rounded up; what is missing to it chooses the filter: three quarters 1, a half 0, a quarter 2
	if (lag < whole - 0.6f)
		row = 1;
	else if (lag < whole - 0.4f)
		row = 0;
	else if (lag < whole - 0.2f)
		row = 2;
	else
	{
		row = -1;
		old_samples = whole < count ? whole : count;
		for (i = 0; i < old_samples; i++)
			output[i] = excitation[i - whole];
		for (; i < count; i++)
			output[i] = output[i - whole];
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
				mov eax, 0xfffffff9
				movsx ecx, whole
				sub eax, ecx
				lea esi, [ebx + eax*4]
				movsx ecx, count
			next_sample:
				xorps xmm7, xmm7
				movups xmm4, xmmword ptr [esi]
				mulps xmm4, xmm0
				movups xmm5, xmmword ptr [esi + 0x10]
				mulps xmm5, xmm1
				addps xmm7, xmm4
				movups xmm6, xmmword ptr [esi + 0x20]
				mulps xmm6, xmm2
				addps xmm7, xmm5
				add edi, 4
				add edx, 4
				movups xmm4, xmmword ptr [esi + 0x30]
				mulps xmm4, xmm3
				addps xmm7, xmm6
				add esi, 4
				dec ecx
				addps xmm7, xmm4
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 0xe
				addps xmm7, xmm5
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 1
				addps xmm7, xmm5
				movss [edi], xmm7
				movss [edx], xmm7
				jne next_sample
			}
		}
		else
		{
			for (i = 0; i < count; i++)
			{
				excitation[i] = 0.0f;
				for (j = 0; j < k_filter_taps; j++)
					excitation[i] = (filter[j] * excitation[i - whole - 7 + j]) + excitation[i];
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

// Writes the pitch part at the lag that was found to `output`, as the decoder will make it. If `phase` is 3 (a whole lag),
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
		ready = MIN(whole, count);
		for (i = 0; i < ready; i++)
			output[i] = excitation[i - whole];
		for (; i < count; i++)
			output[i] = output[i - whole];
	}
	else
	{
		filter = g_excitation_filters_4[phase];
		// So many samples need no new ones and are ready
		ready = MIN(whole - 8, count);
		for (i = 0; i < ready; i++)
			output[i] = history[i] = excitation[i - whole];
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
				sub eax, 7
				sub eax, whole
				mov ebx, history
				lea esi, [ebx + eax*4]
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
				add edi, 4
				add edx, 4
				movups xmm4, [esi + 48]
				mulps xmm4, xmm3
				addps xmm7, xmm6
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
				movss [edx], xmm7
				jne next
			done:
			}
		}
		else
		{
			for (; i < count; i++)
			{
				history[i] = 0.0f;
				for (k = 0; k < k_filter_taps; k++)
					history[i] += history[i - whole - 7 + k] * filter[k];
				output[i] = history[i];
			}
		}
	}
}

// Moves the old excitation by a fraction of a sample (`phase`, a row of g_excitation_filters_4), as much of it as a part of
// `count` samples needs for lags from `shortest` to `longest`. A value has the same place in `output` as in `excitation`.
// @retail 0x35afbc
void excitation_interpolate(const float *excitation, float *output, int count, int shortest, int longest, int phase)
{
	const float *filter = g_excitation_filters_4[phase];
	int i;
	short k;

	if (cpu_has_sse())
	{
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
			mov eax, -7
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
				output[i] += filter[k] * excitation[i - 7 + k];
		}
	}
}

// Compares the whole lags from `low` to `high`: how much of the target's energy can the old excitation at the lag take away,
// after the filter? If one of them does better than `best_value`, it replaces that and `best_lag`, and the result is 1, else
// 0. For fractions the caller moves the excitation and corrects the lag. `count` must be a multiple of 4, for SSE.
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
			four:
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
			__asm
			{
				mov ecx, excitation
				mov ebx, i
				neg ebx
				lea eax, [ecx + ebx*4]
				mov edi, filtered_now
				mov ebx, filter
				mov edx, target
				fld dword ptr [eax]
				fst dword ptr [edi]
				fmul st(0), st
				mov esi, filtered_last
				add ebx, 4
				add edi, 4
				fld dword ptr [eax]
				fmul dword ptr [edx]
				add edx, 4
				mov ecx, count
				dec ecx
			one:
				fld dword ptr [eax]
				fmul dword ptr [ebx]
				add ebx, 4
				fadd dword ptr [esi]
				fst dword ptr [edi]
				fld st(0)
				fmul dword ptr [edx]
				add esi, 4
				add edi, 4
				faddp st(2), st
				fmul st(0), st
				add edx, 4
				dec ecx
				faddp st(2), st
				jne one
				fstp cross
				fstp energy
			}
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

// Lists the `number` whole lags of a range that fit best, the best one first, with what they reach (`values`). Only peaks
// count: a lag that is better than the next one and not worse than the one before. The other lags get 0 and only fill places
// that are left. Only the search through all lags in lag_search calls this, and nobody asks for that.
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
			__asm
			{
				mov ecx, excitation
				mov ebx, i
				neg ebx
				lea eax, [ecx + ebx*4]
				mov edi, now
				mov ebx, filter
				mov edx, target
				fld dword ptr [eax]
				fst dword ptr [edi]
				fmul st(0), st
				mov esi, last
				add ebx, 4
				add edi, 4
				fld dword ptr [eax]
				fmul dword ptr [edx]
				add edx, 4
				mov ecx, count
				dec ecx
			one:
				fld dword ptr [eax]
				fmul dword ptr [ebx]
				add ebx, 4
				fadd dword ptr [esi]
				fst dword ptr [edi]
				fld st(0)
				fmul dword ptr [edx]
				add esi, 4
				add edi, 4
				faddp st(2), st
				fmul st(0), st
				add edx, 4
				dec ecx
				faddp st(2), st
				jne one
				fstp cross
				fstp energy
			}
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

// Finds the pitch lag of a part that fits the target best, in steps of a quarter, a half or a whole sample; `limits` as in
// lag_from_code. It gives the lag, its code (`index`) and the pitch part (`out`). `excitation` begins with k_most_history old
// samples; the `count` values after them are written, though the parameter says const, if the lag has a fraction.
// With `near_guess`, which the encoder always sets, it looks at the `range` codes around the first guess `lag`; k_wmav_fail
// if that lies outside of the limits. Without it, it would look through all lags.
// @retail 0x35b4ec
HRESULT lag_search(const float *target, const float *excitation, const float *filter, short near_guess, word count, const float *limits, float *lag,
	short *index, float *out, word range)
{
	float phases[3][k_most_history + k_most_frame_samples];
	float candidates[k_candidates];
	float score;
	float best_lag, lowest_lag, highest_lag;
	int best, lowest, highest, i, quarters, halves, wholes, half_range, phase, first_whole;
	int length;
	const float *current = excitation + k_most_history;

	if (near_guess == 0)
	{
		length = count;
		// All lags: the four best whole ones, then the fractions around them. Nobody calls it like that, and it would not work: the list of
		// values has room for one number, `score`, instead of four.
		lag_search_candidates(target, current, filter, length, (int)limits[0], (int)limits[3], candidates, k_candidates, &score);
		best_lag = candidates[0];
		lowest = (int)limits[3];
		highest = 0;
		for (i = 0; i < k_candidates; i++)
		{
			if (candidates[i] <= limits[2])
			{
				if (candidates[i] < lowest)
					lowest = (int)candidates[i];
				if (highest < candidates[i] + 1.0f)
					highest = (int)(candidates[i] + 1.0f);
			}
		}
		if (lowest <= highest)
		{
			// Halves. As in the original, the same range is searched for each candidate
			excitation_interpolate(current, &phases[0][k_most_history], length, lowest, highest, 0);
			for (i = 0; i < k_candidates; i++)
			{
				if (candidates[i] <= limits[2] && lag_search_range(target, &phases[0][k_most_history], filter, length, lowest, highest, &score, &best))
					best_lag = best - 0.5f;
			}
		}
		lowest = (int)limits[3];
		highest = 0;
		for (i = 0; i < k_candidates; i++)
		{
			if (candidates[i] <= limits[1])
			{
				if (candidates[i] < lowest)
					lowest = (int)candidates[i];
				if (highest < candidates[i] + 1.0f)
					highest = (int)(candidates[i] + 1.0f);
			}
		}
		if (lowest <= highest)
		{
			// Quarters. As in the original, the tests below ask for limits[2] and not for limits[1]
			excitation_interpolate(current, &phases[1][k_most_history], length, lowest, highest, 1);
			for (i = 0; i < k_candidates; i++)
			{
				if (candidates[i] <= limits[2] && lag_search_range(target, &phases[1][k_most_history], filter, length, lowest, highest, &score, &best))
					best_lag = best - 0.75f;
			}
			excitation_interpolate(current, &phases[2][k_most_history], length, lowest, highest, 2);
			for (i = 0; i < k_candidates; i++)
			{
				if (candidates[i] <= limits[2] && lag_search_range(target, &phases[2][k_most_history], filter, length, lowest, highest, &score, &best))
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
		if (lowest < quarters)
			lowest_lag = (float)(lowest * 0.25f + limits[0]);
		else if (lowest < halves + quarters)
			lowest_lag = (float)((lowest - quarters) * 0.5f + limits[1]);
		else
			lowest_lag = (float)(lowest - halves - quarters + limits[2]);
		highest = best + half_range - 1;
		if (highest >= wholes + halves + quarters)
			highest = wholes + halves + quarters;
		if (highest < quarters)
			highest_lag = highest * 0.25f + limits[0];
		else if (highest < halves + quarters)
			highest_lag = (highest - quarters) * 0.5f + limits[1];
		else
			highest_lag = highest - halves - quarters + limits[2];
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
			excitation_interpolate(current, &phases[0][k_most_history], length, lowest, highest, 0);
			if (lag_search_range(target, &phases[0][k_most_history], filter, length, lowest, highest, &score, &best))
				best_lag = best - 0.5f;
			if (limits[1] - 0.600000024f > lowest_lag)
			{
				lowest = (int)(lowest_lag + 1.54999995f);
				highest = (int)(highest_lag + 0.75f);
				highest = (int)MIN((float)highest, limits[1]);
				excitation_interpolate(current, &phases[1][k_most_history], length, lowest, highest, 1);
				if (lag_search_range(target, &phases[1][k_most_history], filter, length, lowest, highest, &score, &best))
					best_lag = best - 0.75f;
			}
			if (lowest_lag < limits[1])
			{
				lowest = (int)(lowest_lag + 1.04999995f);
				highest = (int)(highest_lag + 0.25f);
				highest = (int)MIN((float)highest, limits[1]);
				excitation_interpolate(current, &phases[2][k_most_history], length, lowest, highest, 2);
				if (lag_search_range(target, &phases[2][k_most_history], filter, length, lowest, highest, &score, &best))
					best_lag = best - 0.25f;
			}
		}
	}
	{
		// 3. Which fraction it is, and the pitch part from the excitation moved by it
		float whole = (float)(int)(best_lag + 0.800000012f);
		const float *history;

		if (whole - 0.600000024f > best_lag)
			phase = 1;
		else if (whole - 0.400000006f > best_lag)
			phase = 0;
		else if (best_lag < whole - 0.200000003f)
			phase = 2;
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
