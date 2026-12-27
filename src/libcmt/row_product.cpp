// The sum of the products of two rows of numbers, for the speech codec of src/xvoice. It stands here because the table of
// functions (config/functions.csv) counts it among those of the C library, under the name of another function that has the same code.
// @flags /O1
#include "layout_checks.h"
struct s_row { const float *values; int count; };
CHECK_SIZE(s_row, 0x8);

extern "C" float __cdecl float_dot_product(const float *, s_row);          // src/xvoice

// The same as float_dot_product: a[0] * b[0] + a[1] * b[1] + ..., as many products as `b` has values.
// @retail 0x347840
extern "C" float __cdecl dot_product(const float *a, s_row b)
{
	return float_dot_product(a, b);
}
