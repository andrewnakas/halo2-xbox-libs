// Chat codec: the filter of linear prediction: from an envelope, from and to reflection coefficients, and its cepstrum.
// @symbol __CIasin 0x373014
// @flags /O2 /QIf
#include "chat_codec.h"

double asin(double);
double sin(double);

// Finds the filter of linear prediction for an envelope given as binary logarithms. `gain` gets the binary logarithm of its
// gain. `envelope` is warped by it, see spectrum_warp.
// @retail 0x34a340
void envelope_to_filter(float *envelope, int order, float *gain, float *coefficients, float *reflections)
{
	float spectrum[130];
	float error;
	int i, k;

	spectrum_warp(envelope, envelope);
	for (i = 0, k = 0; i < 256; i += 4, k += 2)
	{
		spectrum[k] = exp2_fast(envelope[i]);
		spectrum[k + 1] = 0.0f;
	}
	spectrum[128] = exp2_fast(envelope[255]);
	spectrum[129] = 0.0f;
	fft_inverse(spectrum, 7, k_fft_divide_inverse);
	vector_scale(spectrum + 1, order, 0.999998987f, spectrum + 1);
	filter_from_correlation(spectrum, order, coefficients, reflections, &error);
	*gain = log2_fast(error) * 0.5f;
}

// Finds a prediction filter and its reflection coefficients from the autocorrelation, by the method of Levinson and Durbin:
// from the filter of each order that of the next one. `error` gets what is left of the energy.
// @retail 0x357ab0
void filter_from_correlation(const float *correlation, int order, float *coefficients, float *reflections, float *error)
{
	float work[19];
	float left = correlation[0];
	float *now, *before, *swap;
	float sum;
	int i, k, j;

	if (left == 0.0f)
		left = 9.99999991e-38f;
	if (order & 1)                       // the two change places in each round: the last filter shall stand in `coefficients`
	{
		now = work;
		before = coefficients;
	}
	else
	{
		now = coefficients;
		before = work;
	}
	before[0] = 1.0f;
	now[0] = 1.0f;
	for (i = 0; i < order; i++)
	{
		sum = 0.0f;
		j = i + 1;                       // not used, stands here for the compiler only
		for (k = 0; k <= i; k++)
			sum += now[k] * correlation[i + 1 - k];
		sum /= left;
		if (sum > 0.999899983f)
			sum = 0.999899983f;
		else if (sum < -0.999899983f)
			sum = -0.999899983f;
		*reflections++ = sum;
		swap = now;
		now = before;
		before = swap;
		now[i + 1] = -sum;
		for (k = 1, j = i; k <= i; k++, j--)
			now[k] = before[k] - sum * before[j];
		left *= 1.0f - sum * sum;
	}
	*error = left;
}

// Makes a prediction filter from its reflection coefficients, the last step of filter_from_correlation alone. `filter` gets
// `order` + 1 values, the first one 1.
// @retail 0x358a20
void filter_from_reflections(const float *reflection, float *filter, int order)
{
	float work[19];
	float *before, *swap;
	float k;
	int i, j, n;

	filter[0] = 1.0f;
	if (order & 1)
	{
		before = filter;
		filter = work;
	}
	else
		before = work;
	for (i = 0; i < order; i++)
	{
		swap = filter;
		filter = before;
		before = swap;
		k = reflection[i];
		filter[i + 1] = -k;
		for (j = 1, n = i; j <= i; j++, n--)
			filter[j] = before[j] - k * before[n];
	}
}

// Multiplies coefficient i of a filter with `factor`^i, which makes its resonances wider.
// @retail 0x366ac0
void filter_widen(const float *in, float *out, int order, float factor)
{
	float power = 1.0f;
	int i;

	for (i = 0; i <= order; i++)
	{
		*out++ = *in++ * power;
		power *= factor;
	}
}

// Turns reflection coefficients into their arc sines; these are what is quantized.
// @retail 0x34a2e0
void reflections_to_angles(int count, const float *in, float *out)
{
	while (count--)
	{
		*out = (float)asin(*in);
		out++;
		in++;
	}
}

// Turns arc sines back into reflection coefficients.
// @retail 0x34a310
void reflections_from_angles(int count, const float *in, float *out)
{
	while (count--)
	{
		*out = (float)sin(*in);
		in++;
		out++;
	}
}

// Makes the cepstrum of a prediction filter, `count` values, by recursion. The first one is the gain; the others say how the
// levels of the spectrum, as logarithms, are put together from cosines. cepstrum_to_envelope makes the spectrum from it.
// @retail 0x355e30
void filter_to_cepstrum(float gain, const float *filter, int order, float *cepstrum, int count)
{
	int last = count - 1;
	int limit = order > last ? last : order;
	int n, k;
	float sum;

	cepstrum[0] = gain;
	for (n = 1; n <= limit; n++)
	{
		sum = -(n * filter[n]);
		for (k = 1; k < n; k++)
		{
			float term = filter[k] * cepstrum[n - k];
			sum -= term;
		}
		cepstrum[n] = sum;
	}
	for (; n <= last; n++)
	{
		sum = 0.0f;
		for (k = 1; k <= order; k++)
		{
			float term = filter[k] * cepstrum[n - k];
			sum -= term;
		}
		cepstrum[n] = sum;
	}
	for (n = 1; n <= last; n++)
		cepstrum[n] *= g_cepstrum_scale[n];
}
