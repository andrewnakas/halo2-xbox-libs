// The sum of the products of two rows of numbers, for the speech codec of src/xvoice. Its name _Stof comes from the table of
// functions, which took it for another function that has the same code; so it stands among those of the C library.
// @flags /O1
struct s_row { const float *values; int count; };

extern "C" float __cdecl x_corr_float(const float *, s_row);          // src/xvoice

// a[0] * b[0] + a[1] * b[1] + ..., as many products as `b` has values.
// @retail 0x347840
extern "C" float __cdecl _Stof(const float *a, s_row b)
{
	return x_corr_float(a, b);
}
