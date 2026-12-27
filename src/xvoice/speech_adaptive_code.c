// The adaptive code, the old excitation a pitch lag ago: begin with lag_search for the encoder and adaptive_code_decode for the decoder. Lags
// go in steps of a quarter, a half or a whole sample; g_excitation_filters_4 holds the filters between samples.
// @flags /O1 /Oi
#include "wmav_lib.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define k_history 416

int cpu_has_sse(void);
void speech_convolve(float *out, const float *a, const float *b, short count);
float speech_dot_product(const float *a, const float *b, short count);

extern const float g_excitation_filters_8[8][17];  // interpolation filters, an eighth of a sample apart
extern const float g_excitation_filters_4[3][16];      // interpolation filters of the adaptive code book

// The old excitation as it was a pitch lag ago, with a lag in fractions of a sample.
// @retail 0x343271
void excitation_at_lag(float *out, const float *excitation, float lag)
{
	short whole = (short)(lag + 0.5f);
	short part = (short)((whole - lag) * 8.0f + 4.5f);
	const float *from;
	const float *filter;
	short i;

	whole -= part / 8;
	part %= 8;
	excitation += -8 - whole;
	*out = 0.0f;
	for (i = 0; i < 17; i++)
		*out += g_excitation_filters_8[part][16 - i] * excitation[16 - i];
}

// The old excitation along a pitch that changes from sample to sample.
// @retail 0x34353e
void adaptive_code_along_lags(float *excitation, short count, const float *lags)
{
	short i;

	for (i = 0; i < count; i++)
		excitation_at_lag(excitation + i, excitation + i, lags[i]);
}

// The old excitation at a lag in quarters of a sample. For a fraction the result goes to `excitation` too.
// @retail 0x352043
void adaptive_code_decode(float *excitation, word count, float *output, float lag)
{
	short whole = (short)(lag + 0.8f);
	const float *filter;
	short row, i, j, n;

	if (lag < whole - 0.6f)
		row = 1;
	else if (lag < whole - 0.4f)
		row = 0;
	else if (lag < whole - 0.2f)
		row = 2;
	else
	{
		row = -1;
		n = whole < count ? whole : count;
		for (i = 0; i < n; i++)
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
				for (j = 0; j < 16; j++)
					excitation[i] = (filter[j] * excitation[i - whole - 7 + j]) + excitation[i];
				output[i] = excitation[i];
			}
		}
	}
}

// From the number of a pitch lag to the lag. Returns 0, and the longest lag, for a number that is too large.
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

// The number of a pitch lag: quarters of a sample first, then halves, then whole ones.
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

// The old excitation at the lag that was found, as the decoder will make it.
// @retail 0x35ae04
void adaptive_code_store(const float *excitation, float *output, float *history, float lag, int count, int phase)
{
	int whole = (int)(lag + 0.800000012f);
	const float *filter;
	int i, ready;
	short k;

	if (phase == 3)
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
				for (k = 0; k < 16; k++)
					history[i] += history[i - whole - 7 + k] * filter[k];
				output[i] = history[i];
			}
		}
	}
}

// The old excitation, moved by a fraction of a sample, for a whole range of lags.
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
			for (k = 0; k < 16; k++)
				output[i] += filter[k] * excitation[i - 7 + k];
		}
	}
}

// Compares the lags of a range; returns 1 if one of them is better than the best so far.
// @retail 0x35b0af
int lag_search_range(const float *target, const float *excitation, const float *filter, int count, int low, int high, float *best_value, int *best_lag)
{
	float work[2][161];
	float energy, cross, best_energy, best, value, square;
	float *now, *last, *swap;
	int i, best_i;
	int better;

	work[0][0] = 0.0f;
	work[1][0] = 0.0f;
	now = &work[0][1];
	last = &work[1][1];
	speech_convolve(last, excitation - low, filter, (short)count);
	cross = speech_dot_product(target, last, (short)count);
	best_energy = energy = speech_dot_product(last, last, (short)count);
	best = cross * cross;
	best_i = low;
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
				mov edi, now
				mov ebx, filter
				mov edx, target
				mov esi, last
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
		}
		square = cross * cross;
		if (square * best_energy > energy * best)
		{
			best = square;
			best_i = i;
			best_energy = energy;
		}
		swap = now;
		now = last;
		last = swap;
	}
	value = best_energy > 0.0f ? best / best_energy : 0.0f;
	better = 0;
	if (value > *best_value)
	{
		*best_value = value;
		*best_lag = best_i;
		better = 1;
	}
	return better;
}

// The lags of a range that fit best, a given number of them. Only lag_search calls it, in a way that nobody asks for.
// @retail 0x35b2c2
void lag_search_candidates(const float *target, const float *excitation, const float *filter, int count, int low, int high, float *lags,
	int number, float *values)
{
	float scores[416];
	const float *next;
	int i, k, n;

	{
		float work[2][160];
		float energy, cross;
		float *now, *last, *swap;

		now = work[0];
		last = work[1];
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
		float peaks[416];
		float rising = 1.0f;
		float *start = &peaks[low];
		float *peak = start;
		const float *from = &scores[low];

		for (i = low; i < high; i++)
		{
			next = from + 1;
			if (*from > *next)
			{
				*peak = *from * rising;
				rising = 0.0f;
			}
			else
			{
				*peak = 0.0f;
				rising = 1.0f;
			}
			peak++;
			from = next;
		}
		*peak = *from * rising;
		for (i = 0; i < number; i++)
		{
			lags[i] = (float)low;
			values[i] = -1.0f;
		}
		peak = start;
		for (i = low; i <= high; i++, peak++)
		{
			if (*peak > values[number - 1])
			{
				for (k = 0; k < number - 1; k++)
				{
					if (*peak > values[k])
						break;
				}
				for (n = number - 1; n > k; n--)
				{
					values[n] = values[n - 1];
					lags[n] = lags[n - 1];
				}
				values[k] = *peak;
				lags[k] = (float)i;
			}
		}
	}
}

// Finds the lag near a first guess that fits the target best, in steps of a quarter, a half or a whole sample. k_wmav_fail if the
// guess is out of range.
// @retail 0x35b4ec
HRESULT lag_search(const float *target, const float *excitation, const float *filter, short again, word count, const float *limits, float *lag,
	short *index, float *out, word range)
{
	float phases[3][k_history + 160];
	float candidates[4];
	float score;
	float best_lag, from, to;
	int best, low, high, i, quarters, halves, wholes, span, phase, near_lag;
	int length;
	const float *current = excitation + k_history;

	if (again == 0)
	{
		length = count;
		lag_search_candidates(target, current, filter, length, (int)limits[0], (int)limits[3], candidates, 4, &score);
		best_lag = candidates[0];
		low = (int)limits[3];
		high = 0;
		for (i = 0; i < 4; i++)
		{
			if (candidates[i] <= limits[2])
			{
				if (candidates[i] < low)
					low = (int)candidates[i];
				if (high < candidates[i] + 1.0f)
					high = (int)(candidates[i] + 1.0f);
			}
		}
		if (low <= high)
		{
			excitation_interpolate(current, &phases[0][k_history], length, low, high, 0);
			for (i = 0; i < 4; i++)
			{
				if (candidates[i] <= limits[2] && lag_search_range(target, &phases[0][k_history], filter, length, low, high, &score, &best))
					best_lag = best - 0.5f;
			}
		}
		low = (int)limits[3];
		high = 0;
		for (i = 0; i < 4; i++)
		{
			if (candidates[i] <= limits[1])
			{
				if (candidates[i] < low)
					low = (int)candidates[i];
				if (high < candidates[i] + 1.0f)
					high = (int)(candidates[i] + 1.0f);
			}
		}
		if (low <= high)
		{
			excitation_interpolate(current, &phases[1][k_history], length, low, high, 1);
			for (i = 0; i < 4; i++)
			{
				if (candidates[i] <= limits[2] && lag_search_range(target, &phases[1][k_history], filter, length, low, high, &score, &best))
					best_lag = best - 0.75f;
			}
			excitation_interpolate(current, &phases[2][k_history], length, low, high, 2);
			for (i = 0; i < 4; i++)
			{
				if (candidates[i] <= limits[2] && lag_search_range(target, &phases[2][k_history], filter, length, low, high, &score, &best))
					best_lag = best - 0.25f;
			}
		}
	}
	else
	{
		span = range >> 1;
		quarters = (int)((limits[1] - limits[0]) * 4.0f);
		halves = (int)((limits[2] - limits[1]) * 2.0f);
		wholes = (int)(limits[3] - limits[2]);
		if (*lag < limits[0] || *lag > limits[3])
			return k_wmav_fail;
		lag_to_code(*lag, limits, &best);
		low = best - span;
		if (low <= 0)
			low = 0;
		if (low < quarters)
			from = (float)(low * 0.25f + limits[0]);
		else if (low < halves + quarters)
			from = (float)((low - quarters) * 0.5f + limits[1]);
		else
			from = (float)(low - halves - quarters + limits[2]);
		high = best + span - 1;
		if (high >= wholes + halves + quarters)
			high = wholes + halves + quarters;
		if (high < quarters)
			to = high * 0.25f + limits[0];
		else if (high < halves + quarters)
			to = (high - quarters) * 0.5f + limits[1];
		else
			to = high - halves - quarters + limits[2];
		near_lag = (int)(from + 0.800000012f);
		length = count;
		score = -1.0f;
		best = near_lag;
		lag_search_range(target, current, filter, length, near_lag, (int)to, &score, &best);
		best_lag = (float)best;
		if (limits[2] - 0.5f + 0.200000003f > from)
		{
			low = (int)(from + 1.29999995f);
			high = (int)(to + 0.5f);
			high = (int)MIN((float)high, limits[2]);
			excitation_interpolate(current, &phases[0][k_history], length, low, high, 0);
			if (lag_search_range(target, &phases[0][k_history], filter, length, low, high, &score, &best))
				best_lag = best - 0.5f;
			if (limits[1] - 0.600000024f > from)
			{
				low = (int)(from + 1.54999995f);
				high = (int)(to + 0.75f);
				high = (int)MIN((float)high, limits[1]);
				excitation_interpolate(current, &phases[1][k_history], length, low, high, 1);
				if (lag_search_range(target, &phases[1][k_history], filter, length, low, high, &score, &best))
					best_lag = best - 0.75f;
			}
			if (from < limits[1])
			{
				low = (int)(from + 1.04999995f);
				high = (int)(to + 0.25f);
				high = (int)MIN((float)high, limits[1]);
				excitation_interpolate(current, &phases[2][k_history], length, low, high, 2);
				if (lag_search_range(target, &phases[2][k_history], filter, length, low, high, &score, &best))
					best_lag = best - 0.25f;
			}
		}
	}
	{
		float whole = (float)(int)(best_lag + 0.800000012f);
		const float *history;

		if (whole - 0.600000024f > best_lag)
			phase = 1;
		else if (whole - 0.400000006f > best_lag)
			phase = 0;
		else if (best_lag < whole - 0.200000003f)
			phase = 2;
		else
			phase = 3;
		if (phase == 3)
			history = current;
		else
			history = &phases[phase][k_history];
		adaptive_code_store(history, out, (float *)current, best_lag, length, phase);
	}
	*lag = best_lag;
	lag_to_code(best_lag, limits, &best);
	*index = (short)best;
	return k_wmav_ok;
}
