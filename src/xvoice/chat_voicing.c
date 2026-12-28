// Chat codec: how voiced a frame is, and pitch and voicing of its first half.
// @flags /O2 /QIf
#include "chat_codec.h"

double fabs(double);
double log10(double);

#define SQR(x) ((x) * (x))

extern const float g_line_shape[224];  // shape of a spectral line, 32 values for each step of the spectrum

// How well a pitch explains the spectrum up to `band`, at most 1: around each harmonic the spectrum is compared with the shape
// of a single line.
// @retail 0x356040
float voicing_of_pitch(float pitch, const s_complex *spectrum, int band)
{
	float sum = 0.0f;
	float spacing = 512.0f / pitch;
	int count = (int)(band / spacing);
	int step = round_to_int(spacing * 32768.0f);
	int half = step >> 1;
	int end = (half + 0x4000) >> 15;
	int position = 0;           // of the harmonic, like `step` and `half` times 32768
	int i;

	for (i = 1; i <= count; i++)
	{
		float power = 1e-16f;
		float rest;
		float value, x, y;
		float re, im;
		int start;
		int at;
		int j;
		const s_complex *p;

		position += step;
		start = end;
		end = (position + half + 0x4000) >> 15;
		p = &spectrum[(position + 0x4000) >> 15];
		re = p->re;
		im = p->im;
		at = start * 32 - ((position + 0x200) >> 10);
		p = &spectrum[start];
		j = start;
		for (; at <= -112; at += 32)
		{
			power += SQR(p->re) + SQR(p->im);
			p++;
			j++;
		}
		rest = power;
		for (; at < 112 && j < end; at += 32)
		{
			power += SQR(p->re) + SQR(p->im);
			x = p->re - re * g_line_shape[at + 112];
			y = p->im - im * g_line_shape[at + 112];
			rest += SQR(x) + SQR(y);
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

// How far voicing_of_pitch should look: the first four harmonics, at most `count`.
// @retail 0x3561e0
int voicing_get_band(int count, float pitch)
{
	int band = round_to_int(512.0f / pitch * 3.9f);

	if (band > count)
		band = count;
	return band;
}

// 0 to 1 for a signal to noise ratio between `low` and `high` dB; `error` is, in spite of its name, the share that a pitch explains.
// @retail 0x349d00
static float voicing_from_error(float low, float high, float error)
{
	float ratio;

	if (error <= 0.0f)
		error = 1e-06f;
	else if (error >= 1.0f)
		error = 0.999998987f;
	ratio = (float)log10(1.0f - error) * -10.0f;
	if (ratio < low)
		return 0.0f;
	if (ratio > high)
		return 1.0f;
	return (ratio - low) / (high - low);
}

// Corrects the voicing by how much the samples resemble themselves one period later (`peak`), and by the frame before if its
// pitch was similar.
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
		if (peak * (pitch * 0.5f) < 1.0f)
			peak += 0.071428575f;
		if (peak > result)
			result = peak;
	}
	if (previous_voicing > result && previous_voicing >= 0.071428575f)
	{
		if (previous_pitch * 1.25f > pitch && previous_pitch * 0.8f < pitch)
			result = result * 0.7f + previous_voicing * 0.3f;
		if (result < 0.071428575f)
			result += 0.071428575f;
	}
	return result;
}

// Refines the pitch and finds the voicing from the peaks below about 2500 Hz. `state` is the voicing of the frame before, which
// makes it easier to stay voiced.
// @retail 0x349e70
void voicing_find(float *state, float *envelope, float *pitch, float *voicing, float *heights, float *frequencies, int count)
{
	float peak_frequencies[100];
	float peak_heights[100];
	float scaled[256];
	float old = *pitch;
	float spacing = 512.0f / old;
	float limit = old * 0.16796875f;
	float top, height, value, refined, total, error, ratio, result;
	int number, bins, used, i, k, peak_count;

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
		ippsMinIndx_32f(heights, used, &height, &i);
		ippsMinIndx_32f(envelope, bins, &value, &i);
		height = height > value ? height : value;
		vector_compress(heights, used, height, heights);
		vector_compress(envelope, bins, height, scaled);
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
		pitch_refine_in_spectrum(old, peak_heights, peak_frequencies, peak_count, &total, &refined, &error);
	}
	else
	{
		refined = old;
		error = 0.0f;
	}
	result = voicing_from_error(4.5f - *state * 0.5f, 13.0f, error);
	*state = result;
	*pitch = refined;
	*voicing = result;
}

// Divides by `scale` and takes the fourth root.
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

// The voicing of a frame's first half from that of its neighbours and from how much the samples resemble themselves there.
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

// Finds pitch and voicing of the first half of a frame. The middle of its window lies `offset` samples before the newest one. `peak`
// is how much the second half resembles itself; `creak` as encoder_find_parameters found it.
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
