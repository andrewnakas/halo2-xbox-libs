// Low-rate speech codec: energies of complex values.
// @flags /O2 /QIf
#include "nelly_lib.h"

void MagSq(const float *re, const float *im, int count, float *out)
{
	for (; count > 0; count--)
	{
		float a = *re++;
		float b = *im++;

		*out++ = a * a + b * b;
	}
}

void MagSqIL(const float *in, int count, float *out)
{
	for (; count > 0; count--)
	{
		float b = in[1];
		float a = in[0];

		in += 2;
		*out++ = a * a + b * b;
	}
}
