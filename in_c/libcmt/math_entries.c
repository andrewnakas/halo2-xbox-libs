// sinh, cosh, tanh, exp and fmod.
//
// The C version of src/libcmt/math_entries.asm, and of the jump tables that choose the code for each class of argument. The register entries
// for sinh, cosh, tanh and fmod share their C implementations with the stack entries.
#include <math.h>
#include "math_parts.h"

// Returns the hyperbolic sine of x, (e^x - e^-x) / 2.
// Stands for sinh (0x372d14) and __CIsinh (0x372d2c).
double crt_sinh(double x)
{
	if (isnan(x))
	{
		return math_no_number(_operation_sinh, x);
	}
	return x == 0.0 || isinf(x) ? x : math_sinh(x);
}

// Returns the hyperbolic cosine of x, (e^x + e^-x) / 2.
// Stands for cosh (0x372d1e) and __CIcosh (0x372d36).
double crt_cosh(double x)
{
	if (isnan(x))
	{
		return math_no_number(_operation_cosh, x);
	}
	if (x == 0.0)
	{
		return 1.0;
	}
	return isinf(x) ? (double)INFINITY : math_cosh(x);
}

// Returns the hyperbolic tangent of x, sinh(x) / cosh(x).
// Stands for tanh (0x372d25) and __CItanh (0x372d3d).
double crt_tanh(double x)
{
	if (isnan(x))
	{
		return math_no_number(_operation_tanh, x);
	}
	if (x == 0.0)
	{
		return x;
	}
	if (isinf(x))
	{
		return x < 0.0 ? -1.0 : 1.0;
	}
	return math_tanh(x);
}

// Returns e to the power of x.
// Stands for exp (0x372ff8) and __CIexp, its second entry.
double crt_exp(double x)
{
	if (isnan(x))
	{
		return math_no_number(_operation_exp, x);
	}
	if (x == 0.0)
	{
		return 1.0;
	}
	if (isinf(x))
	{
		return x < 0.0 ? 0.0 : (double)INFINITY;
	}
	return math_exp(x);
}

// Returns the remainder of x / y with the sign of x. A zero dividend gives +0 for finite nonzero y.
// After handling NaNs, the original reports a domain error for a zero divisor or either infinity.
// Stands for fmod (0x373b60) and __CIfmod (0x373b6a).
double crt_fmod(double x, double y)
{
	if (isnan(x) || isnan(y))
	{
		return math_no_number_of_two(_operation_fmod, x, y);
	}
	if (isinf(x) || isinf(y) || y == 0.0)
	{
		return math_domain_error(_operation_fmod, x, y);
	}
	return x == 0.0 ? 0.0 : math_fmod(x, y);
}
