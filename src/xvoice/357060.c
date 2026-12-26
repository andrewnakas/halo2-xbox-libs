// Low-rate speech codec: energies of complex values.
// @flags /O2 /QIf
#include "nelly_lib.h"

void MagSq(const float *re, const float *im, int count, float *out)
{
	for (; count > 0; count--)
	{
		*out++ = *re * *re + *im * *im;
		re++;
		im++;
	}
}

void MagSqIL(const float *in, int count, float *out)
{
	for (; count > 0; count--)
	{
		*out++ = in[0] * in[0] + in[1] * in[1];
		in += 2;
	}
}
