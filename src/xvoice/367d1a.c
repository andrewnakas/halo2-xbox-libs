// Speech codec wmav: search for the pulses of the fixed code book, track by track, best combinations of the last track kept.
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

void filter_corr(float *out, const float *target, const float *impulse, short count)
{
	int i, j;

	for (i = 0; i < count; i++)
	{
		out[i] = 0.0f;
		for (j = 0; j < count - i; j++)
			out[i] += target[i + j] * impulse[j];
	}
}

#define MIRROR(candidates, count) \
	for (i = count; i < count * 2; i++) \
	{ \
		for (j = 0; j < candidates[i - count].count; j++) \
		{ \
			candidates[i].positions[j] = candidates[i - count].positions[j]; \
			candidates[i].signs[j] = -candidates[i - count].signs[j]; \
		} \
		candidates[i].correlation = -candidates[i - count].correlation; \
		candidates[i].energy = candidates[i - count].energy; \
		candidates[i].ratio = candidates[i - count].ratio; \
		candidates[i].count = candidates[i - count].count; \
	} \
	count *= 2;

void SearchTrackOnePulseNewTrackSearchSignsIndepOpt(const float *target, const float *matrix, const short *track, short track_count,
	short count, short keep, s_pulses *candidates, short mirror, short mode)
{
	s_pulses work[20];
	s_pulses *sorted[20];
	s_pulses *pulses;
	short step = track[1] - track[0];
	short end = track[track_count - 1] + 1;
	float best, correlation, energy, square, old_correlation, old_energy;
	int i, j, k, m;
	short p, old_count;

	if (mirror)
	{
		MIRROR(candidates, count)
	}
	best = -3.40282347e+38f;
	for (i = 0; i < keep; i++)
	{
		sorted[i] = &work[i];
		work[i].ratio = best;
	}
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
					best = square / energy;
					pulses->positions[0] = p;
					pulses->signs[0] = 1;
					pulses->count = 1;
					pulses->correlation = correlation;
					pulses->energy = energy;
					pulses->ratio = best;
				}
			}
		}
		if (mode == 1)
		{
			for (i = 0; i < count; i++)
			{
				old_count = candidates[i].count;
				old_correlation = candidates[i].correlation;
				old_energy = candidates[i].energy;
				for (p = track[0]; p < end; p += step)
				{
					correlation = old_correlation + target[p];
					energy = old_energy + matrix[p * FRAME + p];
					for (j = 0; j < old_count; j++)
						energy += matrix[candidates[i].positions[j] * FRAME + p] * 2.0f * candidates[i].signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						best = square / energy;
						for (j = 0; j < old_count; j++)
						{
							pulses->positions[j] = candidates[i].positions[j];
							pulses->signs[j] = candidates[i].signs[j];
						}
						pulses->correlation = correlation;
						pulses->energy = energy;
						pulses->ratio = best;
						pulses->positions[old_count] = p;
						pulses->signs[old_count] = 1;
						pulses->count = old_count + 1;
					}
				}
			}
		}
		if (mode == 2)
		{
			for (i = 0; i < count; i++)
			{
				old_count = candidates[i].count;
				old_correlation = candidates[i].correlation;
				old_energy = candidates[i].energy;
				for (p = track[0]; p < end; p += step)
				{
					correlation = old_correlation + target[p];
					energy = old_energy + matrix[p * FRAME + p];
					for (j = 0; j < old_count; j++)
						energy += matrix[candidates[i].positions[j] * FRAME + p] * 2.0f * candidates[i].signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						best = square / energy;
						for (j = 0; j < old_count; j++)
						{
							pulses->positions[j] = candidates[i].positions[j];
							pulses->signs[j] = candidates[i].signs[j];
						}
						pulses->correlation = correlation;
						pulses->energy = energy;
						pulses->ratio = best;
						pulses->positions[old_count] = p;
						pulses->signs[old_count] = 1;
						pulses->count = old_count + 1;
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
					best = square / energy;
					for (k = keep - 1; k >= 1; k--)
						if (best < sorted[k - 1]->ratio)
							break;
					pulses = sorted[keep - 1];
					for (m = keep - 1; m > k; m--)
						sorted[m] = sorted[m - 1];
					sorted[k] = pulses;
					pulses->energy = energy;
					pulses->ratio = best;
					pulses->correlation = correlation;
					pulses->signs[0] = 1;
					pulses->count = 1;
					pulses->positions[0] = p;
					best = sorted[keep - 1]->ratio;
				}
			}
		}
		if (mode == 1)
		{
			for (i = 0; i < count; i++)
			{
				old_count = candidates[i].count;
				old_correlation = candidates[i].correlation;
				old_energy = candidates[i].energy;
				for (p = track[0]; p < end; p += step)
				{
					correlation = old_correlation + target[p];
					energy = old_energy + matrix[p * FRAME + p];
					for (j = 0; j < old_count; j++)
						energy += matrix[candidates[i].positions[j] * FRAME + p] * 2.0f * candidates[i].signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						best = square / energy;
						for (k = keep - 1; k >= 1; k--)
							if (best < sorted[k - 1]->ratio)
								break;
						pulses = sorted[keep - 1];
						for (m = keep - 1; m > k; m--)
							sorted[m] = sorted[m - 1];
						sorted[k] = pulses;
						for (j = 0; j < old_count; j++)
						{
							pulses->positions[j] = candidates[i].positions[j];
							pulses->signs[j] = candidates[i].signs[j];
						}
						pulses->correlation = correlation;
						pulses->energy = energy;
						pulses->ratio = best;
						pulses->positions[old_count] = p;
						pulses->signs[old_count] = 1;
						pulses->count = old_count + 1;
						best = sorted[keep - 1]->ratio;
					}
				}
			}
		}
		if (mode == 2)
		{
			pulses = sorted[0];
			for (i = 0; i < count; i++)
			{
				old_count = candidates[i].count;
				old_correlation = candidates[i].correlation;
				old_energy = candidates[i].energy;
				for (p = track[0]; p < end; p += step)
				{
					correlation = old_correlation + target[p];
					energy = old_energy + matrix[p * FRAME + p];
					for (j = 0; j < old_count; j++)
						energy += matrix[candidates[i].positions[j] * FRAME + p] * 2.0f * candidates[i].signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						best = square / energy;
						for (j = 0; j < old_count; j++)
						{
							pulses->positions[j] = candidates[i].positions[j];
							pulses->signs[j] = candidates[i].signs[j];
						}
						pulses->correlation = correlation;
						pulses->energy = energy;
						pulses->positions[old_count] = p;
						pulses->signs[old_count] = 1;
						pulses->count = old_count + 1;
					}
				}
			}
			pulses->ratio = best;
		}
	}
	for (i = 0; i < keep; i++)
	{
		candidates[i].energy = sorted[i]->energy;
		candidates[i].correlation = sorted[i]->correlation;
		candidates[i].count = sorted[i]->count;
		for (j = 0; j < sorted[i]->count; j++)
		{
			candidates[i].positions[j] = sorted[i]->positions[j];
			candidates[i].signs[j] = sorted[i]->signs[j];
		}
	}
}

HRESULT GenFcbIndex(const short *positions, const short *signs, int step, short count, short *index)
{
	int result;

	if (count == 2)
	{
		if (signs[0] != signs[1])
		{
			if (positions[0] < positions[1])
			{
				result = signs[0] < 0 ? 0 : 1;
				result = (result * step + positions[0]) * step + positions[1];
			}
			else
			{
				result = signs[1] < 0 ? 0 : 1;
				result = (result * step + positions[1]) * step + positions[0];
			}
		}
		else
		{
			result = signs[0] < 0 ? 0 : 1;
			if (positions[0] >= positions[1])
				result = (result * step + positions[0]) * step + positions[1];
			else
				result = (result * step + positions[1]) * step + positions[0];
		}
	}
	else if (count == 1)
		result = (signs[0] < 0 ? 0 : 1) * step + positions[0];
	else
		return 0x80010004;
	*index = result;
	return WMAV_OK;
}
