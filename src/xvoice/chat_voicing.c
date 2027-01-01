// Chat codec: how voiced a frame is, and pitch and voicing of its first half. Begin with voicing_find, for the second half,
// and encoder_find_first_half.
// @flags /O2 /QIf
#include "chat_codec.h"

double fabs(double);
double log10(double);

#define SQR(x) ((x) * (x))

#define k_line_steps 32                // values of g_line_shape from one place of the spectrum to the next
#define k_line_half 112                // values on each side of the line's middle: three and a half places
#define k_least_voicing 0.071428575f   // 1 / 14: what voicing_correct adds to a voicing that would be next to nothing
#define k_low_end 86.0f                // places of the spectrum in which voicing_find uses all harmonics: up to 1344 Hz
#define k_high_end 160.0f              // and in which it uses any at all: up to 2500 Hz
#define k_unused_peak_limit 54.4f      // peaks_add_differences does not look at it

extern const float g_line_shape[k_line_half * 2]; // shape of a pure tone, centered at k_line_half

// Returns how well a pitch explains the spectrum. A perfect fit approaches 1. Harmonics up to place `band` count.
// Around each, half way to its neighbors, the spectrum is compared with the shape that a pure tone has there; what is left over,
// as a share of the energy, counts against the pitch. The result is 1 less the mean of these shares.
// @retail 0x356040
float voicing_of_pitch(float pitch, const s_complex *spectrum, int band)
{
	float sum = 0.0f;
	float spacing = (float)k_spectrum_circle / pitch;
	int count = (int)(band / spacing);
	int step = TO_FIXED(spacing);
	int half = step >> 1;
	int end = ROUND_FIXED(half);
	int position = 0;           // of the harmonic, a fixed-point number like `step` and `half`
	int i;

	for (i = 1; i <= count; i++)
	{
		float power = 1e-16f;
		float rest;
		float value, rest_re, rest_im;
		float re, im;
		int start;
		int at;                    // in g_line_shape, from its middle
		int j;
		const s_complex *p;

		position += step;
		start = end;
		end = ROUND_FIXED(position + half);
		// from half way to the harmonic below to half way to the one above; the line has the level found at its middle
		p = &spectrum[ROUND_FIXED(position)];
		re = p->re;
		im = p->im;
		at = start * k_line_steps - ((position + 0x200) >> 10);     // rounded: k_line_steps are 2^5, so 10 of the 15 bits go
		p = &spectrum[start];
		j = start;
		for (; at <= -k_line_half; at += k_line_steps)
		{
			power += SQR(p->re) + SQR(p->im);
			p++;
			j++;
		}
		rest = power;
		for (; at < k_line_half && j < end; at += k_line_steps)
		{
			power += SQR(p->re) + SQR(p->im);
			rest_re = p->re - re * g_line_shape[at + k_line_half];
			rest_im = p->im - im * g_line_shape[at + k_line_half];
			rest += SQR(rest_re) + SQR(rest_im);
			j++;
			p++;
		}
		for (; j < end; j++)
		{
			value = SQR(p->re) + SQR(p->im);
			power += value;
			rest += value;
			p++;
		}
		sum += rest / power;
	}
	return 1.0f - sum / count;
}

// Returns how far voicing_of_pitch should look, a place in the spectrum: 3.9 times the distance of the harmonics, rounded, at most `count`.
// So it compares three harmonics as a rule, and four if the rounding reaches the fourth.
// @retail 0x3561e0
int voicing_get_band(int count, float pitch)
{
	int band = round_to_int((float)k_spectrum_circle / pitch * 3.9f);

	if (band > count)
		band = count;
	return band;
}

// Turns `explained`, the share of the peaks' heights that a pitch explains, into a voicing: 0 if the whole is less than `low` dB above
// what is not explained, 1 if it is more than `high` dB above, and a straight line between them.
// @retail 0x349d00
static float voicing_from_explained(float low, float high, float explained)
{
	float ratio;

	if (explained <= 0.0f)
		explained = 1e-06f;
	else if (explained >= 1.0f)
		explained = 0.999998987f;
	ratio = (float)log10(1.0f - explained) * -10.0f;
	if (ratio < low)
		return 0.0f;
	if (ratio > high)
		return 1.0f;
	return (ratio - low) / (high - low);
}

// Corrects the voicing by how much the samples resemble themselves one period later (`peak`): next to nothing means unvoiced,
// from 0.45 on at least partly voiced. If the frame before was more voiced, and not next to nothing, the result goes three
// tenths of the way to its voicing if the pitch was similar, and whether it was or not it is at least k_least_voicing.
// @retail 0x349d90
float voicing_correct(float peak, float voicing, float previous_voicing, float pitch, float previous_pitch)
{
	float result;

	if (peak <= 0.01f)
		result = 0.0f;
	else
		result = voicing;
	if (peak >= 0.449999988f)
	{
		peak -= 0.449999988f;
		if (peak * (pitch * 0.5f) < 1.0f)      // less than one of the pitch / 2 harmonics would be voiced
			peak += k_least_voicing;
		if (peak > result)
			result = peak;
	}
	if (previous_voicing > result && previous_voicing >= k_least_voicing)
	{
		if (previous_pitch * 1.25f > pitch && previous_pitch * 0.8f < pitch)
			result = result * 0.7f + previous_voicing * 0.3f;
		if (result < k_least_voicing)
			result += k_least_voicing;
	}
	return result;
}

// Refines the pitch and estimates voicing from the lower peaks of the spectrum. The cutoff is an eighth of a
// spacing above the fifth harmonic or the last one up to k_low_end, whichever is higher. It never exceeds
// k_high_end. The `count` peaks must be in order of frequency. The function changes only the heights it uses.
// `state` holds this function's estimate for the previous frame, before voicing_correct adjusts it. A higher estimate
// lowers the threshold for staying voiced. Both `state` and `voicing` get the new estimate.
// @retail 0x349e70
void voicing_find(float *state, float *envelope, float *pitch, float *voicing, float *heights, float *frequencies, int count)
{
	float peak_frequencies[k_max_peaks];
	float peak_heights[k_max_peaks];
	float scaled[k_spectrum_size];
	float initial_pitch = *pitch;
	float spacing = (float)k_spectrum_circle / initial_pitch;
	float harmonics_to_low_end = initial_pitch * (k_low_end / k_spectrum_circle);
	// `value` is the largest energy, then the place of a peak, then a square: one variable only for the compiler (docs/STEERED.md)
	float top, largest, value, refined, total, explained, ratio, result;
	int harmonic_count, bins, used_peak_count, i, k, peak_count;

	// `top`: the place in the spectrum up to which the peaks are used
	harmonics_to_low_end = harmonics_to_low_end >= 0.0f ? harmonics_to_low_end : harmonics_to_low_end - 1.0f;
	harmonic_count = (int)harmonics_to_low_end;
	if (harmonic_count < 5)
		harmonic_count = 5;
	top = (harmonic_count + 0.125f) * spacing;
	if (top > k_high_end)
		top = k_high_end;
	ROUND(bins, top)
	bins++;
	for (i = 0; i < count; i++)
	{
		if (frequencies[i] > top)
			break;
	}
	used_peak_count = i;
	if (used_peak_count > 0)
	{
		vector_find_largest(heights, used_peak_count, &largest, &i);
		vector_find_largest(envelope, bins, &value, &i);
		// heights and envelope from 0 to 1; peaks that lie below the envelope count much less
		largest = largest > value ? largest : value;
		vector_compress(heights, used_peak_count, largest, heights);
		vector_compress(envelope, bins, largest, scaled);
		for (k = 0; k < used_peak_count; k++)
		{
			int at;

			value = frequencies[k];
			ROUND(at, value)

			if (heights[k] < scaled[at])
			{
				ratio = heights[k] / scaled[at];
				value = ratio * ratio;
				heights[k] = heights[k] * (value * value);
			}
		}
		peaks_add_differences(heights, frequencies, used_peak_count, k_unused_peak_limit, peak_heights, peak_frequencies, &peak_count);
		pitch_refine_in_spectrum(initial_pitch, peak_heights, peak_frequencies, peak_count, &total, &refined, &explained);
	}
	else
	{
		refined = initial_pitch;
		explained = 0.0f;
	}
	result = voicing_from_explained(4.5f - *state * 0.5f, 13.0f, explained);
	*state = result;
	*pitch = refined;
	*voicing = result;
}

// Estimates fourth roots after dividing by scale (1 if zero), giving a small positive result even for zero input.
// @retail 0x357960
void vector_compress(const float *in, int count, float scale, float *out)
{
	int i;

	if (scale == 0.0f)
		scale = 1.0f;
	else
		scale = 1.0f / scale;
	vector_scale(in, count, scale, out);
	for (i = 0; i < count; i++)
		out[i] = root4_fast(out[i]);
}

// Returns the voicing of the first half of a frame. If the neighboring halves differ in voicing by less than 0.15, it uses their mean. Otherwise it
// chooses the less voiced neighbor if `middle_peak` is below 0.35 and the more voiced neighbor otherwise. `middle_peak` measures how much the
// samples in the first half resemble themselves one period later.
// It multiplies the chosen voicing by `middle_peak` divided by that neighbor's peak. It uses at least 0.1 for either
// neighbor's peak and limits the result to 0 through 1. `last_peak` gets `peak` for the next frame, but at least 0.1.
// @retail 0x34aaa0
static float voicing_between(float previous_voicing, float voicing, float *last_peak, float peak, float middle_peak)
{
	float result;

	if (*last_peak < 0.1f)
		*last_peak = 0.1f;
	if (peak < 0.1f)
		peak = 0.1f;
	if (fabs(voicing - previous_voicing) < 0.15000000596046448)
		result = (previous_voicing + voicing) * 0.5f;
	else
	{
		if (middle_peak < 0.35f)
			result = voicing > previous_voicing ? previous_voicing / *last_peak : voicing / peak;
		else
			result = voicing > previous_voicing ? voicing / peak : previous_voicing / *last_peak;
		result *= middle_peak;
	}
	if (result < 0.0f)
		result = 0.0f;
	else if (result > 1.0f)
		result = 1.0f;
	*last_peak = peak;
	return result;
}

// Finds pitch and voicing of the first half of a frame. The middle of its window lies `offset` samples before the newest one.
// `peak` is how much the second half resembles itself one period later; with `creak` 1 the pitch is searched at twice the
// period and then halved again.
// @retail 0x34ab70
void encoder_find_first_half(s_encoder_state *encoder, s_frame_parameters *params, int offset, int unused_frame_flags, float peak, int creak)
{
	s_sample_ring *input;
	float samples[k_longest_window];
	float pitch, middle_peak;
	int count;

	pitch = pitch_between(encoder->last_pitch, params->second.pitch, encoder->last_voicing, params->second.voicing[0]);
	if (creak == 1)
		pitch *= 2.0f;
	input = encoder->input;
	count = window_length_for_pitch(pitch);
	sample_ring_get(input, offset, count, samples);
	window_hamming(samples, count);
	params->first.pitch = pitch_refine_in_time(samples, count, pitch, &middle_peak, 0.1f);
	if (creak == 1)
		params->first.pitch *= 0.5f;
	params->first.voicing[0] = voicing_between(encoder->last_voicing, params->second.voicing[0], &encoder->last_peak, peak, middle_peak);
}
