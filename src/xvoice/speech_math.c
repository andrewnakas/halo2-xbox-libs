// Functions of the C runtime under names of the codec's own.
// @flags /O1 /Oi
// @symbol __CIpow 0x372d48
double fabs(double);
double cos(double);
double sqrt(double);
double pow(double, double);
#pragma intrinsic(fabs, cos, sqrt, pow)

// Returns the magnitude of a number.
// @retail 0x34b7dc
double absolute(double value)
{
	return fabs(value);
}

// Returns the cosine of an angle in radians.
// @retail 0x34b7e3
double cosine(double value)
{
	return cos(value);
}

// Returns pow(value, exponent) in double precision.
// @retail 0x34b7ea
double power(double value, double exponent)
{
	double result = pow(value, exponent);

	return result;
}

// Returns the square root of a number.
// @retail 0x34b7f8
double square_root(double value)
{
	return sqrt(value);
}
