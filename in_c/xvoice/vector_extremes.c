// Finds the smallest or the largest element of a vector.
//
// The C version of src/xvoice/vector_extremes.asm. Pass a positive count to vector_extreme_float, vector_extreme_short and vector_extreme_double.
// With zero count the first two give the first element and the last gives 0. The block search needs eight floats at a time.
#include <stdint.h>
#include <string.h>
#include "signal.h"

#define k_lanes 4        // elements that the original compares at a time

// Chooses the minimum or maximum. The second operand wins ties and unordered comparisons.
// Keep the original comparison order for signed zeros and NaNs.
static float better(float best, float next, int largest)
{
	return (largest ? best > next : best < next) ? best : next;
}

// Updates four independent running results per group.
static void compare_groups(float *best, const float *vector, int groups, int largest)
{
	int k;

	for (k = 0; k < groups * k_lanes; k++)
	{
		best[k] = better(best[k], vector[k], largest);
	}
}

// Stores the minimum float, or the maximum when `largest` is nonzero. Start four lanes with the first value.
// Process single values up to a 16-byte boundary, then four at a time until a 32-byte boundary allows groups of 16.
// Stands for vector_smallest_float (0x36bcb0) and vector_largest_float (0x36c070).
void vector_extreme_float(const float *vector, int count, float *result, int largest)
{
	float best[4 * k_lanes];
	int i = 0, k;

	for (k = 0; k < k_lanes; k++)
	{
		best[k] = vector[0];
	}
	for (; i < count && (uintptr_t)(vector + i) % 16 != 0; i++)
	{
		best[0] = better(best[0], vector[i], largest);
	}
	if (i < count && ((uintptr_t)(vector + i) % 32 == 0 || count - i >= k_lanes))
	{
		if ((uintptr_t)(vector + i) % 32 != 0)
		{
			compare_groups(best, vector + i, 1, largest);
			i += k_lanes;
		}
		if (count - i >= 4 * k_lanes)
		{
			for (k = k_lanes; k < 4 * k_lanes; k++)
			{
				best[k] = best[k - k_lanes];
			}
			for (; count - i >= 4 * k_lanes; i += 4 * k_lanes)
			{
				compare_groups(best, vector + i, 4, largest);
			}
			// Merge opposite groups first, then adjacent groups.
			compare_groups(best, best + 2 * k_lanes, 2, largest);
			compare_groups(best, best + k_lanes, 1, largest);
		}
		for (; count - i >= k_lanes; i += k_lanes)
		{
			compare_groups(best, vector + i, 1, largest);
		}
		best[0] = better(better(best[0], best[2], largest), better(best[1], best[3], largest), largest);
	}
	for (; i < count; i++)
	{
		best[0] = better(best[0], vector[i], largest);
	}
	*result = best[0];
}

// Returns the minimum or maximum of complete eight-float blocks. Supply at least one block.
// After combining the two groups of four, the original rotates the second operand through lanes 3, 2 and 1.
// Stands for smallest_float_of_blocks (0x366d42) and largest_float_of_blocks (0x366da1) in src/xvoice/vector_search.asm, which need an address that is
// a multiple of 16.
float extreme_float_of_blocks(const float *vector, int count, int largest)
{
	float best[2 * k_lanes];
	int i;

	memcpy(best, vector, sizeof best);
	for (i = 2 * k_lanes; i < count; i += 2 * k_lanes)
	{
		compare_groups(best, vector + i, 2, largest);
	}
	compare_groups(best, best + k_lanes, 1, largest);
	return better(better(better(best[0], best[3], largest), best[2], largest), best[1], largest);
}

// Maps a double to an unsigned integer that sorts in the same order. Invert negative values to reverse magnitude order.
// Set the sign bit on nonnegative values to place them above all negative values.
static uint64_t order_of(double value)
{
	const uint64_t sign = (uint64_t)1 << 63;
	uint64_t bits;

	memcpy(&bits, &value, sizeof bits);
	return bits & sign ? ~bits : bits | sign;
}

// Stores the smallest or the largest double. It compares the bits, so -0 is smaller than 0, and a NaN lies beyond the infinity of its sign.
// Stands for vector_smallest_double (0x36bda0) and vector_largest_double (0x36c160).
void vector_extreme_double(const double *vector, int count, double *result, int largest)
{
	double best = count > 0 ? vector[0] : 0.0;
	int i;

	for (i = 1; i < count; i++)
	{
		if (largest ? order_of(vector[i]) > order_of(best) : order_of(vector[i]) < order_of(best))
		{
			best = vector[i];
		}
	}
	memcpy(result, &best, sizeof best);
}

// Stores the smallest or the largest short.
// Stands for vector_smallest_short (0x36bfa0) and vector_largest_short (0x36c360).
void vector_extreme_short(const int16_t *vector, int count, int16_t *result, int largest)
{
	int16_t best = vector[0];
	int i;

	for (i = 1; i < count; i++)
	{
		if (largest ? vector[i] > best : vector[i] < best)
		{
			best = vector[i];
		}
	}
	*result = best;
}
