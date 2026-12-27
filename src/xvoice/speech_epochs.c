// Where the pitch pulses of a frame lie: begin with search_find_epoch, at the end. There are two candidates, one that follows the last frame
// and a new one; from the better one the way goes back to the first pulse of the frame.
// @flags /O1 /Oi
#include "wmav_lib.h"

int abs(int);
#pragma intrinsic(abs)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define HALF_OF(position) ((short)MIN(MAX((position) / half, 0), 1))   // which half of the frame, each has a pitch of its own

void float_clear(float *values, word count);
void float_copy(const float *from, float *to, word count);
float float_dot_product(const float *a, const float *b, word count);
float float_sum(const float *values, word count);
float float_max_signed(const float *values, short count, short *index);

// Goes from a pulse back to the first one of the frame, a pitch at a time, as far as the last pulse of the frame before leaves
// room.
// @retail 0x34ed2f
void epoch_follow(short epoch, const word *pitches, short *out, int voiced, short previous, word count)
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

// The same as epoch_follow; behind a frame without pitch it goes back only while the signal has a clear pulse there.
// @retail 0x34ee7d
void epoch_restart(const float *signal, short window, short epoch, const word *pitches, short *out, int voiced, short previous, word count)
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
		most = float_max_signed(signal, count, &index);
		position = *out;
		position -= pitches[HALF_OF(position)];
		while (position >= window / 2)
		{
			if (!(position >= pitches[0] * 0.1f))
				break;
			value = float_max_signed(&signal[position - window / 2], window, &index);
			if (!(value > MAX(most * 0.13f, average * 1.5f)))
				break;
			*out = position;
			position -= pitches[HALF_OF(position)];
		}
	}
}

// Finds the highest pulse of a frame, each averaged with the one a pitch later, or an earlier one of the same train if it is
// high enough.
// @retail 0x34f113
void epoch_find_new(const float *signal, short first, const word *pitches, short *position, float *value, short last, short window, word count)
{
	float work[320];
	short half = count >> 1;
	float *sums;
	float most;
	short best;
	short i, start;
	short distance;
	int period;

	float_clear(work, (word)(count + count));
	sums = work - first;
	for (i = first; i < count; i++)
	{
		period = pitches[HALF_OF(i)];
		if (period + i < count + first)
			sums[i] = (signal[period + i] + signal[i]) * 0.5f;
		else
			sums[i] = signal[i];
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

// Looks for the highest pulse near the place where the last frame lets expect it, 8 samples to either side.
// @retail 0x34f34f
void epoch_find_next(const float *signal, short first, const word *pitches, short *position, float *value, short last, short window, word count)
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

// Finds the first pulse of a frame, near the one that the last frame expects or a new one, and works out the first one of the
// next frame.
// @retail 0x34f491
void epoch_find(const float *signal, s_wmav_search *search)
{
	float work[320];
	short next = 0, fresh = 0;
	float next_value, fresh_value;
	short count = search->frame_samples;
	short half = count / 2;
	const word *pitches = search->half_pitches;
	word type = search->last_type;
	short first;
	short i;
	int voiced;
	float *sums;
	int *is_new = &search->epoch_is_new;

	float_clear(work, 320);
	search->window_width = MIN(pitches[0], pitches[1]) > 32 ? 24 : 16;
	if (type != k_class_voiced && type != k_class_transition)
		voiced = 0;
	else
		voiced = 1;
	first = search->next_epoch != (word)k_no_epoch ? search->next_epoch - 5 : 0;
	first = MAX(first, -count);
	sums = work - first;
	for (i = first; i < count - 1; i++)
		sums[i] = float_dot_product(&signal[i - 1], &signal[i - 1], 3) * 0.333333343f;
	epoch_find_next(sums, first, search->half_pitches, &next, &next_value, search->next_epoch, search->window_width, count);
	epoch_find_new(sums, first, search->half_pitches, &fresh, &fresh_value, search->next_epoch, search->window_width, count);
	if ((fresh_value * 0.8f > next_value || !voiced) && abs(next - fresh) > 4)
	{
		*is_new = 1;
		epoch_restart(sums, search->window_width, fresh, search->half_pitches, (short *)&search->epoch, voiced, search->next_epoch, count);
	}
	else
	{
		*is_new = 0;
		epoch_follow(next, search->half_pitches, (short *)&search->epoch, voiced, search->next_epoch, count);
	}
	search->next_epoch = search->epoch;
	for (i = 0; i + 1 < 10; i++)
	{
		short epoch = search->next_epoch;
		short part = HALF_OF(epoch);

		if (pitches[part] + epoch < count)
			search->next_epoch = pitches[part] + epoch;
	}
	search->next_epoch -= count;
}

// Finds the first pulse of a frame, for the modes that place windows by it. A frame without pitch has none.
// @retail 0x34f706
void search_find_epoch(s_wmav_search *search)
{
	float signal[320];

	if (search->frame_samples <= 160)
	{
		float_copy(search->last_residual, signal, search->frame_samples);
		float_copy(search->residual, &signal[search->frame_samples], search->frame_samples);
	}
	switch (search->type)
	{
	case k_class_voiced:
	case k_class_transition:
		epoch_find(&signal[search->frame_samples], search);
		break;
	case k_class_silence:
	case k_class_unvoiced:
		search->next_epoch = (word)k_no_epoch;
		break;
	default:
		search->next_epoch = (word)k_no_epoch;
		break;
	}
}
