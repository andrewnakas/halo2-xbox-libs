// The Fourier transforms of the post filter: fourier_transform_real turns 128 real values into the lower half of their
// spectrum, fourier_inverse_real turns it back, and fourier_transform_complex does the work for both.
// @flags /O1 /Oi
#include "wmav_functions.h"

double cos(double);
double sin(double);
void *memcpy(void *, const void *, unsigned int);

#define k_count 128                                       // values of the inverse transform
#define k_most_samples 1024                               // of the forward one; g_fourier_turns has as many steps for a circle

extern const float g_fourier_turns[];      // pairs: cosine, sine

// Transforms 1 << log_count complex numbers in place, forward (`inverse` 0) or inverse (1). `a` holds the real parts, `b` the
// imaginary ones. The inverse is the same calculation with both exchanged, divided by the count.
// @retail 0x33dc2e
void fourier_transform_complex(float *a, float *b, int log_count, int inverse)
{
	float *re, *im;
	int n, i, j, k, level, distance, step;
	float swap, angle, turned_re, turned_im, cosine, sine;

	if (inverse == 0)
	{
		re = a;
		im = b;
	}
	else if (inverse == 1)
	{
		re = b;
		im = a;
	}
	n = 1 << log_count;
	// 1. Into the order in which the bits of each place are reversed
	j = 0;
	for (i = 0; i < n - 1; i++)
	{
		if (i < j)
		{
			swap = re[i];
			re[i] = re[j];
			re[j] = swap;
			swap = im[i];
			im[i] = im[j];
			im[j] = swap;
		}
		k = n / 2;
		while (k <= j)
		{
			j -= k;
			k /= 2;
		}
		j += k;
	}
	// 2. The levels: two values, `distance` apart, become their sum and their difference after the second one is turned. The distance doubles
	// from level to level.
	for (level = 0; level < log_count; level++)
	{
		distance = 1 << level;
		step = distance * 2;
		for (j = 0; j < distance; j++)
		{
			angle = j * 3.141592741f / distance;
			cosine = (float)cos(angle);
			sine = -(float)sin(angle);
			for (i = j; i < n; i += step)
			{
				k = i + distance;
				turned_re = cosine * re[k] - sine * im[k];
				turned_im = (sine * re[k]) + (cosine * im[k]);
				re[k] = re[i] - turned_re;
				im[k] = im[i] - turned_im;
				re[i] = turned_re + re[i];
				im[i] = turned_im + im[i];
			}
		}
	}
	if (inverse == 1)
	{
		for (i = 0; i < n; i++)
		{
			re[i] *= 1.0f / n;
			im[i] *= 1.0f / n;
		}
	}
}

// Transforms 1 << log_count real samples into the lower half of their spectrum: pairs of a real and an imaginary part, from frequency 0 to
// half the sample rate. That is two floats more than there are samples, so `data` must have room for them. Returns k_wmav_bad_argument for
// more than 1024 samples or a single one. As in the original two other counts pass, though they do not work: for 2 samples the frequency in
// the middle comes out wrong, and a log_count of 16 to 31, which is cut to 16 bits, counts as 0 samples and leads to a division by 0. All
// callers have 7.
// @retail 0x33ddd6
HRESULT fourier_transform_real(float *data, word log_count)
{
	float im[k_most_samples / 2];
	float re[k_most_samples / 2];
	float out[k_most_samples + 2];
	word n, half;
	word step;
	short i, k;
	float *low, *high;
	float even_re, odd_re, even_im, odd_im, middle_im;

	n = (word)(1 << log_count);
	if (n > k_most_samples || n == 1)
		return k_wmav_bad_argument;
	half = (word)(n >> 1);
	step = (word)(k_most_samples / n);
	// 1. Half as many complex numbers: the even samples as real parts, the odd ones as imaginary parts
	for (i = 0; i < half; i++)
	{
		re[i] = data[i * 2];
		im[i] = data[i * 2 + 1];
	}
	fourier_transform_complex(re, im, log_count - 1, 0);
	for (i = 0; i < half; i++)
	{
		data[i * 2] = re[i];
		data[i * 2 + 1] = im[i];
	}
	// 2. Take the spectra of the even and the odd samples apart: they are half the sums and half the differences of the numbers at i and n - i,
	// which count floats, two for each frequency; for the odd ones real and imaginary part change places. Then join them: the odd one, turned by
	// an angle of g_fourier_turns, is added for frequency i / 2; for (n - i) / 2 it is subtracted, and the imaginary part of the result changes
	// its sign. The ends and the middle need less
	out[0] = data[1] + data[0];
	out[1] = 0.0f;
	out[n] = data[0] - data[1];
	out[n + 1] = 0.0f;
	for (i = 2; i < half; i += 2)
	{
		high = &data[n - i];
		low = &data[i];
		even_re = 0.5f * (data[n - i] + low[0]);
		odd_re = 0.5f * (high[1] + low[1]);
		even_im = 0.5f * (low[1] - high[1]);
		odd_im = 0.5f * (high[0] - low[0]);
		k = (short)(step * i / 2);
		out[i] = odd_re * g_fourier_turns[k * 2] + odd_im * g_fourier_turns[k * 2 + 1] + even_re;
		out[i + 1] = odd_im * g_fourier_turns[k * 2] + even_im - odd_re * g_fourier_turns[k * 2 + 1];
		out[n - i] = even_re - odd_re * g_fourier_turns[k * 2] - odd_im * g_fourier_turns[k * 2 + 1];
		out[n - i + 1] = odd_im * g_fourier_turns[k * 2] - even_im - odd_re * g_fourier_turns[k * 2 + 1];
	}
	k = (short)(step * half / 2);
	middle_im = data[half + 1];
	out[half] = middle_im * g_fourier_turns[k * 2] + data[half];
	out[half + 1] = -(middle_im * g_fourier_turns[k * 2 + 1]);
	for (i = 0; i < n + 2; i++)
		data[i] = out[i];
	return k_wmav_ok;
}

// Turns the lower half of a spectrum (65 pairs of a real and an imaginary part) back into 128 samples. The upper half is the
// lower one reversed, with the sign of the imaginary parts changed. Returns k_wmav_bad_argument for another count or if
// `inverse` is not 1.
// @retail 0x33dffe
HRESULT fourier_inverse_half_spectrum(float *data, word log_count, word inverse)
{
	float im[k_count];
	float re[k_count];
	int i, j;

	if (inverse != 1)
		return k_wmav_bad_argument;
	if (1 << log_count != k_count)
		return k_wmav_bad_argument;
	re[0] = data[0];
	im[0] = data[1];
	for (i = 2, j = 1; i < k_count; i += 2, j++)
	{
		re[j] = data[i];
		im[j] = data[i + 1];
		re[k_count - j] = data[i];
		im[k_count - j] = -data[i + 1];
	}
	re[k_count / 2] = data[k_count];
	im[k_count / 2] = data[k_count + 1];
	fourier_transform_complex(re, im, log_count, 1);
	memcpy(data, re, k_count * sizeof(float));
	return k_wmav_ok;
}

// Turns the lower half of a spectrum back into 128 samples, as fourier_inverse_half_spectrum.
// @retail 0x33e0d8
HRESULT fourier_inverse_real(float *data, word log_count)
{
	return fourier_inverse_half_spectrum(data, log_count, 1);
}
