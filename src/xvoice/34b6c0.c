// Low-rate speech codec: the nearest value of a table, and reading it back.
// @flags /O2 /QIf
#include "nelly_lib.h"

int ScalarQuant(float value, const float *table, int count)
{
	int best = 0;
	float difference = value - table[0];
	float least = difference * difference;
	float distance;
	int i;

	for (i = 1; i < count; i++)
	{
		difference = value - table[i];
		distance = difference * difference;
		if (distance < least)
		{
			least = distance;
			best = i;
		}
	}
	return best;
}

float ScalarLUT(const float *table, int count, int index)
{
	if (index >= count)
		index = 0;
	return table[index];
}
