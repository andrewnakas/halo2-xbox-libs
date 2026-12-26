// The listing calls this function _Stof, after a library function with the same code; its callers, the speech codec,
// use it for the sum of the products of two rows of numbers.
// @flags /O1
extern "C" float __cdecl x_corr_float(const float *, const float *, int count);

extern "C" double __cdecl _Stof(const float *a, const float *b, int count)
{
	return x_corr_float(a, b, count);
}
