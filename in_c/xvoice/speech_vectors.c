// The sum of the products of two vectors, as the speech codec calculates it.
//
// The C version of the assembly in src/xvoice/speech_vectors.c.
#include "codecs.h"

// Returns the dot product, accumulating backward in double precision. For five or more terms, sum triples in three lanes.
// Fold two reserved products into the lanes as shown below to match the original rounding. Add any leading terms last.
// Stands for float_dot_product (0x3476eb).
float float_dot_product(const float *a, const float *b, short count)
{
	double sum = 0.0;
	int i = count - 1;

	if (count > 4)
	{
		double partial[3];
		int end = (count - 2) % 3 + 1, k;        // Reserve indices end and end - 1 after taking complete triples.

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
