// The checked entry of the search for the largest element.
//
// The C version of src/xvoice/vector_largest.asm.
#include "signal.h"

// Finds the largest element of a vector, *result. Returns 0, or a number below 0 for a null pointer or a count below 1.
// Stands for ippsMax_32f (0x366b4c).
int ippsMax_32f(const float *vector, int count, float *result)
{
	if (vector == 0 || result == 0)
	{
		return k_signal_null_pointer;
	}
	if (count <= 0)
	{
		return k_signal_bad_count;
	}
	vector_extreme_float(vector, count, result, 1);
	return k_signal_ok;
}
