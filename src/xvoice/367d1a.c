// Speech codec wmav: fixed code book. The pulses are searched track by track, one or two at a time; the best combinations of a track are
// kept for the next one. Best is the largest correlation * correlation / energy.
// @flags /O1 /Oi
#include "wmav_lib.h"

#define FRAME 80

typedef struct                  // 0x94 bytes: pulses chosen so far
{
	short positions[20];         // 0x0
	short count;                 // 0x28
	int signs[20];               // 0x2c
	float correlation;           // 0x7c  of the pulses with the target
	int unknown_80[2];
	float energy;                // 0x88  of the filtered pulses
	float ratio;                 // 0x8c  correlation * correlation / energy
	int unknown_90;
} s_pulses;

int g_SupportSSE1(void);

void filter_corr(float *out, const float *target, const float *impulse, short count)
{
	short i, j;
	float sum;
	const float *p, *q;
	float *to = out;

	for (i = 0; i < count; i++, to++)
	{
		*to = 0.0f;
		sum = 0.0f;
		p = impulse;
		q = target + i;
		for (j = count - i; j != 0; j--)
			sum += *q++ * *p++;
		*to = sum;
	}
}

// every candidate again with all signs turned
#define MIRROR(candidates, count) \
	for (i = count; i < count * 2; i++) \
	{ \
		for (k = 0; k < candidates[i - count].count; k++) \
		{ \
			candidates[i].positions[k] = candidates[i - count].positions[k]; \
			candidates[i].signs[k] = -candidates[i - count].signs[k]; \
		} \
		candidates[i].correlation = -candidates[i - count].correlation; \
		candidates[i].energy = candidates[i - count].energy; \
		candidates[i].ratio = candidates[i - count].ratio; \
		candidates[i].count = candidates[i - count].count; \
	} \
	count *= 2;

// what the pulses of an older track give
#define START(candidate) \
	old_count = candidate.count; \
	old_correlation = candidate.correlation; \
	old_energy = candidate.energy; \
	positions = candidate.positions; \
	signs = candidate.signs;

#define ADD_PULSE \
	correlation = old_correlation + target[p]; \
	energy = old_energy + matrix[p * FRAME + p]; \
	for (j = 0; j < old_count; j++) \
		energy += (matrix[positions[j] * FRAME + p] * 2.0f) * signs[j];

// the worst of the kept combinations makes room, the list stays sorted by ratio
#define INSERT \
	for (k = keep - 1; k >= 1; k--) \
		if (ratio < sorted[k - 1]->ratio) \
			break; \
	pulses = sorted[keep - 1]; \
	for (m = keep - 1; m > k; m--) \
		sorted[m] = sorted[m - 1]; \
	sorted[k] = pulses;

#define COPY(to, candidate) \
	for (j = 0; j < old_count; j++) \
	{ \
		to->positions[j] = candidate.positions[j]; \
		to->signs[j] = candidate.signs[j]; \
	}

#define STORE_ONE(to, at) \
	to->positions[at] = p; \
	to->signs[at] = 1; \
	to->count = at + 1;

#define STORE_RATIO(to, new_correlation, new_energy) \
	to->correlation = new_correlation; \
	to->energy = new_energy; \
	to->ratio = ratio;

#define STORE_ENERGY(to, new_correlation, new_energy) \
	to->correlation = new_correlation; \
	to->energy = new_energy;

#define STORE_SAME(to, at) \
	to->positions[at] = to->positions[at + 1] = p; \
	to->signs[at] = to->signs[at + 1] = 1; \
	to->count = at + 2;

#define STORE_EQUAL(to, at) \
	to->positions[at] = p; \
	to->positions[at + 1] = q; \
	to->signs[at] = to->signs[at + 1] = 1; \
	to->count = at + 2;

#define STORE_OPPOSITE(to, at) \
	to->positions[at] = p; \
	to->positions[at + 1] = q; \
	to->signs[at] = 1; \
	to->signs[at + 1] = -1; \
	to->count = at + 2;

// two pulses at places p and q of the track; the second one takes both signs
void SearchTrackTwoPulsesSearchSignsIndepOpt(const float *target, const float *matrix, const short *track, short track_count,
	short count, short keep, s_pulses *candidates, short mirror, short mode)
{
	s_pulses work[20];
	s_pulses *sorted[20];
	s_pulses *pulses;
	short step = track[1] - track[0];
	short end = track[track_count - 1] + 1;
	float best, ratio, correlation, energy, square, old_correlation, old_energy;
	int i, j, k, m;
	short p, q, old_count;
	float difference, difference_energy, sum, cross, change, first;
	const short *positions;
	const int *signs;

	if (mirror)
	{
		MIRROR(candidates, count)
	}
	ratio = -3.402823466e+38f;
	for (i = 0; i < keep; i++)
	{
		sorted[i] = &work[i];
		work[i].ratio = ratio;
	}
	best = ratio;
	if (keep == 1)
	{
		pulses = sorted[0];
		if (mode == 0)
		{
			for (p = track[0]; p < end; p += step)
			{
				correlation = (float)(target[p] * 2.0f);
				energy = (float)(matrix[p * FRAME + p] * 4.0f);
				square = correlation * correlation;
				if (square > best * energy)
				{
					ratio = square / energy;
					STORE_RATIO(pulses, correlation, energy)
					STORE_SAME(pulses, 0)
					best = ratio;
				}
				for (q = p + step; q < end; q += step)
				{
					first = target[p];
					difference = first - target[q];
					correlation = first + target[q];
					sum = matrix[p * FRAME + p] + matrix[q * FRAME + q];
					cross = matrix[p * FRAME + q] * 2.0f;
					difference_energy = sum - cross;
					energy = sum + cross;
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						STORE_RATIO(pulses, correlation, energy)
						STORE_EQUAL(pulses, 0)
						best = ratio;
					}
					square = difference * difference;
					if (square > best * difference_energy)
					{
						ratio = square / difference_energy;
						STORE_RATIO(pulses, difference, difference_energy)
						STORE_OPPOSITE(pulses, 0)
						best = ratio;
					}
				}
			}
		}
		if (mode == 1)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					correlation = (float)(target[p] * 2.0f) + old_correlation;
					energy = (float)(matrix[p * FRAME + p] * 4.0f) + old_energy;
					for (j = 0; j < old_count; j++)
						energy += (matrix[positions[j] * FRAME + p] * 4.0f) * signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_SAME(pulses, old_count)
						best = ratio;
					}
					for (q = p + step; q < end; q += step)
					{
						difference = (old_correlation + target[p]) - target[q];
						correlation = (old_correlation + target[p]) + target[q];
						sum = (old_energy + matrix[p * FRAME + p]) + matrix[q * FRAME + q];
						cross = matrix[p * FRAME + q] * 2.0f;
						difference_energy = sum - cross;
						energy = sum + cross;
						for (j = 0; j < old_count; j++)
						{
							change = (matrix[positions[j] * FRAME + p] * 2.0f) * signs[j];
							energy += change;
							difference_energy += change;
							change = (matrix[positions[j] * FRAME + q] * 2.0f) * signs[j];
							energy += change;
							difference_energy -= change;
						}
						square = correlation * correlation;
						if (square > best * energy)
						{
							ratio = square / energy;
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, correlation, energy)
							STORE_EQUAL(pulses, old_count)
							best = ratio;
						}
						square = difference * difference;
						if (square > best * difference_energy)
						{
							ratio = square / difference_energy;
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, difference, difference_energy)
							STORE_OPPOSITE(pulses, old_count)
							best = ratio;
						}
					}
				}
			}
		}
		if (mode == 2)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					correlation = (float)(target[p] * 2.0f) + old_correlation;
					energy = (float)(matrix[p * FRAME + p] * 4.0f) + old_energy;
					for (j = 0; j < old_count; j++)
						energy += (matrix[positions[j] * FRAME + p] * 4.0f) * signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_SAME(pulses, old_count)
						best = ratio;
					}
					for (q = p + step; q < end; q += step)
					{
						difference = (old_correlation + target[p]) - target[q];
						correlation = (old_correlation + target[p]) + target[q];
						sum = (old_energy + matrix[p * FRAME + p]) + matrix[q * FRAME + q];
						cross = matrix[p * FRAME + q] * 2.0f;
						difference_energy = sum - cross;
						energy = sum + cross;
						for (j = 0; j < old_count; j++)
						{
							change = (matrix[positions[j] * FRAME + p] * 2.0f) * signs[j];
							energy += change;
							difference_energy += change;
							change = (matrix[positions[j] * FRAME + q] * 2.0f) * signs[j];
							energy += change;
							difference_energy -= change;
						}
						square = correlation * correlation;
						if (square > best * energy)
						{
							ratio = square / energy;
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, correlation, energy)
							STORE_EQUAL(pulses, old_count)
							best = ratio;
						}
						square = difference * difference;
						if (square > best * difference_energy)
						{
							ratio = square / difference_energy;
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, difference, difference_energy)
							STORE_OPPOSITE(pulses, old_count)
							best = ratio;
						}
					}
				}
			}
			pulses->ratio = best;
		}
	}
	else
	{
		if (mode == 0)
		{
			for (p = track[0]; p < end; p += step)
			{
				correlation = (float)(target[p] * 2.0f);
				energy = (float)(matrix[p * FRAME + p] * 4.0f);
				square = correlation * correlation;
				if (square > best * energy)
				{
					ratio = square / energy;
					INSERT
					STORE_RATIO(pulses, correlation, energy)
					STORE_SAME(pulses, 0)
					best = sorted[keep - 1]->ratio;
				}
				for (q = p + step; q < end; q += step)
				{
					first = target[p];
					difference = first - target[q];
					correlation = first + target[q];
					sum = matrix[p * FRAME + p] + matrix[q * FRAME + q];
					cross = matrix[p * FRAME + q] * 2.0f;
					difference_energy = sum - cross;
					energy = sum + cross;
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						INSERT
						STORE_RATIO(pulses, correlation, energy)
						STORE_EQUAL(pulses, 0)
						best = sorted[keep - 1]->ratio;
					}
					square = difference * difference;
					if (square > best * difference_energy)
					{
						ratio = square / difference_energy;
						INSERT
						STORE_RATIO(pulses, difference, difference_energy)
						STORE_OPPOSITE(pulses, 0)
						best = sorted[keep - 1]->ratio;
					}
				}
			}
		}
		if (mode == 1)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					correlation = (float)(target[p] * 2.0f) + old_correlation;
					energy = (float)(matrix[p * FRAME + p] * 4.0f) + old_energy;
					for (j = 0; j < old_count; j++)
						energy += (matrix[positions[j] * FRAME + p] * 4.0f) * signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						INSERT
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_SAME(pulses, old_count)
						best = sorted[keep - 1]->ratio;
					}
					for (q = p + step; q < end; q += step)
					{
						difference = (old_correlation + target[p]) - target[q];
						correlation = (old_correlation + target[p]) + target[q];
						sum = (old_energy + matrix[p * FRAME + p]) + matrix[q * FRAME + q];
						cross = matrix[p * FRAME + q] * 2.0f;
						difference_energy = sum - cross;
						energy = sum + cross;
						for (j = 0; j < old_count; j++)
						{
							change = (matrix[positions[j] * FRAME + p] * 2.0f) * signs[j];
							energy += change;
							difference_energy += change;
							change = (matrix[positions[j] * FRAME + q] * 2.0f) * signs[j];
							energy += change;
							difference_energy -= change;
						}
						square = correlation * correlation;
						if (square > best * energy)
						{
							ratio = square / energy;
							INSERT
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, correlation, energy)
							STORE_EQUAL(pulses, old_count)
							best = sorted[keep - 1]->ratio;
						}
						square = difference * difference;
						if (square > best * difference_energy)
						{
							ratio = square / difference_energy;
							INSERT
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, difference, difference_energy)
							STORE_OPPOSITE(pulses, old_count)
							best = sorted[keep - 1]->ratio;
						}
					}
				}
			}
		}
		if (mode == 2)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					correlation = (float)(target[p] * 2.0f) + old_correlation;
					energy = (float)(matrix[p * FRAME + p] * 4.0f) + old_energy;
					for (j = 0; j < old_count; j++)
						energy += (matrix[positions[j] * FRAME + p] * 4.0f) * signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(sorted[0], candidates[i])
						STORE_ENERGY(sorted[0], correlation, energy)
						STORE_SAME(sorted[0], old_count)
						best = ratio;
					}
					for (q = p + step; q < end; q += step)
					{
						difference = (old_correlation + target[p]) - target[q];
						correlation = (old_correlation + target[p]) + target[q];
						sum = (old_energy + matrix[p * FRAME + p]) + matrix[q * FRAME + q];
						cross = matrix[p * FRAME + q] * 2.0f;
						difference_energy = sum - cross;
						energy = sum + cross;
						for (j = 0; j < old_count; j++)
						{
							change = (matrix[positions[j] * FRAME + p] * 2.0f) * signs[j];
							energy += change;
							difference_energy += change;
							change = (matrix[positions[j] * FRAME + q] * 2.0f) * signs[j];
							energy += change;
							difference_energy -= change;
						}
						square = correlation * correlation;
						if (square > best * energy)
						{
							ratio = square / energy;
							COPY(sorted[0], candidates[i])
							STORE_ENERGY(sorted[0], correlation, energy)
							STORE_EQUAL(sorted[0], old_count)
							best = ratio;
						}
						square = difference * difference;
						if (square > best * difference_energy)
						{
							ratio = square / difference_energy;
							COPY(sorted[0], candidates[i])
							STORE_ENERGY(sorted[0], difference, difference_energy)
							STORE_OPPOSITE(sorted[0], old_count)
							best = ratio;
						}
					}
				}
			}
			sorted[0]->ratio = best;
		}
	}
	for (i = 0; i < keep; i++)
	{
		candidates[i].energy = sorted[i]->energy;
		candidates[i].correlation = sorted[i]->correlation;
		candidates[i].count = sorted[i]->count;
		for (m = 0; m < sorted[i]->count; m++)
		{
			candidates[i].positions[m] = sorted[i]->positions[m];
			candidates[i].signs[m] = sorted[i]->signs[m];
		}
	}
}

// one pulse at place p of the track
void SearchTrackOnePulseNewTrackSearchSignsIndepOpt(const float *target, const float *matrix, const short *track, short track_count,
	short count, short keep, s_pulses *candidates, short mirror, short mode)
{
	s_pulses work[20];
	s_pulses *sorted[20];
	s_pulses *pulses;
	short step = track[1] - track[0];
	short end = track[track_count - 1] + 1;
	float best, ratio, correlation, energy, square, old_correlation, old_energy;
	int i, j, k, m;
	short p, old_count;
	const short *positions;
	const int *signs;

	if (mirror)
	{
		MIRROR(candidates, count)
	}
	ratio = -3.402823466e+38f;
	for (i = 0; i < keep; i++)
	{
		sorted[i] = &work[i];
		work[i].ratio = ratio;
	}
	best = ratio;
	if (keep == 1)
	{
		pulses = sorted[0];
		if (mode == 0)
		{
			for (p = track[0]; p < end; p += step)
			{
				correlation = target[p];
				energy = matrix[p * FRAME + p];
				square = correlation * correlation;
				if (square > best * energy)
				{
					ratio = square / energy;
					STORE_RATIO(pulses, correlation, energy)
					STORE_ONE(pulses, 0)
					best = ratio;
				}
			}
		}
		if (mode == 1)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					ADD_PULSE
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_ONE(pulses, old_count)
						best = ratio;
					}
				}
			}
		}
		if (mode == 2)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					ADD_PULSE
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_ONE(pulses, old_count)
						best = ratio;
					}
				}
			}
			pulses->ratio = best;
		}
	}
	else
	{
		if (mode == 0)
		{
			for (p = track[0]; p < end; p += step)
			{
				correlation = target[p];
				energy = matrix[p * FRAME + p];
				square = correlation * correlation;
				if (square > best * energy)
				{
					ratio = square / energy;
					INSERT
					STORE_RATIO(pulses, correlation, energy)
					STORE_ONE(pulses, 0)
					best = sorted[keep - 1]->ratio;
				}
			}
		}
		if (mode == 1)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					ADD_PULSE
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						INSERT
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_ONE(pulses, old_count)
						best = sorted[keep - 1]->ratio;
					}
				}
			}
		}
		if (mode == 2)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					ADD_PULSE
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(sorted[0], candidates[i])
						STORE_ENERGY(sorted[0], correlation, energy)
						STORE_ONE(sorted[0], old_count)
						best = ratio;
					}
				}
			}
			sorted[0]->ratio = best;
		}
	}
	for (i = 0; i < keep; i++)
	{
		candidates[i].energy = sorted[i]->energy;
		candidates[i].correlation = sorted[i]->correlation;
		candidates[i].count = sorted[i]->count;
		for (m = 0; m < sorted[i]->count; m++)
		{
			candidates[i].positions[m] = sorted[i]->positions[m];
			candidates[i].signs[m] = sorted[i]->signs[m];
		}
	}
}

// code of one or two pulses: sign of the first, places
HRESULT GenFcbIndex(const short *positions, const short *signs, short step, short count, short *index)
{
	short sign;

	if (count == 2)
	{
		if (signs[0] != signs[1])
		{
			if (positions[0] < positions[1])
			{
				sign = 1;
				if (signs[0] < 0)
					sign = 0;
				*index = (short)(sign * step + positions[0]) * step + positions[1];
			}
			else
			{
				sign = 1;
				if (signs[1] < 0)
					sign = 0;
				*index = (short)(sign * step + positions[1]) * step + positions[0];
			}
		}
		else
		{
			sign = 1;
			if (signs[0] < 0)
				sign = 0;
			if (positions[0] >= positions[1])
				*index = (short)(sign * step + positions[0]) * step + positions[1];
			else
				*index = (short)(sign * step + positions[1]) * step + positions[0];
		}
	}
	else if (count == 1)
	{
		sign = 1;
		if (signs[0] < 0)
			sign = 0;
		*index = sign * step + positions[0];
	}
	else
		return 0x80010004;
	return WMAV_OK;
}

// correlations of the impulse response with the target and with itself, then the search over all tracks
HRESULT search_tracks(const float *target, const float *impulse, short count, float *code, float *gain, const short *const *tracks,
	const short *track_counts, short number, const short *pulse_counts, const short *keep_counts, s_pulses *candidates)
{
	float filtered[FRAME];
	float matrix[FRAME * FRAME];
	int quarter, row, before, column;
	int i;
	float sum, value;

	if (g_SupportSSE1())
	{
		if (count % 4)
			return WMAV_FAIL;
		quarter = count / 4;
		__asm
		{
			mov esi, impulse
			mov ebx, target
			movsx eax, count
			sub eax, 4
			lea edx, [ebx + eax * 4]
			fld dword ptr [esi]
			fmul dword ptr [edx + 0xc]
			fld dword ptr [esi]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 0xc]
			lea ebx, filtered
			movsx eax, count
			faddp st(1), st
			fld dword ptr [esi]
			fmul dword ptr [edx + 4]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 8]
			fmul dword ptr [edx + 0xc]
			sub eax, 4
			lea edi, [ebx + eax * 4]
			faddp st(1), st
			faddp st(1), st
			fld dword ptr [esi]
			fmul dword ptr [edx]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 4]
			fld dword ptr [esi + 8]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 0xc]
			fmul dword ptr [edx + 0xc]
			mov ecx, 1
			sub edx, 0x10
			faddp st(1), st
			faddp st(1), st
			faddp st(1), st
			fstp dword ptr [edi]
			fstp dword ptr [edi + 4]
			fstp dword ptr [edi + 8]
			fstp dword ptr [edi + 0xc]
		next_four:
			fld dword ptr [esi]
			fmul dword ptr [edx + 0xc]
			sub edi, 0x10
			fld dword ptr [esi]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 0xc]
			faddp st(1), st
			fld dword ptr [esi]
			fmul dword ptr [edx + 4]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 8]
			fmul dword ptr [edx + 0xc]
			faddp st(1), st
			faddp st(1), st
			fld dword ptr [esi]
			fmul dword ptr [edx]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 4]
			fld dword ptr [esi + 8]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 0xc]
			fmul dword ptr [edx + 0xc]
			add esi, 4
			mov ebx, edx
			add ebx, 0x10
			faddp st(1), st
			sub edx, 0x10
			faddp st(1), st
			mov eax, ecx
			faddp st(1), st
			shl eax, 2
			fstp dword ptr [edi]
			fstp dword ptr [edi + 4]
			fstp dword ptr [edi + 8]
			fstp dword ptr [edi + 0xc]
			movups xmm7, [edi]
		add_four:
			movups xmm0, [esi]
			shufps xmm0, xmm0, 0x1b
			movss xmm1, dword ptr [ebx]
			shufps xmm1, xmm1, 0
			mulps xmm0, xmm1
			add esi, 4
			add ebx, 4
			dec eax
			addps xmm7, xmm0
			jne add_four
			mov esi, impulse
			inc ecx
			cmp ecx, quarter
			movups [edi], xmm7
			jl next_four
		}
	}
	else
		filter_corr(filtered, target, impulse, count);
	sum = 0.0f;
	for (i = 0; i < count; i++)
	{
		value = impulse[i];
		sum += value * value;
		matrix[(count - 1 - i) * FRAME + (count - 1 - i)] = sum;
	}
	i = count - 1;
	column = i + FRAME + 1;
	row = i * (FRAME * 2) / 2;
	before = row + FRAME + 1;
	__asm
	{
		mov esi, impulse
		lea edi, matrix
		mov ecx, 1
	next_diagonal:
		fldz
		mov ebx, i
		dec ebx
		mov i, ebx
		add ebx, before
		mov edx, row
		sub edx, FRAME
		mov row, edx
		add edx, column
		movsx eax, count
		sub eax, ecx
	next_column:
		fld dword ptr [esi]
		fmul dword ptr [esi + ecx * 4]
		add esi, 4
		sub edx, FRAME + 1
		sub ebx, FRAME + 1
		faddp st(1), st
		fst dword ptr [edi + edx * 4]
		dec eax
		fst dword ptr [edi + ebx * 4]
		jne next_column
		mov esi, impulse
		inc ecx
		cmp cx, count
		fstp st(0)
		jl next_diagonal
	}
	if (pulse_counts[0] == 2)
		SearchTrackTwoPulsesSearchSignsIndepOpt(filtered, matrix, tracks[0], track_counts[0], 0, keep_counts[0], candidates, 0, 0);
	else if (pulse_counts[0] == 1)
		SearchTrackOnePulseNewTrackSearchSignsIndepOpt(filtered, matrix, tracks[0], track_counts[0], 0, keep_counts[0], candidates, 0, 0);
	else
		return WMAV_FAIL;
	for (i = 1; i < number - 1; i++)
	{
		if (pulse_counts[i] == 2)
			SearchTrackTwoPulsesSearchSignsIndepOpt(filtered, matrix, tracks[i], track_counts[i], keep_counts[i - 1], keep_counts[i],
				candidates, 1, 1);
		else if (pulse_counts[i] == 1)
			SearchTrackOnePulseNewTrackSearchSignsIndepOpt(filtered, matrix, tracks[i], track_counts[i], keep_counts[i - 1], keep_counts[i],
				candidates, 1, 1);
		else
			return WMAV_FAIL;
	}
	if (pulse_counts[number - 1] == 2)
		SearchTrackTwoPulsesSearchSignsIndepOpt(filtered, matrix, tracks[number - 1], track_counts[number - 1], keep_counts[number - 2], 1,
			candidates, 1, 2);
	else if (pulse_counts[number - 1] == 1)
		SearchTrackOnePulseNewTrackSearchSignsIndepOpt(filtered, matrix, tracks[number - 1], track_counts[number - 1], keep_counts[number - 2],
			1, candidates, 1, 2);
	else
		return WMAV_FAIL;
	if (candidates->energy > 0.0f)
		*gain = candidates->correlation / candidates->energy;
	else
		*gain = 0.0f;
	for (i = 0; i < count; i++)
		code[i] = 0.0f;
	for (i = 0; i < candidates->count; i++)
	{
		if (candidates->positions[i] >= 0)
			code[candidates->positions[i]] += candidates->signs[i];
	}
	return WMAV_OK;
}
