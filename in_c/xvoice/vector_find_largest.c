// Finds the largest element of a vector and its index.
//
// The C version of src/xvoice/vector_find_largest.asm.
#include <stdint.h>
#include <string.h>
#include "signal.h"

#define k_block 2048                // elements of which the largest is found at once
#define k_fewest_for_blocks 34

// Returns the largest element of a long vector; *index gets its place. Up to an address that is a multiple of 16 and behind the last multiple of 8
// elements it looks at them one by one. In between it finds the largest element of a block of up to 2048 first, and looks up its bits if it is larger
// than the one before. So, as in the original, the place can be that of a later element if the largest is 0 and the vector has -0, too; and if there
// is a NaN, the result depends on where. (A signaling NaN, which never comes from a calculation, may make the original search without end.)
// Stands for find_largest_float (0x356ec4). count is at least 34.
float find_largest_float(const float *vector, int count, int *index)
{
	float best = vector[0];
	int best_index = 0, i, end;

	for (i = 0; i < count && (uintptr_t)(vector + i) % 16 != 0; i++)
	{
		if (vector[i] > best)
		{
			best = vector[i];
			best_index = i;
		}
	}
	for (end = i + (count - i) / 8 * 8; i < end; i += k_block)
	{
		float of_block = extreme_float_of_blocks(vector + i, end - i < k_block ? end - i : k_block, 1);

		if (!(best >= of_block))
		{
			best = of_block;
			best_index = i;
			while (memcmp(&vector[best_index], &best, sizeof best) != 0)
			{
				best_index++;
			}
		}
	}
	for (i = end; i < count; i++)
	{
		if (vector[i] > best)
		{
			best = vector[i];
			best_index = i;
		}
	}
	*index = best_index;
	return best;
}

// Finds the largest element, *result, and its place, *index: that of the first one that is as large, but for what find_largest_float says. `index` may
// be null if only the value is wanted. Returns 0, or a number below 0 for a null pointer or a count below 1. The table of functions of the original
// calls it MinIndx, though it looks for the largest, not the smallest element.
// Stands for ippsMinIndx_32f (0x356e24).
int ippsMinIndx_32f(const float *vector, int count, float *result, int *index)
{
	if (vector == 0 || result == 0)
	{
		return k_signal_null_pointer;
	}
	if (count <= 0)
	{
		return k_signal_bad_count;
	}
	if (index == 0)
	{
		return ippsMax_32f(vector, count, result);
	}
	*result = count >= k_fewest_for_blocks ? find_largest_float(vector, count, index) : find_extreme_float(vector, count, index, 1);
	return k_signal_ok;
}
