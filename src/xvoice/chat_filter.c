// Chat codec: the filter of linear prediction: from an envelope (envelope_to_filter, in the encoder), from and to reflection coefficients,
// and its cepstrum, from which the decoder makes the envelope again.
// @symbol __CIasin 0x373014
// @flags /O2 /QIf
#include "chat_codec.h"

#define k_max_filter_order 18

double asin(double);
double sin(double);

// Finds the filter of linear prediction, `order` + 1 coefficients, for an envelope of 256 energies given as binary logarithms.
// `gain` gets the binary logarithm of its gain. The envelope is changed: spectrum_warp works on it in place. The inverse
// transform of the energies at every fourth place is the autocorrelation, and that gives the filter.
// @retail 0x34a340
void envelope_to_filter(float *envelope, int order, float *gain, float *coefficients, float *reflections)
{
	float spectrum[k_envelope_circle + 2];
	float error;
	int i, k;

	spectrum_warp(envelope, envelope);
	for (i = 0, k = 0; i < k_spectrum_size; i += k_spectrum_size / k_envelope_size, k += 2)
	{
		spectrum[k] = exp2_fast(envelope[i]);
		spectrum[k + 1] = 0.0f;
	}
	spectrum[k_envelope_circle] = exp2_fast(envelope[k_spectrum_size - 1]);
	spectrum[k_envelope_circle + 1] = 0.0f;
	fft_inverse(spectrum, k_envelope_order, k_fft_divide_inverse);
	vector_scale(spectrum + 1, order, 0.999998987f, spectrum + 1);     // as if a trace of noise were added: the filter stays stable
	filter_from_correlation(spectrum, order, coefficients, reflections, &error);
	*gain = log2_fast(error) * 0.5f;
}

// Makes the filter of order `i` + 1 from that of order `i` and one more reflection coefficient. `up` and `down` count the places.
#define ADD_REFLECTION(filter, last, reflection, i, up, down) \
	filter[i + 1] = -reflection; \
	for (up = 1, down = i; up <= i; up++, down--) \
		filter[up] = last[up] - reflection * last[down];

// Finds a prediction filter and its reflection coefficients from the autocorrelation, by the method of Levinson and Durbin:
// from the filter of each order that of the next one. `coefficients` gets `order` + 1 values, the first one 1, and
// `reflections` `order` values; `order` is at most 18. `error` gets what is left of the energy.
// @retail 0x357ab0
void filter_from_correlation(const float *correlation, int order, float *coefficients, float *reflections, float *error)
{
	float work[k_max_filter_order + 1];
	float left = correlation[0];
	float *now, *before, *swap;
	float sum, reflection;
	int i, k, j;

	if (left == 0.0f)
		left = 9.99999991e-38f;
	if (order & 1)                       // the two change places in each round: the last filter has to be in `coefficients`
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
		j = i + 1;                       // not used, is here for the compiler only
		for (k = 0; k <= i; k++)
			sum += now[k] * correlation[i + 1 - k];
		// a stable filter has reflection coefficients between -1 and 1
		reflection = sum / left;
		if (reflection > 0.999899983f)
			reflection = 0.999899983f;
		else if (reflection < -0.999899983f)
			reflection = -0.999899983f;
		*reflections++ = reflection;
		swap = now;
		now = before;
		before = swap;
		ADD_REFLECTION(now, before, reflection, i, k, j)
		left *= 1.0f - reflection * reflection;
	}
	*error = left;
}

// Makes a prediction filter from its reflection coefficients, the last step of filter_from_correlation alone. `filter` gets
// `order` + 1 values, the first one 1; `order` is at most 18.
// @retail 0x358a20
void filter_from_reflections(const float *reflections, float *filter, int order)
{
	float work[k_max_filter_order + 1];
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
		k = reflections[i];
		ADD_REFLECTION(filter, before, k, i, j, n)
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

// Makes the cepstrum of a prediction filter, `count` values, 1 to 44, by recursion. The first one is the gain; the others say how the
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
