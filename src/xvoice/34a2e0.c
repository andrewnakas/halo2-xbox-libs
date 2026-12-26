// Low-rate speech codec: reflection coefficients as angles and back.
// @flags /O2
// @symbol __CIasin 0x373014
#include "nelly_lib.h"

double asin(double);
double sin(double);

void K2ASK(int count, const float *in, float *out)
{
	for (; count; count--)
		*out++ = (float)asin(*in++);
}

void ASK2K(int count, const float *in, float *out)
{
	for (; count; count--)
		*out++ = (float)sin(*in++);
}
