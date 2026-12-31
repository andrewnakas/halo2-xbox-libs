//== in front
#include "coprocessor.h"
//== float_to_long
	return cut_to_long(value);
//== volume_to_factor
	// The coprocessor only calculates powers of two for small numbers: so the exponent becomes a whole number and a rest from -0.5 to 0.5.
	{
		double power = (double)base * exponent;

		whole = (float)round_to_long(power);
		result = (float)((double)exp2l(power - whole) * ldexp(1.0, (int)whole));
	}
