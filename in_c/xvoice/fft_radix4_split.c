// The fast Fourier transform of 8 to 1024 complex numbers whose real and imaginary parts lie in two arrays.
//
// The C version of src/xvoice/fft_radix4_split.asm. The algorithm is that of fft_radix4.c, which reads and writes a vector of either kind;
// `factors` and `order` are the same tables.
#include "signal.h"

// Transforms a vector in bit-reversed order in place; the result is in natural order.
// Stands for fft_split_radix4_forward (0x363450) and fft_split_radix4_inverse (0x364ae0).
void fft_split_radix4(float *re, float *im, int count, const s_complex *factors, int direction)
{
	fft_radix4(vector_of_arrays(re, im), count, factors, direction);
}

// Transforms a vector in natural order; the result is in natural order, too. The destination may be the source.
// Stands for fft_split_radix4_forward_to (0x3629e0) and fft_split_radix4_inverse_to (0x364070).
void fft_split_radix4_to(const float *re, const float *im, float *dest_re, float *dest_im, int count, const s_complex *factors, const int *order,
	int direction)
{
	fft_radix4_to(vector_of_arrays(re, im), vector_of_arrays(dest_re, dest_im), count, factors, order, direction);
}
