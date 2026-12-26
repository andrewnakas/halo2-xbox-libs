// Low-rate speech codec: from the coefficients of a filter to its cepstrum.
// @flags /O2 /QIf
#include "nelly_lib.h"

extern const float data_43a5c0[];       // weights of the cepstrum

void NellyAsToCs(float gain, const float *filter, int order, float *cepstrum, int count)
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
		cepstrum[n] *= data_43a5c0[n];
}
