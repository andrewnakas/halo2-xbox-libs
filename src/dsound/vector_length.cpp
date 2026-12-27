// The length of a vector. A file of its own: its callers do not see this function.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C" double sqrt(double);

inline float length(float x, float y, float z) { return (float)sqrt(x * x + y * y + z * z); }

// Returns the length of a vector.
// @retail 0x37dae0
float __stdcall vector_length(const s_vector *vector)
{
	return length(vector->x, vector->y, vector->z);
}
