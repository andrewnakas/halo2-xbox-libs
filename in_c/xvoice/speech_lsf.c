// The value of a polynomial whose zeros the speech codec looks for, to describe the filter of a frame.
//
// The C version of the assembly in src/xvoice/speech_lsf.c.
#include "codecs.h"

// Computes the value of one of the two polynomials of lpc_to_lsf at an angle a, whose cosine is `x`: cos(n * a) + polynomial[0] * cos((n - 1) * a)
// + ... + polynomial[n - 1], where n is half the order, at least 2. Each cosine comes from the two before it:
//   cos((k + 1) * a) = 2 * cos(a) * cos(k * a) - cos((k - 1) * a)
// These are the polynomials of Chebyshev, if one sees them as functions of x.
// Stands for chebyshev_value (0x34f788).
float chebyshev_value(float x, const float *polynomial, int order)
{
	int i = order / 2 - 1;
	double before = 1.0, cosine = x, sum = polynomial[i];

	for (i--; i >= 0; i--)
	{
		double next;

		sum += cosine * polynomial[i];
		next = 2.0 * (x * cosine) - before;
		before = cosine;
		cosine = next;
	}
	return (float)(sum + cosine);
}
