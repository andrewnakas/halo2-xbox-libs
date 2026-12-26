// Low-rate speech codec: the cosine window.
// @flags /O2 /QIf
#include "nelly_lib.h"

double cos(double);

// multiplies with a - b * cos(2 * pi * i / (count - 1))
void WindowKernel(float *samples, int count, float a, float b)
{
	float *end = samples + count - 1;
	int half = count >> 1;
	float x = b;
	float cosine = (float)cos(6.283185482f / (count - 1));
	float y = b * cosine;
	float z, factor;
	int i;

	cosine += cosine;
	factor = a - x;
	*samples++ *= factor;
	*end-- *= factor;
	factor = a - y;
	*samples++ *= factor;
	*end-- *= factor;
	for (i = 2; i + 2 < half; i += 3)
	{
		z = (float)(y * cosine) - x;
		factor = a - z;
		*samples++ *= factor;
		*end-- *= factor;
		x = (float)(z * cosine) - y;
		factor = a - x;
		*samples++ *= factor;
		*end-- *= factor;
		y = (float)(x * cosine) - z;
		factor = a - y;
		*samples++ *= factor;
		*end-- *= factor;
	}
	if (i < half)
	{
		z = (float)(y * cosine) - x;
		factor = a - z;
		*samples++ *= factor;
		*end-- *= factor;
		i++;
		if (i < half)
		{
			x = (float)(z * cosine) - y;
			factor = a - x;
			*samples++ *= factor;
			*end-- *= factor;
		}
	}
	if (count & 1)
		*samples *= a + b;
}
