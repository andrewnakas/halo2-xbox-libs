// Two products of vectors for the Fourier transform.
//
// The C version of src/xvoice/fft_multiply.asm.
#include "signal.h"

// Multiplies `count` numbers by a factor, in place.
// Stands for scale_floats (0x365700), which goes from the end to the beginning.
void scale_floats(float factor, float *vector, int count)
{
	int i;

	for (i = 0; i < count; i++)
	{
		vector[i] *= factor;
	}
}

// Multiplies two vectors of complex numbers element by element: (x + j*y) * (u + j*v) is x*u - y*v + j*(x*v + y*u). `dest` may be `a` or `b`.
// Stands for multiply_complex (0x365790), which nothing calls.
void multiply_complex(const s_complex *a, const s_complex *b, s_complex *dest, int count)
{
	int i;

	for (i = 0; i < count; i++)
	{
		s_complex product;

		product.re = a[i].re * b[i].re - a[i].im * b[i].im;
		product.im = a[i].re * b[i].im + a[i].im * b[i].re;
		dest[i] = product;
	}
}
