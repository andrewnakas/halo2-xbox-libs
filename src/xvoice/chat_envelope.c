// Chat codec: the envelope of a spectrum. In the encoder it is drawn through the peaks of the harmonics: envelope_from_peaks, then
// envelope_interpolate. In the decoder it is made from the filter and sharpened: spectrum_to_envelope. Between the two the scale of frequencies
// is changed, see spectrum_warp; frequency_warp finds a frequency on the new scale.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memset(void *, int, unsigned int);

#define k_max_points 80                 // of envelope_interpolate, without the last one
#define k_envelope_cepstrum_size 44     // values with which the decoder describes an envelope
#define k_warp_low_count 87             // values of the lower part in spectrum_warp
#define k_most_rise 0.263034403f        // of a level by envelope_sharpen, as a binary logarithm; it may fall by 1

// Keeps the envelope at multiples of `spacing` only, at most 80, and at its end, and draws straight lines between their binary logarithms.
// `envelope` has `count` energies before, and logarithms after that. As in the original the last value becomes no number if the last of the
// multiples is the end itself, because the line between these two points divides 0 by 0.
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
	// `work` has three arrays of number + 1 entries, each with three more than it needs: first the logarithms, then the places as they are, then these
	// as whole numbers
	positions = work + number + 4;
	indices = (int *)(work + number * 2 + 8);
	// the points: the multiples of `spacing`, and the end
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
	// a straight line from each point to the next
	for (i = 1; i < number + 1; i++)
	{
		slope = (work[i] - work[i - 1]) / (positions[i] - positions[i - 1]);
		for (k = indices[i - 1]; k < indices[i]; k++)
			envelope[k] = (k - positions[i - 1]) * slope + work[i - 1];
	}
}

// Finds the highest peak near each harmonic of the pitch, or takes the spectrum itself where there is none: `envelope` still has
// its energies. Returns their number, at most k_max_peaks. `spacing` is the distance of the harmonics in places of the spectrum;
// each is looked for around the place one distance after the last one found. As in the original the loops read a frequency before
// they compare its index with `count`: with k_max_peaks peaks they read one value behind the array, but do not use it.
// @retail 0x34a580
static int envelope_find_harmonics(const float *envelope, const float *heights, const float *frequencies, int count, float spacing,
	float *out_heights, float *out_frequencies)
{
	float half = spacing * 0.5f;
	float bottom = half;
	float top = half + spacing;
	float limit, best, middle;
	int number = 0;
	int k = 0;
	int i;

	// the first peak that can belong to a harmonic
	while (frequencies[k] < half && k < count)
		k++;
	limit = (float)k_spectrum_size - half;
	while (bottom < limit && number < k_max_peaks)
	{
		// the highest peak between `bottom` and `top`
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
		// it, or the spectrum in the middle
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
		// the range for the next harmonic
		bottom = half + out_frequencies[number];
		top = bottom + spacing;
		if (top > (float)k_spectrum_size)
			top = (float)k_spectrum_size;
		number++;
		while (frequencies[k] < bottom && k < count)
			k++;
	}
	return number;
}

// Draws the envelope as steps at the heights of the harmonic peaks. The steps meet halfway between neighboring peaks.
// Up to halfway to the first peak, the level is just below that peak. The last step lasts one spacing, rounded down to
// a whole number of places or cut short at the end of the spectrum. The envelope then falls slowly.
// `in` holds the energies of the spectrum and `out` receives those of the envelope. They may be the same array.
// @retail 0x34a740
void envelope_from_peaks(const float *in, const float *heights, const float *frequencies, int count, float *out, float spacing)
{
	float peak_heights[k_max_peaks];
	float peak_frequencies[256];               // only k_max_peaks are used
	float level, before, now, middle;
	int number, from, at, i;

	memset(peak_heights, 0, k_max_peaks * sizeof(float));
	memset(peak_frequencies, 0, k_max_peaks * sizeof(float));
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
	if (at > k_spectrum_size)
		at = k_spectrum_size;
	for (; from < at; from++)
		out[from] = level;
	for (i = at; i < k_spectrum_size; i++)
		out[i] = out[i - 1] * 0.999000013f;
}

// Stretches the lower part of an envelope of 256 values and presses the upper part together, as the ear does. Below k_warp_low_count
// value i of `out` is read from place i * 203 / 256, to the nearest whole number. From there on it is ((n + 65) * i + 209) / 256 + 29,
// where n is i * 162 / 256 to the nearest one, and the rest of the last division is dropped. `in` and `out` may be the same: it goes
// from the end to the beginning and never reads what it has written.
// @retail 0x357ce0
void spectrum_warp(const float *in, float *out)
{
	dword at;                   // times 256: in the lower part where to read, in the upper one i * 162 / 256
	dword i;

	out += k_spectrum_size - 1;
	at = 256 * 162 + 128;
	for (i = k_spectrum_size - 1; i > k_warp_low_count - 1; i--)
	{
		at -= 162;
		*out-- = in[((((at >> 8) + 65) * i + 209) >> 8) + 29];
	}
	at = k_warp_low_count * 203 + 128;
	i = k_warp_low_count;
	while (i--)
	{
		at -= 203;
		*out-- = in[at >> 8];
	}
}

// Returns where spectrum_warp has put a frequency, about. Both are places in a spectrum of 256 values up to 4000 Hz.
// @retail 0x357d50
float frequency_warp(float frequency)
{
	if (frequency > 97.0f)
		return (1.40234375f - frequency * 0.00160217285f) * frequency + 1.7890625f;
	return frequency * 1.26953125f;
}

// Turns the spectrum parameters and the gain of a frame into levels, as binary logarithms, and phases, 64 of each, on the scale of
// spectrum_warp. `reflections` gets the 12 reflection coefficients, `filter` the 13 coefficients of the filter.
// @retail 0x34b620
void spectrum_to_envelope(const float *parameters, float gain, float *levels, float *phases, float *reflections, float *filter)
{
	float spectrum[k_envelope_circle + 2];
	float cepstrum[k_envelope_cepstrum_size];

	reflections_from_angles(k_chat_codec_order, parameters, reflections);
	filter_from_reflections(reflections, filter, k_chat_codec_order);
	filter_to_cepstrum(gain, filter, k_chat_codec_order, cepstrum, k_envelope_cepstrum_size);
	cepstrum_to_envelope(cepstrum, k_envelope_cepstrum_size, k_envelope_order, spectrum);
	pairs_split(spectrum, levels, phases, k_envelope_size);
	envelope_sharpen(levels, gain, reflections);
}

// Raises the peaks of the envelope, 64 levels, and deepens the valleys, so that the noise of the codec is heard less. In the end
// all levels are moved so that the highest one stays the same.
// @retail 0x3582a0
void envelope_sharpen(float *levels, float gain, const float *reflections)
{
	float envelope[5];
	float before, after, product, base, first_reflection, magnitude_squared, square, twice, level, change, back;
	int index, new_index;
	int i, angle, part, n;

	vector_find_largest(levels, k_envelope_size, &before, &index);
	product = 1.0f;
	// a smooth envelope at five places, that of a filter with the first reflection coefficient alone
	for (i = 1; i < k_chat_codec_order; i++)
	{
		float lost = reflections[i] * reflections[i];       // the part of the energy that this stage takes away
		float kept = 1.0f - lost;

		product *= kept;
	}
	base = gain - log2_fast(product) * 0.5f;
	first_reflection = reflections[0];
	square = first_reflection * first_reflection + 1.0f;
	twice = reflections[0] * -2.0f;
	for (n = 0, angle = 0; n <= 4; n++)
	{
		magnitude_squared = twice * g_cosine_table[angle] + square;
		angle += 32;
		envelope[n] = base - log2_fast(magnitude_squared) * 0.5f;
	}
	// each level but the first moves away from the smooth envelope by half of its distance, but not by more than the limits, and
	// below the sixteenth only by a part of that
	for (i = 1; i < k_envelope_size; i++)
	{
		part = i >> 4;
		level = (envelope[part + 1] - envelope[part]) * ((i & 15) * 0.0625f) + envelope[part];
		change = (levels[i] - level) * 0.5f;
		if (change > k_most_rise)
			change = k_most_rise;
		else
			change = change > -1.0f ? change : -1.0f;
		if (i < 16)
		{
			float part_of_change = i * 0.0625f;

			change *= part_of_change;
		}
		levels[i] += change;
	}
	vector_find_largest(levels, k_envelope_size, &after, &new_index);
	back = before - after;
	for (i = 0; i < k_envelope_size; i++)
		levels[i] += back;
}

// Turns a cepstrum into a spectrum of 2^`order` / 2 + 1 pairs: the level as a binary logarithm, and the phases that a filter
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
