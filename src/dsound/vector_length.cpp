// The length of a vector. It is in a file of its own so that its callers do not see the body: the compiler would use what it learns
// from it and make other code for them than the original has.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C" double sqrt(double);

inline float length(float x, float y, float z) { return (float)sqrt(x * x + y * y + z * z); }

// Returns the square root of the sum of the squares of x, y and z.
// @retail 0x37dae0
float __stdcall vector_length(const s_vector *vector)
{
	return length(vector->x, vector->y, vector->z);
}
