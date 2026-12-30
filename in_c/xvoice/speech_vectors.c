// The sum of the products of two vectors, as the speech codec calculates it.
//
// The C version of the assembly in src/xvoice/speech_vectors.c.
#include "codecs.h"

// Returns the sum of the products a[i] * b[i]. It is made with the 53 bits of a double, from the last product to the first, so that the rounding is
// that of the original. More than 4 products first go to three partial sums, in turn; two wait until these are joined, and up to two are left over.
// Stands for float_dot_product (0x3476eb).
float float_dot_product(const float *a, const float *b, short count)
{
	double sum = 0.0;
	int i = count - 1;

	if (count > 4)
	{
		double partial[3];
		int end = (count - 2) % 3 + 1, k;        // the two that wait are products `end` and end - 1

		for (k = 0; k < 3; k++, i--)
		{
			partial[k] = (double)a[i] * b[i];
		}
		for (k = 0; i > end; k = (k + 1) % 3, i--)
		{
			partial[k] += (double)a[i] * b[i];
		}
		sum = partial[0] + partial[1] + (double)a[end - 1] * b[end - 1] + (partial[2] + (double)a[end] * b[end]);
		i -= 2;
	}
	for (; i >= 0; i--)
	{
		sum += (double)a[i] * b[i];
	}
	return (float)sum;
}
