// Finds the smallest or the largest element of a vector together with its index, and the index of an element of known value.
//
// The C version of src/xvoice/vector_search.asm. Its functions for whole blocks of elements are in vector_extremes.c:
//   smallest_short_of_blocks (0x366ba2), largest_short_of_blocks (0x366c12)      vector_extreme_short, which takes any count
//   smallest_float_of_blocks (0x366d42), largest_float_of_blocks (0x366da1)      extreme_float_of_blocks
#include <stdint.h>
#include "signal.h"

// Tells whether `value` is better than the best element so far. For the smallest element a NaN counts as better, as in the original, and every
// number after it as better again; for the largest one a NaN never is.
static int is_better(double value, double best, int largest)
{
	return largest ? value > best : !(value >= best);
}

// Returns the smallest or, if `largest` is not 0, the largest element; *index gets its place, that of the first one if there are several (but for
// the smallest the search begins anew after a NaN). count is at least 1.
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

// The same for double.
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

// The same for elements of 4 bytes. The original looks up floats with it, by their bits.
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
