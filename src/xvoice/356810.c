// Low-rate speech codec: a root of a value between 0 and 1.
// @flags /O2 /QIf
#include "nelly_lib.h"

extern const float data_43aa1c[7];      // factors
extern const float data_43aa38[6][6];   // polynomials

float powerpoly_125(float value)
{
	union { float number; int bits; } x;
	const float *p;
	float result, scaled;
	int range;

	x.number = value;
	if (x.bits <= 0x358637bd)
	{
		x.bits = 0x358637bd;
		range = 5;
	}
	else if (x.bits > 0x3a83126f)
	{
		if (x.bits > 0x3c23d70a)
			range = x.bits <= 0x3dcccccd;
		else
			range = 2;
	}
	else if (x.bits <= 0x38d1b717)
	{
		if (x.bits <= 0x3727c5ac)
			range = 5;
		else
			range = 4;
	}
	else
		range = 3;
	scaled = x.number * data_43aa1c[range];
	p = data_43aa38[range];
	result = scaled * *p++;
	result = result + *p++;
	result = result * scaled + *p++;
	result = result * scaled + *p++;
	result = result * scaled + *p++;
	result = result * scaled + *p++;
	return result;
}
