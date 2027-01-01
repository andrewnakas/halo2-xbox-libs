//== in front
#include "coprocessor.h"
//== float_to_long
	return cut_to_long(value);
//== volume_to_factor
	// Split the exponent for ldexp and exp2l. With rounding to nearest, the fractional part lies between -0.5 and 0.5.
	{
		double power = (double)base * exponent;

		whole = (float)round_to_long(power);
		result = (float)((double)exp2l(power - whole) * ldexp(1.0, (int)whole));
	}
