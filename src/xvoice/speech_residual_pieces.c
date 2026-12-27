// The steps of search_warp_residual (speech_residual_shift.c): pulses are found by their energy, and every piece between two of them is moved
// a little so that it fits the target. Begin with warp_half_frame, at the end.
// @flags /O1 /Oi
#include "wmav_lib.h"

double fabs(double);
double sqrt(double);
int abs(int);
#pragma intrinsic(fabs, sqrt, abs)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define SCALED(value, factor) ((short)((float)(((value) * (factor)))))
#define MAX(a, b) ((a) < (b) ? (b) : (a))

double absolute(double value);
void float_clear(float *values, word count);
void float_copy(const float *from, float *to, word count);
float float_dot_product(const float *a, const float *b, word count);
float dot_product(const float *a, const float *b, short count);
float float_max(const float *values, short count, short *index);
void excitation_at_lag(float *out, const float *excitation, float lag);

extern const float g_warp_filters[8][7];   // interpolation filters, an eighth of a sample apart

// The energy around each sample, over half_window samples to either side; 0 at the edges.
// @retail 0x34b7ff
void warp_energy_contour(const float *in, float *out, word count, const s_shift_limits *limits)
{
	short i;

	float_clear(out, count);
	for (i = limits->half_window; i < count - limits->half_window; i++)
	{
		if (i < 0x140)
			out[i] = float_dot_product(&in[i - limits->half_window], &in[i - limits->half_window], (word)(limits->half_window * 2 + 1));
	}
}

// The pitch lag at each sample of a frame and a little behind it, on a line between two lags.
// @retail 0x34b871
void warp_lag_contour(float *lags, float from, float to, word count, const s_shift_limits *limits)
{
	float difference = (float)(to - from);
	float step = (float)((double)difference / count);
	short i;

	for (i = 0; i < count + limits->ahead; i++)
		lags[i] = i * step + from;
}

// Drops the shift if the frame has no pitch, a low correlation or too large a shift. Else decides in which direction the shift
// is worked off; the pitch goes one sample that way if the correlation is low. The pitch stays within the limits.
// @retail 0x34b8bf
void warp_update_shift(word type, float correlation, float *pitch, float *shift, short *direction, short *start, short min_lag, short max_lag,
	const s_shift_limits *limits)
{
	if (type == k_class_unvoiced || type == k_class_silence || correlation < 0.1f || absolute(*shift) > limits->most_shift)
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
		if (correlation < 0.4f)
			*pitch += *direction;
	}
	*pitch = MIN(MAX((float)min_lag, *pitch), (float)max_lag);
}

// Clears the flag if no pulse stands out: the highest energy against a mean that leaves the loud samples out.
// @retail 0x34ba06
void warp_check_pulse(short *has_pulse, const float *residual, short count, const float *energy, const s_shift_limits *limits)
{
	float most, mean, value;
	short i;

	if (count > 4)
	{
		most = energy[2];
		for (i = 1; i < count - 4; i++)
		{
			if (most <= energy[i + 2])
				most = energy[i + 2];
		}
	}
	else
		most = 0.0f;
	mean = (float)(energy[2] * 1.3 + 0.005);
	for (i = 5; i < count; i++)
	{
		{ double sample = residual[i]; value = (float)(sample * sample); }
		if (value < mean * 2.885)
			mean = (float)(value * 0.26 + mean * 0.8);
	}
	if (most / (mean * count) < limits->pulse_ratio)
		*has_pulse = 0;
}

// The signal a lag back, in eighths of a sample, from seven samples around that place.
// @retail 0x34bac9
void warp_interpolate(float *out, const float *in, float lag)
{
	double sign = (lag > 0.0f ? 1.0 : -1.0) * 4.0;
	short whole = (short)(sign + lag * 8.0f);
	short part;
	const float *filter;
	short i;

	whole = whole / 8;
	part = (short)((whole - lag) * 8.0f + 4.5f);
	whole -= part / 8;
	part %= 8;
	in += -3 - whole;
	*out = 0.0f;
	for (i = 7; i-- > 0;)
		*out += g_warp_filters[part][i] * in[i];
}

// What the residual should look like: every sample is the one a pitch lag before. The past stands in front of `out`.
// @retail 0x34bb6b
void warp_make_target(float *out, const float *lags, const s_shift_limits *limits)
{
	short i;

	for (i = 0; i < limits->half + limits->ahead; i++)
		warp_interpolate(out + i, out + i, lags[i]);
}

// Finds the next pulse, the piece around it that is shifted, and how many samples it may go to either side.
// @retail 0x34bbb4
void warp_find_piece(short *first, short *last, short *left, short *right, short shift, float pitch, float correlation, const float *residual,
	const float *energy, short *has_pulse, short start, short part, const s_shift_limits *limits)
{
	short count = limits->samples - limits->half * part - limits->half_window + 80;
	short ahead;
	short at, from, to;
	short index;

	at = start - shift;
	from = at - SCALED(pitch, 0.3f);
	ahead = SCALED(pitch, 1.3f);
	to = at + SCALED(pitch, 1.3f);
	to = MIN(to, count);
	float_max(&energy[from], (short)(to - from), &index);
	index += from + shift;
	if (index > start + pitch)
	{
		at = index - shift;
		from = at - ahead;
		to = at - SCALED(pitch, 0.7f);
		to = MIN(to, count);
		float_max(&energy[from], (short)(to - from), &index);
		index += from + shift;
	}
	if (index < start)
	{
		at = index - shift;
		from = at + SCALED(pitch, 0.7f);
		to = at + ahead;
		to = MIN(to, count);
		float_max(&energy[from], (short)(to - from), &index);
		index += from + shift;
	}
	*first = start;
	*last = index + limits->ahead;
	*last = MIN(*last, limits->half + limits->ahead);
	*has_pulse = 1;
	if (index >= *last || index < *first)
	{
		*has_pulse = 0;
		*last = MIN(*last, limits->half);
	}
	warp_check_pulse(has_pulse, &residual[*first - shift], (short)(*last - *first), &energy[*first - shift], limits);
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
		if ((correlation < 0.3f && abs(shift) > limits->large_shift) || (correlation < 0.5f && abs(shift) > limits->most_shift))
		{
			if (shift < 0)
				*right = limits->near;
			else
				*left = limits->near;
		}
		*left = MIN(*left, limits->half - shift - 8);
		*right = MIN(*right, limits->half + shift - 8);
	}
}

// Moves one piece of the residual to where it fits the target best and stretches it on the way. A piece without a pulse, or
// whose best correlation is below the threshold, keeps the shift of the piece before.
// @retail 0x34be50
void warp_piece(float *out, const float *residual, const float *target, float *shift, short *start, short has_pulse, short first, short last,
	short left, short right, float threshold)
{
	float work[167];
	float at_zero = 0.0f;
	float before, middle = 0.0f, current = 0.0f;
	short count = last - first;
	float offset = 0.0f;
	float energy = dot_product(&target[first], &target[first], count);
	float best, weight, slope, curve, peak, value;
	short i, j;

	if (energy == 0.0f)
		has_pulse = 0;
	if (has_pulse)
	{
		offset = 0.0f;
		best = -1e30f;
		for (i = 0; i <= left + right; i++)
		{
			weight = (float)(left - i) / (float)count;
			for (j = 0; j < count; j++)
				warp_interpolate(&work[j], &residual[first + j], j * weight + *shift);
			if (i == left)
			{
				at_zero = dot_product(work, work, count);
				if (at_zero == 0.0f)
					break;
			}
			before = middle;
			middle = current;
			current = dot_product(work, &target[first], count);
			if (i > 1)
			{
				slope = (current - before) * 0.5f;
				curve = (before + current) * 0.5f - middle;
				if (fabs(slope) <= fabs(curve) && curve < 0.0f)
				{
					peak = (float)(slope * -0.5 / curve);
					value = (float)((double)peak * slope * 0.5 + middle);
				}
				else if (slope > 0.0f)
				{
					value = (float)(curve * 0.25 + slope * 0.5 + middle);
					peak = 0.5f;
				}
				else
				{
					value = (float)(middle - slope * 0.5 + curve * 0.25);
					peak = -0.5f;
				}
				if (value > best)
				{
					best = value;
					offset = left - i + 1 - peak;
				}
			}
		}
		if ((energy != 0.0f && at_zero != 0.0f ? (float)(best / sqrt(energy * at_zero)) : 0.0f) < threshold)
			offset = 0.0f;
	}
	offset = (1.0f / count) * offset;
	for (j = 0; j < count; j++)
		excitation_at_lag(&out[first + j], &residual[first + j], j * offset + *shift);
	*shift += count * offset;
	*start = first + count;
}

// Shifts half a frame of the residual, piece by piece; without `bend` it moves as a whole.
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
			warp_piece(out, residual, target, shift, start, has_pulse, first, last, left, right, 0.7f);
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
