// Chat codec: finds the peaks of a spectrum: spectrum_find_peaks for the envelope, peaks_select for the pitch.
// @flags /O2 /QIf
#include "chat_codec.h"

double ceil(double);
void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);

#define k_low_levels 97                  // values of the spectrum in which peaks_select looks, up to 1500 Hz
#define k_max_low_peaks 48
#define k_no_peak 0x7fff                 // a place behind all others, for the loops of pitch_rate

// Finds the peaks of a spectrum, at most 100, with their height and their place between the 256 frequencies, from a parabola
// through each peak and its neighbors. `envelope` gets the energies. If there are fewer than four peaks, 36 places at equal
// distances are taken.
// @retail 0x34a900
void spectrum_find_peaks(const float *real, const float *imaginary, float *envelope, float *heights, float *frequencies, int *count)
{
	int peaks[k_max_peaks];
	float frequency;
	int i, at;

	spectrum_energies(real, imaginary, 256, envelope);
	peaks_pick(envelope, 0, 256, k_max_peaks, peaks, count);
	for (i = 0; i < *count; i++)
	{
		at = peaks[i];
		frequencies[i] = at + parabola_find_peak(envelope[at - 1], envelope[at], envelope[at + 1], &heights[i]);
	}
	if (*count <= 3)
	{
		frequency = 7.0f;
		at = 7;
		for (i = 0; i < 36; i++)
		{
			frequencies[i] = frequency;
			heights[i] = envelope[at];
			frequency += 7.0f;
			at += 7;
		}
		*count = 36;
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

// Makes the autocorrelation, `order` + 1 values, that belongs to a spectrum of energies, from 31 of its values.
// @retail 0x3568b0
static void spectrum_to_correlation(const float *magnitudes, int count, float *correlation, int order)
{
	float data[66];
	float width = count / 32.0f;
	int step = round_to_int(width * 32768.0f);
	int n, i;

	data[0] = 0.0f;
	data[1] = 0.0f;
	n = 2;
	for (i = 1; i < 32; i++)
	{
		data[n++] = magnitudes[(i * step + 0x4000) >> 15];
		data[n++] = 0.0f;
	}
	data[n++] = 0.0f;
	data[n] = 0.0f;
	fft_inverse(data, 6, k_fft_divide_inverse);
	memcpy(correlation, data, (order + 1) * sizeof(float));
}

// The square of the magnitude of the complex value at `at`.
#define TAKE_POWER \
	value = data[at]; \
	envelope[i] = value * value; \
	value = data[at + 1]; \
	envelope[i] += value * value;

// Tells what a prediction filter leaves of the energy at each of `count` frequencies.
// @retail 0x356aa0
static void filter_get_response(const float *filter, int order, float *envelope, int count)
{
	float data[66];
	int step, i, at;
	float value, width;
	int used;

	memcpy(data, filter, (order + 1) * sizeof(float));
	used = order + 1;
	memset(&data[used], 0, (66 - used) * sizeof(float));
	fft_forward(data, 6);
	width = 32.0f / count;
	step = round_to_int(width * 32768.0f);
	for (i = 0; i < count - 1; i++)
	{
		at = ((i * step + 0x4000) >> 15) * 2;
		TAKE_POWER
	}
	at = ((i * step + 0x4000) >> 15) * 2;
	if (at >= 64)
		envelope[i] = envelope[i - 1];
	else
	{
		TAKE_POWER
	}
}

// Finds the peaks that stand out from a smooth envelope, that of a filter of order 7 at most, among the first `count` values.
// Four times k_no_peak follows behind the last one, for pitch_rate. `value` is the largest value of the spectrum; peaks far
// below it do not count.
// @retail 0x356cd0
void peaks_select(const float *magnitudes, int count, int *peaks, int *peak_count, float value)
{
	float envelope[k_low_levels];
	float reflections[7];
	float correlation[8];
	float filter[7];
	float error, minimum;
	int order, i, n, at;

	peaks_pick(magnitudes, 0, k_low_levels, k_max_low_peaks, peaks, peak_count);
	order = (int)ceil(count * 0.052083332f);
	if (order > 7)
		order = 7;
	spectrum_to_correlation(magnitudes, count, correlation, order);
	correlation[0] *= 1.000000954f;
	filter_from_correlation(correlation, order, filter, reflections, &error);
	filter_widen(filter, filter, order, 0.98f);
	filter_get_response(filter, order, envelope, count);
	error *= 0.2f;
	minimum = value * 0.00065536f;
	n = 0;
	for (i = 0; i < *peak_count; i++)
	{
		at = peaks[i];
		if (at < count && envelope[at] * magnitudes[at] >= error && magnitudes[at] > minimum)
			peaks[n++] = at;
	}
	peaks[n] = k_no_peak;
	peaks[n + 1] = k_no_peak;
	peaks[n + 2] = k_no_peak;
	peaks[n + 3] = k_no_peak;
	*peak_count = n;
}
