// Finds the smallest or the largest element of a vector together with its index, and the index of an element of known value.
//
// The C version of src/xvoice/vector_search.asm. Its functions for whole blocks of elements are in vector_extremes.c:
//   smallest_short_of_blocks (0x366ba2), largest_short_of_blocks (0x366c12)      vector_extreme_short, which takes any positive count
//   smallest_float_of_blocks (0x366d42), largest_float_of_blocks (0x366da1)      extreme_float_of_blocks
#include <stdint.h>
#include "signal.h"

// Tests whether to replace the current result. For a minimum, either operand being NaN selects the new value.
// For a maximum, either operand being NaN keeps the old value.
static int is_better(double value, double best, int largest)
{
	return largest ? value > best : !(value >= best);
}

// Returns the minimum float or, for nonzero `largest`, the maximum. Stores its first index in *index.
// Pass at least one element. See is_better for NaNs.
// Stands for find_smallest_float_x87 (0x366eb4) and find_largest_float_x87 (0x366efd).
float find_extreme_float(const float *vector, int count, int *index, int largest)
{
	int best = 0, i;

	for (i = 1; i < count; i++)
	{
		if (is_better(vector[i], vector[best], largest))
		{
			best = i;
		}
	}
	*index = best;
	return vector[best];
}

// Returns the minimum or maximum double and stores its first index. The count and NaN rules match find_extreme_float.
// Stands for find_smallest_double_x87 (0x366f4d) and find_largest_double_x87 (0x366f9d).
double find_extreme_double(const double *vector, int count, int *index, int largest)
{
	int best = 0, i;

	for (i = 1; i < count; i++)
	{
		if (is_better(vector[i], vector[best], largest))
		{
			best = i;
		}
	}
	*index = best;
	return vector[best];
}

// Finds the index of the first element that is equal to `value`. It must be there: the search has no other end.
// Stands for find_short (0x366c83), which reads 16 elements at a time, so up to 15 behind the one it finds.
int find_short(const int16_t *vector, int16_t value)
{
	int i = 0;

	while (vector[i] != value)
	{
		i++;
	}
	return i;
}

// Returns the first index with the given 32-bit pattern. The value must occur. The original uses this to match floats bit for bit.
// Stands for find_dword (0x366e03), which reads 8 elements at a time.
int find_dword(const int32_t *vector, int32_t value)
{
	int i = 0;

	while (vector[i] != value)
	{
		i++;
	}
	return i;
}
