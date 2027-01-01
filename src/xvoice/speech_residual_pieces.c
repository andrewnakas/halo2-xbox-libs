// The steps of search_warp_residual (speech_residual_shift.c), which bends the residual so that its pitch runs evenly: they
// find the pulses by their energy and move the piece around each one a little, to where it fits the target. Begin with
// warp_half_frame, at the end.
// `shift` is how many samples the residual lags behind (if positive, it is read that much earlier), in samples with a
// fraction; `start` is how far the half frame is done.
// @flags /O1 /Oi
#include "wmav_functions.h"

double fabs(double);
double sqrt(double);
int abs(int);
#pragma intrinsic(fabs, sqrt, abs)

#define SCALED(value, factor) ((short)((float)(((value) * (factor)))))
#undef MAX                                                // the one of the header asks the other way round, and the bytes differ then
#define MAX(a, b) ((a) < (b) ? (b) : (a))

#define k_most_moved 167                                  // samples; search_warp_residual has pieces of 90 at most
#define k_filter_reach 8                                  // samples to each side of a place that excitation_at_lag reads
#define k_least_correlation 0.1f                          // with less the frame drops its shift
#define k_low_correlation 0.4f                            // with less the pitch is changed to work the shift off
#define k_least_match 0.7f                                // of a moved piece with the target
// Below these correlations a pulse hardly moves farther away from no shift, if the shift is above large_shift or most_shift
#define k_large_shift_correlation 0.3f
#define k_most_shift_correlation 0.5f

// Interpolation filters, an eighth of a sample apart: row 4 is for the middle sample itself, row 0 for the place half a sample before it
extern const float g_warp_filters[8][7];

// Measures the energy around each sample, over half_window samples to either side. It is 0 at both ends and from sample 320
// on.
// @retail 0x34b7ff
void warp_energy_contour(const float *in, float *out, word count, const s_shift_limits *limits)
{
	short i;

	float_clear(out, count);
	for (i = limits->half_window; i < count - limits->half_window; i++)
	{
		if (i < 2 * k_most_frame_samples)
			out[i] = float_dot_product(&in[i - limits->half_window], &in[i - limits->half_window], (word)(limits->half_window * 2 + 1));
	}
}

// Gives each sample of a frame, and a few after it, its pitch lag on a straight line between two lags.
// @retail 0x34b871
void warp_lag_contour(float *lags, float from, float to, word count, const s_shift_limits *limits)
{
	float difference = (float)(to - from);
	float step = (float)((double)difference / count);
	short i;

	for (i = 0; i < count + limits->ahead; i++)
		lags[i] = i * step + from;
}

// Drops the shift if the frame has no pitch, a low correlation or too large a shift. Else it decides in which direction the
// shift is worked off, and changes the pitch by one sample that way if the correlation is low. The pitch stays within the
// limits.
// @retail 0x34b8bf
void warp_update_shift(word type, float correlation, float *pitch, float *shift, short *direction, short *start, short min_lag, short max_lag,
	const s_shift_limits *limits)
{
	if (type == k_class_unvoiced || type == k_class_silence || correlation < k_least_correlation || absolute(*shift) > limits->most_shift)
	{
		*shift = 0.0f;
		*start = 0;
		*direction = 0;
	}
	else
	{
		if (*shift > limits->begin_correction)
			*direction = -1;
		if (*shift < -(float)limits->begin_correction)
			*direction = 1;
		if (*shift <= limits->end_correction && *direction == -1)
			*direction = 0;
		if (*shift >= -(float)limits->end_correction && *direction == 1)
			*direction = 0;
		if (correlation < k_low_correlation)
			*pitch += *direction;
	}
	*pitch = MIN(MAX((float)min_lag, *pitch), (float)max_lag);
}

// Clears the flag has_pulse if no pulse stands out: compares the highest energy in the piece, without two places at each end, with a level times
// the length of the piece. The level starts at 1.3 times energy[2] and 0.005 more, and follows the squares of the samples from the sixth on,
// but not of the loud ones.
// @retail 0x34ba06
void warp_check_pulse(short *has_pulse, const float *residual, short count, const float *energy, const s_shift_limits *limits)
{
	float highest_energy, level, square;
	short i;

	if (count > 4)
	{
		highest_energy = energy[2];
		for (i = 1; i < count - 4; i++)
		{
			if (highest_energy <= energy[i + 2])
				highest_energy = energy[i + 2];
		}
	}
	else
		highest_energy = 0.0f;
	level = (float)(energy[2] * 1.3 + 0.005);
	for (i = 5; i < count; i++)
	{
		{ double sample = residual[i]; square = (float)(sample * sample); }
		if (square < level * 2.885)
			level = (float)(square * 0.26 + level * 0.8);
	}
	if (highest_energy / (level * count) < limits->pulse_ratio)
		*has_pulse = 0;
}

// Gives the signal `lag` samples back, rounded to eighths of a sample, from seven samples around that place.
// @retail 0x34bac9
void warp_interpolate(float *out, const float *in, float lag)
{
	double rounding_bias = (lag > 0.0f ? 1.0 : -1.0) * 4.0;   // half a sample, counted in eighths
	short whole = (short)(rounding_bias + lag * 8.0f);
	short eighths;
	short i;

	whole = whole / 8;
	eighths = (short)((whole - lag) * 8.0f + 4.5f);
	whole -= eighths / 8;
	eighths %= 8;
	in += -3 - whole;
	*out = 0.0f;
	for (i = 7; i-- > 0;)
		*out += g_warp_filters[eighths][i] * in[i];
}

// Makes what the residual should look like: every sample is the one a pitch lag before. The past is in front of `out`.
// @retail 0x34bb6b
void warp_make_target(float *out, const float *lags, const s_shift_limits *limits)
{
	short i;

	for (i = 0; i < limits->half + limits->ahead; i++)
		warp_interpolate(out + i, out + i, lags[i]);
}

// A step of warp_find_piece: looks for the highest energy from search_start up to search_end, that one excluded, or to energy_end if that comes
// first. `pulse` becomes its place after the shift.
#define FIND_HIGHEST \
	search_end = MIN(search_end, energy_end); \
	float_max(&energy[search_start], (short)(search_end - search_start), &pulse); \
	pulse += search_start + shift;

// Finds the next piece that is moved, from `start` to a little behind the next pulse (`first` to `last`, the end excluded). `has_pulse`
// becomes 1 if a pulse lies in it that stands out; then `left` and `right` get how many samples its shift may change to either side. Without
// a pulse has_pulse is 0, and `left` and `right` stay as they were.
// @retail 0x34bbb4
void warp_find_piece(short *first, short *last, short *left, short *right, short shift, float pitch, float correlation, const float *residual,
	const float *energy, short *has_pulse, short start, short part, const s_shift_limits *limits)
{
	short energy_end = limits->samples - limits->half * part - limits->half_window + k_residual_margin;
	short far_reach;
	short expected, search_start, search_end;
	short pulse;

	// 1. The highest energy from 0.3 pitches before the start to 1.3 after it
	expected = start - shift;
	search_start = expected - SCALED(pitch, 0.3f);
	far_reach = SCALED(pitch, 1.3f);
	search_end = expected + SCALED(pitch, 1.3f);
	FIND_HIGHEST
	// More than a pitch away: there must be one a pitch earlier
	if (pulse > start + pitch)
	{
		expected = pulse - shift;
		search_start = expected - far_reach;
		search_end = expected - SCALED(pitch, 0.7f);
		FIND_HIGHEST
	}
	// Already done: the one a pitch later
	if (pulse < start)
	{
		expected = pulse - shift;
		search_start = expected + SCALED(pitch, 0.7f);
		search_end = expected + far_reach;
		FIND_HIGHEST
	}
	// 2. The piece ends a little after the pulse. If the pulse does not lie in it, it ends at the half frame at the latest
	*first = start;
	*last = pulse + limits->ahead;
	*last = MIN(*last, limits->half + limits->ahead);
	*has_pulse = 1;
	if (pulse >= *last || pulse < *first)
	{
		*has_pulse = 0;
		*last = MIN(*last, limits->half);
	}
	warp_check_pulse(has_pulse, &residual[*first - shift], (short)(*last - *first), &energy[*first - shift], limits);
	// 3. How far it may go: farther toward no shift, and hardly away from it if the shift is large and the correlation low
	if (*has_pulse)
	{
		if (shift < 0)
		{
			*left = limits->far;
			*right = limits->middle;
		}
		if (shift > 0)
		{
			*left = limits->middle;
			*right = limits->far;
		}
		if (shift == 0)
			*left = *right = limits->middle;
		if ((correlation < k_large_shift_correlation && abs(shift) > limits->large_shift)
			|| (correlation < k_most_shift_correlation && abs(shift) > limits->most_shift))
		{
			if (shift < 0)
				*right = limits->near;
			else
				*left = limits->near;
		}
		*left = MIN(*left, limits->half - shift - k_filter_reach);
		*right = MIN(*right, limits->half + shift - k_filter_reach);
	}
}

// Moves one piece of the residual to where it fits the target best and stretches it on the way: the change of the shift grows from 0 to
// `offset` over the piece. It tries changes from `left` samples down to -`right`, one sample apart, and computes the product with the target
// for each. A parabola through each three neighboring products has its top between them; the highest of these tops gives the change, with a
// fraction of a sample, and the product. That product, divided by the root of both energies (the piece as it is without a change), must
// reach `threshold`. If it does not, or if there is no pulse, the piece keeps the shift of the one before.
// @retail 0x34be50
void warp_piece(float *out, const float *residual, const float *target, float *shift, short *start, short has_pulse, short first, short last,
	short left, short right, float threshold)
{
	float moved[k_most_moved];
	float unchanged_energy = 0.0f;
	float earlier, middle = 0.0f, current = 0.0f;
	short count = last - first;
	float offset = 0.0f;
	float target_energy = dot_product(&target[first], &target[first], count);
	float best, change_per_sample, slope, curve, peak, peak_value;
	short i, j;

	if (target_energy == 0.0f)
		has_pulse = 0;
	if (has_pulse)
	{
		offset = 0.0f;
		best = -1e30f;
		for (i = 0; i <= left + right; i++)
		{
			change_per_sample = (float)(left - i) / (float)count;
			for (j = 0; j < count; j++)
				warp_interpolate(&moved[j], &residual[first + j], j * change_per_sample + *shift);
			if (i == left)
			{
				unchanged_energy = dot_product(moved, moved, count);
				if (unchanged_energy == 0.0f)
					break;
			}
			earlier = middle;
			middle = current;
			current = dot_product(moved, &target[first], count);
			if (i > 1)
			{
				// The peak of the parabola through three neighbors, at most half a sample from the middle one
				slope = (current - earlier) * 0.5f;
				curve = (earlier + current) * 0.5f - middle;
				if (fabs(slope) <= fabs(curve) && curve < 0.0f)
				{
					peak = (float)(slope * -0.5 / curve);
					peak_value = (float)((double)peak * slope * 0.5 + middle);
				}
				else if (slope > 0.0f)
				{
					peak_value = (float)(curve * 0.25 + slope * 0.5 + middle);
					peak = 0.5f;
				}
				else
				{
					peak_value = (float)(middle - slope * 0.5 + curve * 0.25);
					peak = -0.5f;
				}
				if (peak_value > best)
				{
					best = peak_value;
					offset = left - i + 1 - peak;
				}
			}
		}
		if ((target_energy != 0.0f && unchanged_energy != 0.0f ? (float)(best / sqrt(target_energy * unchanged_energy)) : 0.0f) < threshold)
			offset = 0.0f;
	}
	// From here on `offset` is the change for each sample; one variable for both only for the compiler (docs/STEERED.md)
	offset = (1.0f / count) * offset;
	for (j = 0; j < count; j++)
		excitation_at_lag(&out[first + j], &residual[first + j], j * offset + *shift);
	*shift += count * offset;
	*start = first + count;
}

// Shifts half a frame of the residual, piece by piece; without `bend` it moves as a whole, by whole samples. `start` tells
// where to begin and afterward how far it went into the next half; `part` is the number of the half.
// @retail 0x34c137
void warp_half_frame(float *out, float *shift, float correlation, const float *target, const float *residual, short part, short *start, float pitch,
	const float *energy, int bend, const s_shift_limits *limits)
{
	short has_pulse;
	short first, last, left, right;

	if (bend)
	{
		while (*start < limits->half)
		{
			warp_find_piece(&first, &last, &left, &right, (short)*shift, pitch, correlation, residual, energy, &has_pulse, *start, part, limits);
			warp_piece(out, residual, target, shift, start, has_pulse, first, last, left, right, k_least_match);
		}
		*start -= limits->half;
	}
	else
	{
		if (*start < limits->half)
			float_copy(&residual[*start - (short)*shift], &out[*start], (word)(limits->half - *start));
		*start = 0;
	}
}
