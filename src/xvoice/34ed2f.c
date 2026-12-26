// Speech codec "wmav": where the pitch pulses of a frame lie: two candidates (following the last pulse, starting anew), and the first pulse of
// the frame in front of the better one.
// @flags /O1 /Oi
#include "wmav_lib.h"

int abs(int);
#pragma intrinsic(abs)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define HALF_OF(position) ((short)MIN(MAX((position) / half, 0), 1))   // which half of the frame, each has a pitch of its own

void float_clear_WMSP(float *values, word count);
void float_copy_WMSP(const float *from, float *to, word count);
float x_corr_float(const float *a, const float *b, word count);
float float_sum(const float *values, word count);
float SpType_max(const float *values, short count, short *index);

void refine_jitter_epoch(short epoch, const word *pitches, short *out, int voiced, short previous, word count)
{
	short half = count >> 1;
	short part = HALF_OF(epoch);
	short position;
	float last = previous;
	float pitch = pitches[0];

	if (last > pitch * -0.3f && epoch < pitch * 0.1f && pitches[part] + epoch < count)
		*out = pitches[part] + epoch;
	else
		*out = epoch;
	if (voiced)
	{
		part = HALF_OF(epoch - pitches[part]);
		position = epoch - pitches[part];
		while (position > 0 && position > pitches[0] * 0.5f + last)
		{
			*out = position;
			part = HALF_OF(position - pitches[part]);
			position -= pitches[part];
		}
	}
}

void find_reset_epoch(const float *signal, short window, short epoch, const word *pitches, short *out, int voiced, short previous, word count)
{
	short half = count >> 1;
	short part = HALF_OF(epoch);
	short position;
	float last = previous;
	float pitch = pitches[0];
	float average, most, value;
	short index;

	if (last > pitch * -0.3f && epoch < pitch * 0.1f && pitches[part] + epoch < count)
		*out = pitches[part] + epoch;
	else
		*out = epoch;
	if (voiced)
	{
		part = HALF_OF(epoch - pitches[part]);
		position = epoch - pitches[part];
		while (position > 0 && position > pitches[0] * 0.5f + last)
		{
			*out = position;
			part = HALF_OF(position - pitches[part]);
			position -= pitches[part];
		}
	}
	else if (pitches[0] * 0.3f + last <= 0.0f)
	{
		average = float_sum(signal, count) / count;
		most = SpType_max(signal, count, &index);
		position = *out;
		position -= pitches[HALF_OF(position)];
		while (position >= window / 2)
		{
			if (!(position >= pitches[0] * 0.1f))
				break;
			value = SpType_max(&signal[position - window / 2], window, &index);
			if (!(value > MAX(most * 0.13f, average * 1.5f)))
				break;
			*out = position;
			position -= pitches[HALF_OF(position)];
		}
	}
}

void best_reset(const float *signal, short first, const word *pitches, short *position, float *value, short last, short window, word count)
{
	float work[320];
	short half = count >> 1;
	float *sums;
	float most;
	short best;
	short i, start;
	short distance;
	int period;

	float_clear_WMSP(work, (word)(count + count));
	sums = work - first;
	for (i = first; i < count; i++)
	{
		int next = pitches[HALF_OF(i)] + i;
		const float *from = &signal[i];

		if (next < count + first)
			sums[i] = (signal[next] + *from) * 0.5f;
		else
			sums[i] = *from;
	}
	most = 0.0f;
	best = 0;
	for (i = MAX(first, window / 2); i < count; i++)
	{
		if (most <= sums[i])
		{
			best = i;
			most = sums[i];
		}
	}
	*value = most;
	*position = best;
	start = MAX(first + 2, window / 2);
	start = MIN(start, count - 2);
	for (i = start; i < count - 2; i++)
	{
		if (sums[i] > sums[i - 1] && sums[i] > sums[i - 2] && sums[i] > sums[i + 1] && sums[i] > sums[i + 2])
		{
			period = pitches[HALF_OF(i)];
			distance = (short)(abs(best - i) % period);
			if (distance < 5 || distance > period - 5)
			{
				if (i > period * 0.7f + last && sums[i] > most * 0.3f && signal[i] > sums[i] * 0.5f)
				{
					*value = sums[i];
					*position = i;
					return;
				}
			}
		}
	}
}

void best_jitter(const float *signal, short first, const word *pitches, short *position, float *value, short last, short window, word count)
{
	short half = count >> 1;
	short start, end, i, at, part;
	float most;

	start = pitches[0] + last - 8;
	start = MAX(start, window / 2 + 1);
	start = MIN(start, count);
	end = start + 16;
	end = MIN(end, count);
	*value = -1.0f;
	for (i = start; i < end; i++)
	{
		at = i;
		part = HALF_OF(at);
		most = signal[at];
		while (pitches[part] + at < count + first)
		{
			at += pitches[part];
			part = HALF_OF(at);
			most = MAX(most, signal[at]);
		}
		if (most >= *value && i >= 0)
		{
			*value = most;
			*position = i;
		}
	}
}

void FindSignalPeak(const float *signal, s_wmav_search *search)
{
	float work[320];
	short jitter = 0, reset = 0;
	float jitter_value, reset_value;
	short count = search->field_8;
	short half = count / 2;
	const word *pitches = search->field_144c;
	word type = search->field_18;
	short first;
	short i;
	int voiced;
	float *sums;
	int *known = &search->field_1990;

	float_clear_WMSP(work, 320);
	search->field_1994 = MIN(pitches[0], pitches[1]) > 32 ? 24 : 16;
	if (type != 2 && type != 3)
		voiced = 0;
	else
		voiced = 1;
	first = search->field_3b8 != (word)-255 ? search->field_3b8 - 5 : 0;
	first = MAX(first, -count);
	sums = work - first;
	for (i = first; i < count - 1; i++)
		sums[i] = x_corr_float(&signal[i - 1], &signal[i - 1], 3) * 0.333333343f;
	best_jitter(sums, first, search->field_144c, &jitter, &jitter_value, search->field_3b8, search->field_1994, count);
	best_reset(sums, first, search->field_144c, &reset, &reset_value, search->field_3b8, search->field_1994, count);
	if ((reset_value * 0.8f > jitter_value || !voiced) && abs(jitter - reset) > 4)
	{
		*known = 1;
		find_reset_epoch(sums, search->field_1994, reset, search->field_144c, (short *)&search->field_1996, voiced, search->field_3b8, count);
	}
	else
	{
		*known = 0;
		refine_jitter_epoch(jitter, search->field_144c, (short *)&search->field_1996, voiced, search->field_3b8, count);
	}
	search->field_3b8 = search->field_1996;
	for (i = 0; i + 1 < 10; i++)
	{
		short epoch = search->field_3b8;
		short part = HALF_OF(epoch);

		if (pitches[part] + epoch < count)
			search->field_3b8 = pitches[part] + epoch;
	}
	search->field_3b8 -= count;
}

void prvExEBlockFindPeak(s_wmav_search *search)
{
	float signal[320];

	if (search->field_8 <= 160)
	{
		float_copy_WMSP(search->field_a8, signal, search->field_8);
		float_copy_WMSP(search->field_dbc, &signal[search->field_8], search->field_8);
	}
	switch (search->type)
	{
	case 2:
	case 3:
		FindSignalPeak(&signal[search->field_8], search);
		break;
	case 0:
	case 1:
		search->field_3b8 = (word)-255;
		break;
	default:
		search->field_3b8 = (word)-255;
		break;
	}
}
