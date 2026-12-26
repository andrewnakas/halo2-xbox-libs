// Low-rate speech codec: search of a code book of two-dimensional vectors, and reading one of its vectors.
// @flags /O2 /QIf
#include "nelly_lib.h"

int Dim2VectorQuantize(const float *values, const float *table, int count)
{
	int index = 0;
	float distance = 1e38f;
	int best = *(int *)&distance;
	int i;

	for (i = 0; i < count; i++)
	{
		float sum, d;

		d = *table++ - values[0];
		sum = d * d;
		d = *table++ - values[1];
		sum += d * d;
		distance = sum;
		if (*(int *)&distance < best)
		{
			best = *(int *)&distance;
			index = i;
		}
	}
	return index;
}

void Dim2VectorLUT(dword code, const float *table, dword count, float *values)
{
	if (code >= count)
		code = 0;
	values[0] = table[code * 2];
	values[1] = table[code * 2 + 1];
}
