// Speech codec "wmav": small mathematics.
// @flags /O1 /Oi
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
	return pow(value, exponent);
}

double square_root(double value)
{
	return sqrt(value);
}
