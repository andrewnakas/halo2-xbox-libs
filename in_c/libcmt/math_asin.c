// The angle that belongs to a sine.
//
// The C version of src/libcmt/math_asin.asm.
#include <math.h>
#include "math_parts.h"

// Returns the angle whose sine is x, in radians, from -pi/2 to pi/2. On a circle with the radius 1 it belongs to the point at the height x, which
// lies sqrt(1 - x*x) to the right; crt_acos says more. An x below -1 or above 1 is a domain error.
// Stands for asin (0x373028) and __CIasin (0x373014).
double crt_asin(double x)
{
	if (isnan(x))
	{
		return math_no_number(_operation_asin, x);
	}
	if (fabs(x) > 1.0)
	{
		return math_domain_error(_operation_asin, x, 0.0);
	}
	return (double)atan2l(x, sqrt((1.0 + x) * (1.0 - x)));
}
