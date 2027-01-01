// The angle that belongs to a sine.
//
// The C version of src/libcmt/math_asin.asm.
#include <math.h>
#include "math_parts.h"

// Returns the inverse sine of x in radians, from -pi/2 to pi/2. Values outside [-1, 1] give a domain error.
// On the unit circle, x is the height. Compute the horizontal distance as sqrt((1 + x) * (1 - x)) for accuracy near either end.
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
