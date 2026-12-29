// The sum of the products of two rows of numbers, for the speech codec of src/xvoice. It stands here because the table of
// functions (config/functions.csv) counts it among those of the C library, under the name of another function that has the same code.
// @flags /O1

extern "C" float __cdecl float_dot_product(const float *a, const float *b, short count);          // src/xvoice/speech_vectors.c

// Returns a[0] * b[0] + a[1] * b[1] + ..., `count` products. The same as float_dot_product, which it calls.
// @retail 0x347840
extern "C" float __cdecl dot_product(const float *a, const float *b, short count)
{
	float sum = float_dot_product(a, b, count);         // a variable only so it matches: a plain `return` becomes a jump
	return sum;
}
