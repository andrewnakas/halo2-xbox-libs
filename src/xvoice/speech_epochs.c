// Finds where the pitch pulses of a frame lie: begin with search_find_epoch, at the end. An epoch is the place of a pulse,
// counted from the start of the frame. There are two candidates: a pulse near the place where the last frame lets one expect
// it, and a new one. The choice depends on their distance, their strength and the previous frame's class.
// `previous` and `last` are the last pulse of the frame before, counted from the start of this frame and so below 0;
// k_no_epoch after a frame without pitch. A pitch later the next pulse is expected.
// @flags /O1 /Oi
#include "wmav_functions.h"

int abs(int);
#pragma intrinsic(abs)

#define k_expected_places 16                              // that epoch_find_next looks at
#define HALF_OF(position) ((short)MIN(MAX((position) / half, 0), 1))   // which half of the frame, each has a pitch of its own

// What epoch_follow and epoch_restart have in common, in their locals. A pulse at the very start gives way to the next one if the last pulse
// of the frame before is near. After a frame with pitch the way goes back a pitch at a time, as long as the place is in the frame and more
// than half a pitch after that last pulse.
#define GO_BACK_AFTER_VOICED \
	if (last > pitch * -0.3f && epoch < pitch * 0.1f && pitches[half_index] + epoch < count) \
		*out = pitches[half_index] + epoch; \
	else \
		*out = epoch; \
	if (after_voiced) \
	{ \
		half_index = HALF_OF(epoch - pitches[half_index]); \
		position = epoch - pitches[half_index]; \
		while (position > 0 && position > pitches[0] * 0.5f + last) \
		{ \
			*out = position; \
			half_index = HALF_OF(position - pitches[half_index]); \
			position -= pitches[half_index]; \
		} \
	}

// Goes from a pulse back to the first one of the frame, which it gives in `out`. After a frame without pitch (`after_voiced`
// 0) it does not go back.
// @retail 0x34ed2f
void epoch_follow(short epoch, const word *pitches, short *out, int after_voiced, short previous, word count)
{
	short half = count >> 1;
	short half_index = HALF_OF(epoch);
	short position;
	float last = previous;
	float pitch = pitches[0];

	GO_BACK_AFTER_VOICED
}

// Goes from a new pulse back to the first one of the frame, which it gives in `out`. After a frame with pitch it does the same as
// epoch_follow. After one without it goes back too, a pitch at a time, but only while the energies have a clear pulse in the `window` samples
// around that place: one above 13 percent of the highest value of the frame and above 1.5 times its average. `out` gets the place itself, not
// that of the pulse near it.
// @retail 0x34ee7d
void epoch_restart(const float *energies, short window, short epoch, const word *pitches, short *out, int after_voiced, short previous, word count)
{
	short half = count >> 1;
	short half_index = HALF_OF(epoch);
	short position;
	float last = previous;
	float pitch = pitches[0];
	float average, most, value;
	short index;

	GO_BACK_AFTER_VOICED
	else if (pitches[0] * 0.3f + last <= 0.0f)
	{
		average = float_sum(energies, count) / count;
		most = float_max_allow_empty(energies, count, &index);
		position = *out;
		position -= pitches[HALF_OF(position)];
		while (position >= window / 2)
		{
			if (!(position >= pitches[0] * 0.1f))
				break;
			value = float_max_allow_empty(&energies[position - window / 2], window, &index);
			if (!(value > MAX(most * 0.13f, average * 1.5f)))
				break;
			*out = position;
			position -= pitches[HALF_OF(position)];
		}
	}
}

// Finds a new pulse in a frame: its place (`position`) and how much it counts (`value`). `first` is the first place of `energies` that has
// one, which may be before the frame. Each place counts with the mean of its energy and that a pitch later, or with its own energy alone
// if the later place is not below count + first. As in the original count + first is too low a limit if `first` is negative, as it is after a
// frame with pitch: places late in the frame then count with their own energy alone, though the place a pitch later is still inside the
// frame. The highest place wins, unless there is a peak that belongs to the same train and is high enough; then the first such peak is taken.
// @retail 0x34f113
void epoch_find_new(const float *energies, short first, const word *pitches, short *position, float *value, short last, short window, word count)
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
	// 1. Each sample with the one a pitch later
	for (i = first; i < count; i++)
	{
		period = pitches[HALF_OF(i)];
		if (period + i < count + first)
			sums[i] = (energies[period + i] + energies[i]) * 0.5f;
		else
			sums[i] = energies[i];
	}
	// 2. The highest one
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
	// 3. The first peak that is a whole number of pitches away from it, by less than 5 samples more or less, has more than three tenths of its
	// height, comes more than seven tenths of a pitch after the last pulse, and has enough energy itself, not only a pitch later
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
				if (i > period * 0.7f + last && sums[i] > most * 0.3f && energies[i] > sums[i] * 0.5f)
				{
					*value = sums[i];
					*position = i;
					return;
				}
			}
		}
	}
}

// Looks for the highest pulse near the place where the last frame lets one expect it, at k_expected_places places around it, but not past the
// end of the frame. None is nearer to its start than half a window; if the first one would be, all of them move on, and may lie behind the
// expected place. A place counts as the highest of itself and the samples that follow it a pitch apart, below count + first as in epoch_find_new.
// `value` is -1 if there is no place to look at.
// @retail 0x34f34f
void epoch_find_next(const float *energies, short first, const word *pitches, short *position, float *value, short last, short window, word count)
{
	short half = count >> 1;
	short start, end, i, place, half_index;
	float most;

	start = pitches[0] + last - k_expected_places / 2;
	start = MAX(start, window / 2 + 1);
	start = MIN(start, count);
	end = start + k_expected_places;
	end = MIN(end, count);
	*value = -1.0f;
	for (i = start; i < end; i++)
	{
		place = i;
		half_index = HALF_OF(place);
		most = energies[place];
		while (pitches[half_index] + place < count + first)
		{
			place += pitches[half_index];
			half_index = HALF_OF(place);
			most = MAX(most, energies[place]);
		}
		if (most >= *value && i >= 0)
		{
			*value = most;
			*position = i;
		}
	}
}

// Finds the first pulse of a frame, near the one that the last frame lets one expect or a new one (epoch_is_new), and sets the width of the
// windows. next_epoch becomes the last pulse of this frame, counted from the start of the next one. `signal` is the residual, with the last
// frame in front. search_write_windows goes back to earlier windows only from an expected pulse, and only after a frame with pitch.
// @retail 0x34f491
void epoch_find(const float *signal, s_wmav_search *search)
{
	float energies_buffer[2 * k_most_frame_samples];
	short expected_epoch = 0, new_epoch = 0;
	float expected_value, new_value;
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
	search->window_width = MIN(pitches[0], pitches[1]) > k_short_pitch ? k_wide_window : k_narrow_window;
	if (type != k_class_voiced && type != k_class_transition)
		after_voiced = 0;
	else
		after_voiced = 1;
	// 1. Mean square of three samples around each place up to the next to last. The last stays 0.
	first = search->next_epoch != (word)k_no_epoch ? search->next_epoch - 5 : 0;
	first = MAX(first, -count);
	energies = energies_buffer - first;
	for (i = first; i < count - 1; i++)
		energies[i] = float_dot_product(&signal[i - 1], &signal[i - 1], 3) * 0.333333343f;
	// 2. Both candidates. The new one counts only if it is more than 4 samples away, and, if the last frame has pitch, a quarter stronger
	epoch_find_next(energies, first, search->half_pitches, &expected_epoch, &expected_value, search->next_epoch, search->window_width, count);
	epoch_find_new(energies, first, search->half_pitches, &new_epoch, &new_value, search->next_epoch, search->window_width, count);
	if ((new_value * 0.8f > expected_value || !after_voiced) && abs(expected_epoch - new_epoch) > 4)
	{
		*is_new = 1;
		epoch_restart(energies, search->window_width, new_epoch, search->half_pitches, (short *)&search->epoch, after_voiced, search->next_epoch, count);
	}
	else
	{
		*is_new = 0;
		epoch_follow(expected_epoch, search->half_pitches, (short *)&search->epoch, after_voiced, search->next_epoch, count);
	}
	// 3. From there on a pitch at a time to the last pulse of the frame, at most nine times
	search->next_epoch = search->epoch;
	for (i = 0; i + 1 < k_most_repeats; i++)
	{
		short epoch = search->next_epoch;
		short part = HALF_OF(epoch);

		if (pitches[part] + epoch < count)
			search->next_epoch = pitches[part] + epoch;
	}
	search->next_epoch -= count;
}

// Finds the first pulse of a frame, for the modes that place windows by it. A frame without pitch only sets next_epoch to k_no_epoch. In the
// next one with pitch nothing lets one expect a pulse. epoch_find_next starts one sample past half a window,
// and a new pulse, however weak it is, is preferred if it is more than 4 samples from that one.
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
	default:                                // there is no other class
		search->next_epoch = (word)k_no_epoch;
		break;
	}
}
