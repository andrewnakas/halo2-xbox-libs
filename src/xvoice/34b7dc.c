// Speech codec "wmav": small mathematics.
// @flags /O1 /Oi
// @symbol __CIpow 0x372d48
double fabs(double);
double cos(double);
double sqrt(double);
double pow(double, double);
#pragma intrinsic(fabs, cos, sqrt, pow)

double absv(double value)
{
	return fabs(value);
}

double cosine(double value)
{
	return cos(value);
}

double power(double value, double exponent)
{
	double result = pow(value, exponent);

	return result;
}

double square_root(double value)
{
	return sqrt(value);
}
