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

extern const float g_line_shape[k_line_half * 2]; // what a pure tone looks like in the spectrum: a line, 1 in the middle

// Tells how well a pitch explains the spectrum: 1 if there is nothing but its harmonics. Those up to place `band` count. Around
// each, half way to its neighbors, the spectrum is compared with the shape that a pure tone has there; what is left over, as a
// share of the energy, counts against the pitch. The result is 1 less the mean of these shares.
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
		// from half way to the harmonic below to half way to the one above; the line has the level that stands at its middle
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

// Tells how far voicing_of_pitch should look, a place in the spectrum: to just below the fourth harmonic, at most `count`. So it
// compares three harmonics as a rule.
// @retail 0x3561e0
int voicing_get_band(int count, float pitch)
{
	int band = round_to_int((float)k_spectrum_circle / pitch * 3.9f);

	if (band > count)
		band = count;
	return band;
}

// Turns the share of the spectrum that a pitch explains, `explained`, into a voicing: 0 if the whole is less than `low` dB above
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
// tenths of the way to its voicing if the pitch was similar, and in any case it is never 0.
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

// Refines the pitch and finds the voicing from the lower peaks of the spectrum: five harmonics, or all up to about 1350 Hz if
// that is more, but none above 2500 Hz. The `count` peaks must be in order of their frequency; their heights are changed.
// `state` is the voicing of the frame before, which makes it easier to stay voiced, and gets the new one, as `voicing` does.
// @retail 0x349e70
void voicing_find(float *state, float *envelope, float *pitch, float *voicing, float *heights, float *frequencies, int count)
{
	float peak_frequencies[k_max_peaks];
	float peak_heights[k_max_peaks];
	float scaled[k_spectrum_size];
	float old = *pitch;
	float spacing = (float)k_spectrum_circle / old;
	float limit = old * 0.16796875f;
	float top, largest, value, refined, total, explained, ratio, result;
	int number, bins, used, i, k, peak_count;

	// `top`: the place in the spectrum up to which the peaks are used
	limit = limit >= 0.0f ? limit : limit - 1.0f;
	number = (int)limit;
	if (number < 5)
		number = 5;
	top = (number + 0.125f) * spacing;
	if (top > 160.0f)
		top = 160.0f;
	ROUND(bins, top)
	bins++;
	for (i = 0; i < count; i++)
	{
		if (frequencies[i] > top)
			break;
	}
	used = i;
	if (used > 0)
	{
		vector_find_largest(heights, used, &largest, &i);
		vector_find_largest(envelope, bins, &value, &i);
		// heights and envelope from 0 to 1; peaks that lie below the envelope count much less
		largest = largest > value ? largest : value;
		vector_compress(heights, used, largest, heights);
		vector_compress(envelope, bins, largest, scaled);
		for (k = 0; k < used; k++)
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
		peaks_add_differences(heights, frequencies, used, 54.4f, peak_heights, peak_frequencies, &peak_count);
		pitch_refine_in_spectrum(old, peak_heights, peak_frequencies, peak_count, &total, &refined, &explained);
	}
	else
	{
		refined = old;
		explained = 0.0f;
	}
	result = voicing_from_explained(4.5f - *state * 0.5f, 13.0f, explained);
	*state = result;
	*pitch = refined;
	*voicing = result;
}

// Divides a vector by `scale` (by 1 if that is 0) and takes the fourth roots.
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

// Finds the voicing of a frame's first half from that of its neighbors and from how much the samples resemble themselves
// there, `middle_peak`. If both neighbors are nearly the same it is their mean; else that of one neighbor, times
// `middle_peak` over the peak of that one: of the less voiced neighbor if `middle_peak` is small, else of the other.
// `last_peak` gets `peak` for the next frame, but at least 0.1.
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
// period and then halved again. `unused` is not used.
// @retail 0x34ab70
void encoder_find_first_half(s_encoder_state *encoder, s_frame_parameters *params, int offset, int unused, float peak, int creak)
{
	s_sample_ring *input;
	float samples[261];
	float pitch, middle_peak;
	int count;

	pitch = pitch_between(encoder->last_pitch, params->pitch, encoder->last_voicing, params->voicing[0]);
	if (creak == 1)
		pitch *= 2.0f;
	input = encoder->input;
	count = window_length_for_pitch(pitch);
	sample_ring_get(input, offset, count, samples);
	window_hamming(samples, count);
	params->first_pitch = pitch_refine_in_time(samples, count, pitch, &middle_peak, 0.1f);
	if (creak == 1)
		params->first_pitch *= 0.5f;
	params->first_voicing[0] = voicing_between(encoder->last_voicing, params->voicing[0], &encoder->last_peak, peak, middle_peak);
}
