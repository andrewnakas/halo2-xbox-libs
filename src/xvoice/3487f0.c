// Low-rate speech codec: sum of products.
// @flags /O2 /QIf
#include "nelly_lib.h"

int __stdcall ippsDotProd_32f(const float *a, const float *b, int count, float *sum);

float ippNellyDotProd(const float *a, const float *b, int count)
{
	float sum;

	ippsDotProd_32f(a, b, count, &sum);
	return sum;
}
