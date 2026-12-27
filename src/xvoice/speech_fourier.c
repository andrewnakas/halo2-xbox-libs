// The Fourier transforms of the post filter: fourier_transform_real turns 128 real values into the lower half of their spectrum,
// fourier_inverse_real turns it back; fourier_transform_complex does the work.
// @flags /O1 /Oi
#include "wmav_lib.h"

double cos(double);
double sin(double);
void *memcpy(void *, const void *, unsigned int);

#define k_count 128

extern const float g_fourier_turns[];      // pairs: cosine, sine

// Fourier transform of complex numbers in place, forward or inverse; the inverse divides by their count.
// @retail 0x33dc2e
void fourier_transform_complex(float *a, float *b, int log_count, int inverse)
{
	float *re, *im;
	int n, i, j, k, l, half, step;
	float t, u, c, s;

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
	j = 0;
	for (i = 0; i < n - 1; i++)
	{
		if (i < j)
		{
			t = re[i];
			re[i] = re[j];
			re[j] = t;
			t = im[i];
			im[i] = im[j];
			im[j] = t;
		}
		k = n / 2;
		while (k <= j)
		{
			j -= k;
			k /= 2;
		}
		j += k;
	}
	for (l = 0; l < log_count; l++)
	{
		half = 1 << l;
		step = half * 2;
		for (j = 0; j < half; j++)
		{
			t = j * 3.141592741f / half;
			c = (float)cos(t);
			s = -(float)sin(t);
			for (i = j; i < n; i += step)
			{
				k = i + half;
				t = c * re[k] - s * im[k];
				u = (s * re[k]) + (c * im[k]);
				re[k] = re[i] - t;
				im[k] = im[i] - u;
				re[i] = t + re[i];
				im[i] = u + im[i];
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

// Fourier transform of real samples, 1 << log_count of them: gives the lower half of the spectrum, two values more than there
// are samples. k_wmav_bad_argument for more than 1024.
// @retail 0x33ddd6
HRESULT fourier_transform_real(float *data, word log_count)
{
	float im[512];
	float re[512];
	float out[1026];
	word n, half;
	word step;
	short i, k;
	float *a, *b;
	float ar, ai, br, bi, x;

	n = (word)(1 << log_count);
	if (n > 1024 || n == 1)
		return k_wmav_bad_argument;
	half = (word)(n >> 1);
	step = (word)(1024 / n);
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
	out[0] = data[1] + data[0];
	out[1] = 0.0f;
	out[n] = data[0] - data[1];
	out[n + 1] = 0.0f;
	for (i = 2; i < half; i += 2)
	{
		b = &data[n - i];
		a = &data[i];
		ar = 0.5f * (data[n - i] + a[0]);
		ai = 0.5f * (b[1] + a[1]);
		br = 0.5f * (a[1] - b[1]);
		bi = 0.5f * (b[0] - a[0]);
		k = (short)(step * i / 2);
		out[i] = ai * g_fourier_turns[k * 2] + bi * g_fourier_turns[k * 2 + 1] + ar;
		out[i + 1] = bi * g_fourier_turns[k * 2] + br - ai * g_fourier_turns[k * 2 + 1];
		out[n - i] = ar - ai * g_fourier_turns[k * 2] - bi * g_fourier_turns[k * 2 + 1];
		out[n - i + 1] = bi * g_fourier_turns[k * 2] - br - ai * g_fourier_turns[k * 2 + 1];
	}
	k = (short)(step * half / 2);
	x = data[half + 1];
	out[half] = x * g_fourier_turns[k * 2] + data[half];
	out[half + 1] = -(x * g_fourier_turns[k * 2 + 1]);
	for (i = 0; i < n + 2; i++)
		data[i] = out[i];
	return k_wmav_ok;
}

// From the lower half of a spectrum back to samples. k_wmav_bad_argument unless there are 128 and the direction is inverse.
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

// From the lower half of a spectrum back to 128 samples.
// @retail 0x33e0d8
HRESULT fourier_inverse_real(float *data, word log_count)
{
	return fourier_inverse_half_spectrum(data, log_count, 1);
}
