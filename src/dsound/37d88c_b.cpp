// The sound library: the length of a vector (from another source file than its callers).
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"
extern "C" double sqrt(double);

inline float length(float x, float y, float z) { return (float)sqrt(x * x + y * y + z * z); }

float __stdcall function_37dae0(const s_vector *vector)
{
	return length(vector->x, vector->y, vector->z);
}
