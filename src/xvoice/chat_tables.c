// Chat codec: the search for the nearest entry of a table, single values or pairs, and reading an entry.
// @flags /O2 /QIf
#include "chat_codec.h"

// Returns the place of the nearest value in a table.
// @retail 0x34b6c0
int table_find_nearest(float value, const float *table, int count)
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

// Returns the value at a place; the first one if the place is behind the end.
// @retail 0x34b7c0
float table_get(const float *table, int count, int index)
{
	if (index >= count)
		index = 0;
	return table[index];
}

// Returns the place of the nearest pair of values in a table. The distances are compared as integers, which gives the same
// for positive numbers.
// @retail 0x352400
int pair_find_nearest(const float *values, const float *table, int count)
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

// Gives out the pair at a place; the first one if the place is behind the end.
// @retail 0x352540
void pair_get(dword code, const float *table, dword count, float *values)
{
	if (code >= count)
		code = 0;
	values[0] = table[code * 2];
	values[1] = table[code * 2 + 1];
}
