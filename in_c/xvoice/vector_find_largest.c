// Finds the largest element of a vector and its index.
//
// The C version of src/xvoice/vector_find_largest.asm.
#include <stdint.h>
#include <string.h>
#include "signal.h"

#define k_block 2048                // elements of which the largest is found at once
#define k_fewest_for_blocks 34

// Returns the maximum and stores its index. Scan singles up to a 16-byte boundary, then blocks of up to 2048 floats,
// then the remaining singles. Search a winning block for the first exact bit match. With both signs of zero this can
// select a later zero. NaN results depend on the comparison order.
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
		float block_max = extreme_float_of_blocks(vector + i, end - i < k_block ? end - i : k_block, 1);

		// An unordered comparison also selects the block.
		if (!(best >= block_max))
		{
			best = block_max;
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

// Stores the maximum in *result despite the original name MinIndx. Pass a null index for the value alone.
// Otherwise store the first matching index, subject to the block search rules above. Return 0 on success,
// -8 for a null vector or result, or -6 for a count below 1.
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
