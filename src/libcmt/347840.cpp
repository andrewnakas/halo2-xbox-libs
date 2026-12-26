// The listing calls this function _Stof, after a library function with the same code; its callers, the speech codec,
// use it for the sum of the products of two rows of numbers.
// @flags /O1
struct s_row { const float *values; int count; };

extern "C" float __cdecl x_corr_float(const float *, s_row);

extern "C" float __cdecl _Stof(const float *a, s_row b)
{
	return x_corr_float(a, b);
}
