// Chat codec: the envelope of a spectrum. In the encoder it is drawn through the peaks of the harmonics; in the decoder it is made from the
// filter and sharpened.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memset(void *, int, unsigned int);

#define k_max_points 80                 // of envelope_interpolate, without the last one
#define k_cepstrum_size 44              // values with which the decoder describes a spectrum
#define k_most_rise 0.263034403f        // of a level by envelope_sharpen, as a binary logarithm; it may fall by 1

// Keeps the envelope at multiples of `spacing` only, at most 80, and at its end, and draws lines between them. The result is
// a binary logarithm.
// @retail 0x34a410
void envelope_interpolate(float spacing, float *envelope, int count)
{
	float work[(k_max_points + 2) * 4];
	float last = (float)(count - 1);
	float position;
	double slope;
	float *positions;
	int *indices;
	int number, i, k, at;

	number = (int)(last / spacing) + 1;
	if (number > k_max_points)
		number = k_max_points;
	// `work` has three arrays: the levels, the exact places, and these as whole numbers
	positions = work + number + 4;
	indices = (int *)(work + number * 2 + 8);
	position = 0.0f;
	for (i = 0; i < number; i++)
	{
		ROUND(at, position)
		work[i] = log2_fast(envelope[at]);
		indices[i] = at;
		positions[i] = position;
		position += spacing;
	}
	work[number] = log2_fast(envelope[count - 1]);
	indices[number] = count;
	positions[number] = last;
	for (i = 1; i < number + 1; i++)
	{
		slope = (work[i] - work[i - 1]) / (positions[i] - positions[i - 1]);
		for (k = indices[i - 1]; k < indices[i]; k++)
			envelope[k] = (k - positions[i - 1]) * slope + work[i - 1];
	}
}

// Finds the highest peak near each harmonic of the pitch, or takes the envelope itself where there is none. Returns their
// number, at most 100. `spacing` is the distance of the harmonics; each is looked for one distance behind the last one found.
// @retail 0x34a580
static int envelope_find_harmonics(const float *envelope, const float *heights, const float *frequencies, int count, float spacing,
	float *out_heights,
	float *out_frequencies)
{
	float half = spacing * 0.5f;
	float bottom = half;
	float top = half + spacing;
	float limit, best, middle;
	int number = 0;
	int k = 0;
	int i;

	while (frequencies[k] < half && k < count)
		k++;
	limit = 256.0f - half;
	while (bottom < limit && number < 100)
	{
		best = 0.0f;
		if (k < count)
		{
			for (i = k; frequencies[i] < top && i < count; i++)
			{
				if (heights[i] > best)
				{
					k = i;
					best = heights[i];
				}
			}
		}
		if (best > 0.0f)
		{
			out_heights[number] = best;
			out_frequencies[number] = frequencies[k];
		}
		else
		{
			middle = (top + bottom) * 0.5f;
			ROUND(i, middle)
			out_heights[number] = envelope[i] + 1e-06f;
			out_frequencies[number] = (float)i;
		}
		bottom = half + out_frequencies[number];
		top = bottom + spacing;
		if (top > 256.0f)
			top = 256.0f;
		number++;
		while (frequencies[k] < bottom && k < count)
			k++;
	}
	return number;
}

// Draws the envelope as steps, one for each harmonic with the height of its peak. Behind the last step it falls slowly.
// @retail 0x34a740
void envelope_from_peaks(const float *in, const float *heights, const float *frequencies, int count, float *out, float spacing)
{
	float peak_heights[100];
	float peak_frequencies[256];
	float level, before, now, middle;
	int number, from, at, i;

	memset(peak_heights, 0, 100 * sizeof(float));
	memset(peak_frequencies, 0, 100 * sizeof(float));
	number = envelope_find_harmonics(in, heights, frequencies, count, spacing, peak_heights, peak_frequencies);
	from = 0;
	at = 0;
	level = log2_fast(peak_heights[0]) - 0.05f;
	level = exp2_fast(level);
	before = 0.0f;
	for (i = 0; i < number; i++)
	{
		now = peak_frequencies[i];
		from = at;
		middle = (now + before) * 0.5f;
		ROUND(at, middle)
		for (; from < at; from++)
			out[from] = level;
		level = peak_heights[i];
		before = now;
	}
	at += (int)spacing;
	if (at > 256)
		at = 256;
	for (; from < at; from++)
		out[from] = level;
	for (i = at; i < 256; i++)
		out[i] = out[i - 1] * 0.999000013f;
}

// Stretches the lower part of an envelope of 256 values and presses the upper part together, as the ear does.
// @retail 0x357ce0
void spectrum_warp(const float *in, float *out)
{
	dword at;                   // times 256: in the lower part where to read, in the upper one a factor for it that grows with `i`
	dword i;

	out += 255;
	at = 256 * 162 + 128;
	for (i = 255; i > 86; i--)
	{
		at -= 162;
		*out-- = in[((((at >> 8) + 65) * i + 209) >> 8) + 29];
	}
	at = 87 * 203 + 128;
	i = 87;
	while (i--)
	{
		at -= 203;
		*out-- = in[at >> 8];
	}
}

// Tells where spectrum_warp has put a frequency, about. Both are places in a spectrum of 256 values up to 4000 Hz.
// @retail 0x357d50
float frequency_warp(float frequency)
{
	if (frequency > 97.0f)
		return (1.40234375f - frequency * 0.00160217285f) * frequency + 1.7890625f;
	return frequency * 1.26953125f;
}

// Turns the spectrum parameters and the gain of a frame into levels, as binary logarithms, and phases, 64 of each.
// `reflection` gets the 12 reflection coefficients, `filter` the 13 coefficients of the filter.
// @retail 0x34b620
void spectrum_to_envelope(const float *parameters, float gain, float *magnitude, float *phase, float *reflection, float *filter)
{
	float spectrum[130];
	float cepstrum[k_cepstrum_size];

	reflections_from_angles(k_chat_codec_order, parameters, reflection);
	filter_from_reflections(reflection, filter, k_chat_codec_order);
	filter_to_cepstrum(gain, filter, k_chat_codec_order, cepstrum, k_cepstrum_size);
	cepstrum_to_envelope(cepstrum, k_cepstrum_size, 7, spectrum);
	pairs_split(spectrum, magnitude, phase, 64);
	envelope_sharpen(magnitude, gain, reflection);
}

// Raises the peaks of the envelope and deepens the valleys, so that the noise of the codec is heard less. In the end all
// levels are moved so that the highest one stays the same.
// @retail 0x3582a0
void envelope_sharpen(float *magnitude, float gain, const float *reflection)
{
	float envelope[5];
	float before, after, product, base, k, square, twice, level, change;
	int index, new_index;
	int i, part, n, m;

	ippsMinIndx_32f(magnitude, 64, &before, &index);
	product = 1.0f;
	// a smooth envelope at five places, that of a filter with the first reflection coefficient alone
	for (i = 1; i < k_chat_codec_order; i++)
		product *= (1.0f - (reflection[i] * reflection[i]));
	base = gain - log2_fast(product) * 0.5f;
	k = reflection[0];
	square = k * k + 1.0f;
	twice = reflection[0] * -2.0f;
	for (n = 0, part = 0; n <= 4; n++)
	{
		k = twice * g_cosine_table[part] + square;
		part += 32;
		envelope[n] = base - log2_fast(k) * 0.5f;
	}
	// each level moves away from the smooth envelope by half of its distance
	for (i = 1; i < 64; i++)
	{
		part = i >> 4;
		level = (envelope[part + 1] - envelope[part]) * ((i & 15) * 0.0625f) + envelope[part];
		change = (magnitude[i] - level) * 0.5f;
		if (change > k_most_rise)
			change = k_most_rise;
		else
			change = change > -1.0f ? change : -1.0f;
		if (i < 16)
		{
			level = i * 0.0625f;
			change *= level;
		}
		magnitude[i] += change;
	}
	ippsMinIndx_32f(magnitude, 64, &after, &new_index);
	change = before - after;
	for (i = 0; i < 64; i++)
		magnitude[i] += change;
}

// Turns a cepstrum into a spectrum of 2^`order` / 2 + 1 pairs: the level as a binary logarithm, and the phase that a filter
// with these levels has if it delays as little as possible. `spectrum` needs room for 2^`order` + 2 values.
// @retail 0x3588c0
void cepstrum_to_envelope(const float *cepstrum, int count, int order, float *spectrum)
{
	int size = 1 << order;
	int i, k;

	memset(spectrum, 0, (size + 2) * sizeof(float));
	spectrum[0] = cepstrum[0];
	// 1 + ln 2 and 1 - ln 2: the sum of both sides gives the levels as binary logarithms, their difference the phases in radians
	for (i = 1, k = size - 1; i < count; i++, k--)
	{
		spectrum[i] = cepstrum[i] * 1.69314718f;
		spectrum[k] = cepstrum[i] * 0.306852818f;
	}
	fft_forward(spectrum, order);
}
