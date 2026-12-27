// Where the pitch pulses of a frame lie: begin with search_find_epoch, at the end. There are two candidates, one that follows the last frame
// and a new one; from the better one the way goes back to the first pulse of the frame. An epoch is the place of a pulse, counted from the
// start of the frame; `previous` is where the last frame lets expect the first one, k_no_epoch behind a frame without pitch.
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

// Goes from a pulse back to the first one of the frame, a pitch at a time, as far as the last pulse of the frame before leaves room. A
// pulse at the very start gives way to the next one if the frame before has its last one near. Behind a frame without pitch (`voiced` 0) it
// does not go back.
// @retail 0x34ed2f
void epoch_follow(short epoch, const word *pitches, short *out, int after_voiced, short previous, word count)
{
	short half = count >> 1;
	short half_index = HALF_OF(epoch);
	short position;
	float last = previous;
	float pitch = pitches[0];

	if (last > pitch * -0.3f && epoch < pitch * 0.1f && pitches[half_index] + epoch < count)
		*out = pitches[half_index] + epoch;
	else
		*out = epoch;
	if (after_voiced)
	{
		half_index = HALF_OF(epoch - pitches[half_index]);
		position = epoch - pitches[half_index];
		while (position > 0 && position > pitches[0] * 0.5f + last)
		{
			*out = position;
			half_index = HALF_OF(position - pitches[half_index]);
			position -= pitches[half_index];
		}
	}
}

// The same as epoch_follow for a new pulse; behind a frame without pitch it goes back too, but only while `signal` (energies) has a clear
// pulse there, within `window` samples.
// @retail 0x34ee7d
void epoch_restart(const float *signal, short window, short epoch, const word *pitches, short *out, int after_voiced, short previous, word count)
{
	short half = count >> 1;
	short half_index = HALF_OF(epoch);
	short position;
	float last = previous;
	float pitch = pitches[0];
	float average, most, value;
	short index;

	if (last > pitch * -0.3f && epoch < pitch * 0.1f && pitches[half_index] + epoch < count)
		*out = pitches[half_index] + epoch;
	else
		*out = epoch;
	if (after_voiced)
	{
		half_index = HALF_OF(epoch - pitches[half_index]);
		position = epoch - pitches[half_index];
		while (position > 0 && position > pitches[0] * 0.5f + last)
		{
			*out = position;
			half_index = HALF_OF(position - pitches[half_index]);
			position -= pitches[half_index];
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

// Finds the highest pulse of a frame, each averaged with the one a pitch later, or an earlier one of the same train if it is high enough.
// `signal` are energies, `first` where the search begins, which may be before the frame.
// @retail 0x34f113
void epoch_find_new(const float *signal, short first, const word *pitches, short *position, float *value, short last, short window, word count)
{
	float sums_buffer[2 * k_most_frame_samples];
	short half = count >> 1;
	float *sums;
	float most;
	short best;
	short i, search_start;
	short distance;
	int period;

	float_clear(sums_buffer, (word)(count + count));
	sums = sums_buffer - first;
	// each sample with the one a pitch later
	for (i = first; i < count; i++)
	{
		period = pitches[HALF_OF(i)];
		if (period + i < count + first)
			sums[i] = (signal[period + i] + signal[i]) * 0.5f;
		else
			sums[i] = signal[i];
	}
	// the highest one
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
	// the first peak that is a whole number of pitches away from it, give or take 5 samples, and has three tenths of its height
	search_start = MAX(first + 2, window / 2);
	search_start = MIN(search_start, count - 2);
	for (i = search_start; i < count - 2; i++)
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

// Looks for the highest pulse near the place where the last frame lets expect it, 8 samples to either side. A place counts as the highest
// of all samples a whole number of pitches behind it. `value` is -1 if there is no place to look at.
// @retail 0x34f34f
void epoch_find_next(const float *signal, short first, const word *pitches, short *position, float *value, short last, short window, word count)
{
	short half = count >> 1;
	short start, end, i, place, half_index;
	float most;

	start = pitches[0] + last - 8;
	start = MAX(start, window / 2 + 1);
	start = MIN(start, count);
	end = start + 16;
	end = MIN(end, count);
	*value = -1.0f;
	for (i = start; i < end; i++)
	{
		place = i;
		half_index = HALF_OF(place);
		most = signal[place];
		while (pitches[half_index] + place < count + first)
		{
			place += pitches[half_index];
			half_index = HALF_OF(place);
			most = MAX(most, signal[place]);
		}
		if (most >= *value && i >= 0)
		{
			*value = most;
			*position = i;
		}
	}
}

// Finds the first pulse of a frame, near the one that the last frame expects or a new one, and works out the first one of the next frame,
// counted from its start. Also sets the width of the windows. `signal` is the residual, with the last frame in front.
// @retail 0x34f491
void epoch_find(const float *signal, s_wmav_search *search)
{
	float energies_buffer[2 * k_most_frame_samples];
	short next_epoch = 0, new_epoch = 0;
	float next_epoch_value, new_value;
	short count = search->frame_samples;
	short half = count / 2;
	const word *pitches = search->half_pitches;
	word type = search->last_type;
	short first;
	short i;
	int after_voiced;
	float *energies;
	int *is_new = &search->epoch_is_new;

	float_clear(energies_buffer, 2 * k_most_frame_samples);
	search->window_width = MIN(pitches[0], pitches[1]) > 32 ? 24 : 16;
	if (type != k_class_voiced && type != k_class_transition)
		after_voiced = 0;
	else
		after_voiced = 1;
	// the energy of three samples around each place
	first = search->next_epoch != (word)k_no_epoch ? search->next_epoch - 5 : 0;
	first = MAX(first, -count);
	energies = energies_buffer - first;
	for (i = first; i < count - 1; i++)
		energies[i] = float_dot_product(&signal[i - 1], &signal[i - 1], 3) * 0.333333343f;
	// both candidates; the new one must be a quarter stronger, unless the last frame has no pitch
	epoch_find_next(energies, first, search->half_pitches, &next_epoch, &next_epoch_value, search->next_epoch, search->window_width, count);
	epoch_find_new(energies, first, search->half_pitches, &new_epoch, &new_value, search->next_epoch, search->window_width, count);
	if ((new_value * 0.8f > next_epoch_value || !after_voiced) && abs(next_epoch - new_epoch) > 4)
	{
		*is_new = 1;
		epoch_restart(energies, search->window_width, new_epoch, search->half_pitches, (short *)&search->epoch, after_voiced, search->next_epoch, count);
	}
	else
	{
		*is_new = 0;
		epoch_follow(next_epoch, search->half_pitches, (short *)&search->epoch, after_voiced, search->next_epoch, count);
	}
	// from there on a pitch at a time to the last pulse of the frame, at most nine times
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
	float signal[2 * k_most_frame_samples];

	if (search->frame_samples <= k_most_frame_samples)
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
