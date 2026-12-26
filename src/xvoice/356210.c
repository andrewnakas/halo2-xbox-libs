// Low-rate speech codec: the pitches of a frame that are worth a closer look.
// @flags /O2 /QIf
#include "nelly_lib.h"

#define PITCHES 0x59

typedef struct { int value; } s_pitch_index;    // place of a pitch in the table

int __stdcall ippsMinIndx_32f(const float *values, int count, float *value, int *index);
float ippNellyDotProd(const float *a, const float *b, int count);
float CalcCostFunc(float pitch, const int *peaks, int peak_count, const float *magnitudes, int count, float scale);
void CalcCostFuncBulk(float *costs, const int *peaks, int peak_count, const float *magnitudes, int count, float scale);

extern const float data_42cae8[PITCHES];        // the pitches

// the best pitch near the last one
static int function_356210(const float *costs, float pitch, float cost, float *result)
{
	float high = pitch * 1.333f;
	float low = pitch * 0.75f;
	float best;
	int i, at;

	for (i = 0; data_42cae8[i] < low; i++)
		;
	best = costs[i];
	at = i;
	do
	{
		if (best < costs[i])
		{
			best = costs[i];
			at = i;
		}
		i++;
	} while (i < PITCHES && data_42cae8[i] <= high);
	if (cost > best)
		best = (best + cost) * 0.5f;
	*result = best;
	return at;
}

// peaks of the costs, from the largest pitch down
static int function_3562b0(const float *costs, int *found, int *chosen)
{
	int best = 0;
	int count = 0;
	int i = PITCHES - 1;
	float last = -1.0f;
	float limit;

	while (count < 5)
	{
		float value;
		int index;

		ippsMinIndx_32f(costs, i + 1, &value, &index);
		if (last * 0.78f > value)
			break;
		i = index;
		found[count] = i;
		if (last * 0.84f <= value)
			best = count;
		last = value;
		count++;
		limit = data_42cae8[i] * 0.833333313f;
		if (limit < data_42cae8[0])
			break;
		while (data_42cae8[i] > limit)
			i--;
		while (i >= 0 && costs[i] < costs[i + 1])
			i--;
		if (i < 0)
			break;
	}
	*chosen = best;
	return count;
}

// drops a short pitch whose multiples are no better
static void function_3563b0(const float *costs, int *found, int *found_count, int *chosen)
{
	int best = *chosen;
	int count = *found_count;
	int i = found[count - 1];
	float pitch = data_42cae8[i];
	float limit, multiple;
	int low;

	if (pitch <= 30.0f)
	{
		limit = costs[i] * 0.2f;
		low = 0;
		multiple = pitch * 2.0f;
		do
			i++;
		while (multiple > data_42cae8[i]);
		if (limit > costs[i - 1] && limit > costs[i])
			low = 1;
		multiple = pitch * 3.0f;
		do
			i++;
		while (multiple > data_42cae8[i]);
		if ((limit > costs[i - 1] && limit > costs[i]) || low == 1)
		{
			if (count == 1)
			{
				float value;
				int index;

				ippsMinIndx_32f(&costs[i], PITCHES - i, &value, &index);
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

// adds the pitch near the last one if it is good enough
static void function_3564c0(int *found, const float *costs, s_pitch_index index, int *found_count, int *chosen)
{
	int best = *chosen;
	int count = *found_count;
	int present = 0;
	int i, k;
	float value, limit;

	for (i = 0; i < count; i++)
	{
		if (index.value == found[i])
			present = 1;
		if (index.value > found[i])
			break;
	}
	if (!present)
	{
		value = costs[index.value];
		limit = costs[found[best]] * 0.84f;
		if ((i == count && value >= costs[found[0]] * 0.72f) || (i > best && value >= limit))
		{
			for (k = count; k > i; k--)
				found[k] = found[k - 1];
			if (value >= limit)
				best = i;
			found[i] = index.value;
			count++;
		}
	}
	*chosen = best;
	*found_count = count;
}

// tries the values half way to the neighbours, too
static float function_356590(int index, const int *peaks, int peak_count, const float *magnitudes, int count, float scale, float *best_cost)
{
	float tries[2];
	float pitch = data_42cae8[index];
	float cost, value;
	int n = 0;
	int i;

	if (index > 0)
	{
		tries[0] = (pitch + data_42cae8[index - 1]) * 0.5f;
		n = 1;
	}
	index++;
	if (index < PITCHES)
	{
		tries[n] = (pitch + data_42cae8[index]) * 0.5f;
		n++;
	}
	for (i = 0; i < n; i++)
	{
		value = tries[i];
		cost = CalcCostFunc(value, peaks, peak_count, magnitudes, count, scale);
		if (cost > *best_cost)
		{
			*best_cost = cost;
			pitch = value;
		}
	}
	return pitch;
}

int SelectPitchCandidates(const float *magnitudes, int count, const int *peaks, int peak_count, float *pitches, float *values, float pitch,
	float value, int *chosen)
{
	float costs[PITCHES];
	int found[6];
	float scale, best, old, cost;
	int found_count, selected, at, i, n, index, last;

	scale = 10.0f / (ippNellyDotProd(magnitudes, magnitudes, count) + 1e-06f);
	CalcCostFuncBulk(costs, peaks, peak_count, magnitudes, count, scale);
	at = function_356210(costs, pitch, value, &best);
	old = best;
	best = costs[at];
	costs[at] = old;
	found_count = function_3562b0(costs, found, &selected);
	function_3563b0(costs, found, &found_count, &selected);
	{
		s_pitch_index wanted;

		wanted.value = at;
		function_3564c0(found, costs, wanted, &found_count, &selected);
	}
	costs[at] = best;
	n = 0;
	for (i = 0; i < found_count; i++)
	{
		last = i == 0 ? 0 : found_count - 1;
		if (i == last || i == selected)
		{
			if (i == selected)
				*chosen = n;
			index = found[i];
			cost = costs[index];
			pitches[n] = function_356590(index, peaks, peak_count, magnitudes, count, scale, &cost);
			if (index == at && value > cost)
				cost = (cost + value) * 0.5f;
			values[n] = cost;
			n++;
		}
	}
	return n;
}
