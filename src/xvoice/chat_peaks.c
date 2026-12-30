// Chat codec: finds the peaks of a spectrum: spectrum_find_peaks for the envelope, peaks_select for the pitch.
// @flags /O2 /QIf
#include "chat_codec.h"

double ceil(double);    // src/libcmt/math.cpp
void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);

#define k_no_peak 0x7fff                 // a place after all others, for the loops of pitch_rate
#define k_short_order 6                  // the envelope of peaks_select is made with transforms of 2^6 = 64 values
#define k_short_circle 64
#define k_short_half (k_short_circle / 2) // the places of its spectrum up to 4000 Hz
#define k_most_order 7                   // of its filter
#define k_even_places 36                 // places that spectrum_find_peaks takes when it finds hardly any peaks
#define k_even_distance 7                // from one of these to the next

// Finds the peaks of a spectrum, at most 100, with their height and their place between the 256 frequencies, from a parabola
// through each peak and its neighbors. `envelope` gets the energies. If there are fewer than four peaks, k_even_places places at
// equal distances are taken.
// @retail 0x34a900
void spectrum_find_peaks(const float *real, const float *imaginary, float *envelope, float *heights, float *frequencies, int *count)
{
	int peaks[k_max_peaks];
	float frequency;
	int i, at;

	spectrum_energies(real, imaginary, k_spectrum_size, envelope);
	peaks_pick(envelope, 0, k_spectrum_size, k_max_peaks, peaks, count);
	for (i = 0; i < *count; i++)
	{
		at = peaks[i];
		frequencies[i] = at + parabola_find_peak(envelope[at - 1], envelope[at], envelope[at + 1], &heights[i]);
	}
	if (*count <= 3)
	{
		frequency = (float)k_even_distance;
		at = k_even_distance;
		for (i = 0; i < k_even_places; i++)
		{
			frequencies[i] = frequency;
			heights[i] = envelope[at];
			frequency += (float)k_even_distance;
			at += k_even_distance;
		}
		*count = k_even_places;
	}
}

// Finds the places of the values that are larger than their right neighbor and not smaller than their left one, between
// `from` and `to`, at most `limit`. `count` gets their number.
// @retail 0x357d90
void peaks_pick(const float *values, int from, int to, int limit, int *peaks, int *count)
{
	int number = 0;
	int i;

	for (i = from + 1; i < to - 1; i++)
	{
		if (values[i] >= values[i - 1] && values[i] > values[i + 1])
		{
			*peaks++ = i;
			i++;
			number++;
			if (number == limit)
				break;
		}
	}
	*count = number;
}

// Makes the autocorrelation of a signal from its spectrum of `count` energies: how much the signal resembles itself 0 to `order` samples
// later. That is the inverse transform of the energies; 31 of them, at equal distances, are enough here.
// @retail 0x3568b0
static void spectrum_to_correlation(const float *energies, int count, float *correlation, int order)
{
	float data[k_short_circle + 2];
	float width = count / (float)k_short_half;
	int step = TO_FIXED(width);
	int n, i;

	data[0] = 0.0f;
	data[1] = 0.0f;
	n = 2;
	for (i = 1; i < k_short_half; i++)
	{
		data[n++] = energies[ROUND_FIXED(i * step)];
		data[n++] = 0.0f;
	}
	data[n++] = 0.0f;
	data[n] = 0.0f;
	fft_inverse(data, k_short_order, k_fft_divide_inverse);
	memcpy(correlation, data, (order + 1) * sizeof(float));
}

// The energy of the complex value at `at`.
#define TAKE_ENERGY \
	value = data[at]; \
	response[i] = value * value; \
	value = data[at + 1]; \
	response[i] += value * value;

// Tells what a prediction filter leaves of the energy at each of `count` places of the spectrum: `response` gets the factors. They
// are small where the filter has its resonances.
// @retail 0x356aa0
static void filter_get_response(const float *filter, int order, float *response, int count)
{
	float data[k_short_circle + 2];
	int step, i, at;
	float value, width;
	int used;

	memcpy(data, filter, (order + 1) * sizeof(float));
	used = order + 1;
	memset(&data[used], 0, (k_short_circle + 2 - used) * sizeof(float));
	fft_forward(data, k_short_order);
	width = (float)k_short_half / count;
	step = TO_FIXED(width);
	for (i = 0; i < count - 1; i++)
	{
		at = ROUND_FIXED(i * step) * 2;
		TAKE_ENERGY
	}
	at = ROUND_FIXED(i * step) * 2;
	if (at >= k_short_circle)
		response[i] = response[i - 1];
	else
	{
		TAKE_ENERGY
	}
}

// Finds the peaks among the first 97 values of the spectrum, and keeps those below place `count` that stand out from a smooth
// envelope, that of a short prediction filter. `peaks` gets their places and after the last one four times k_no_peak, for
// pitch_rate; `peak_count` gets their number. `largest` is the largest energy of the spectrum; peaks far below it do not count.
// @retail 0x356cd0
void peaks_select(const float *energies, int count, int *peaks, int *peak_count, float largest)
{
	float response[k_low_levels];
	float reflections[k_most_order];
	float correlation[k_most_order + 1];
	float filter[k_most_order];                // one too few for order 7; but with `count` up to 97 the order is at most 6
	float error, minimum;
	int order, i, n, at;

	peaks_pick(energies, 0, k_low_levels, k_max_low_peaks, peaks, peak_count);
	order = (int)ceil(count * 0.052083332f);   // 5 / 96
	if (order > k_most_order)
		order = k_most_order;
	spectrum_to_correlation(energies, count, correlation, order);
	correlation[0] *= 1.000000954f;            // as if a trace of noise were added: the filter stays stable
	filter_from_correlation(correlation, order, filter, reflections, &error);
	filter_widen(filter, filter, order, 0.98f);
	filter_get_response(filter, order, response, count);
	error *= 0.2f;                             // a peak must have a fifth of the envelope, which is the error divided by response[at]
	minimum = largest * 0.00065536f;
	n = 0;
	for (i = 0; i < *peak_count; i++)
	{
		at = peaks[i];
		if (at < count && response[at] * energies[at] >= error && energies[at] > minimum)
			peaks[n++] = at;
	}
	peaks[n] = k_no_peak;
	peaks[n + 1] = k_no_peak;
	peaks[n + 2] = k_no_peak;
	peaks[n + 3] = k_no_peak;
	*peak_count = n;
}
