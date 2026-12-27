// The runtime's functions for floats under names of their own; the speech codec calls these.
// @flags /O1 /Oi
// @symbol __CIpow 0x372d48
double fabs(double);
double cos(double);
double sqrt(double);
double pow(double, double);
#pragma intrinsic(fabs, cos, sqrt, pow)

// The magnitude of a number.
// @retail 0x34b7dc
double absolute(double value)
{
	return fabs(value);
}

// Cosine.
// @retail 0x34b7e3
double cosine(double value)
{
	return cos(value);
}

// A number to a power.
// @retail 0x34b7ea
double power(double value, double exponent)
{
	double result = pow(value, exponent);

	return result;
}

// Square root.
// @retail 0x34b7f8
double square_root(double value)
{
	return sqrt(value);
}
