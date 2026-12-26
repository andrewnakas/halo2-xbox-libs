// Low-rate speech codec: reflection coefficients as angles and back.
// @flags /O2
// @symbol __CIasin 0x373014
#include "nelly_lib.h"

double asin(double);
double sin(double);

void K2ASK(unsigned int count, const float *in, float *out)
{
	unsigned int i;

	for (i = 0; i < count; i++)
		out[i] = (float)asin(in[i]);
}

void ASK2K(unsigned int count, const float *in, float *out)
{
	unsigned int i;

	for (i = 0; i < count; i++)
		out[i] = (float)sin(in[i]);
}
