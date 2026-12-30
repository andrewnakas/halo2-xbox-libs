// The step between the Fourier transform of n real numbers and the complex transform of half that length.
//
// The C version of src/xvoice/fft_recombine.asm.
//
// n real numbers x are taken as m = n/2 complex ones, z[i] = x[2i] + j*x[2i + 1], and transformed. Let Z be the result, conj(b) the number b
// with the sign of its imaginary part changed, and w = exp(-2*pi*j/n). Then (Z[k] + conj(Z[m - k])) / 2 is the transform of the numbers with even
// index and (Z[k] - conj(Z[m - k])) / 2j that of those with odd index, and the spectrum is
//   X[k] = (Z[k] + conj(Z[m - k])) / 2 + w^k * (Z[k] - conj(Z[m - k])) / 2j
// The elements k and m - k are always made from each other. The caller makes element 0, where the two real numbers X[0] and X[n/2] come from
// (fft_real.c). count is m, a power of two; nothing checks it.
#include "signal.h"

// Gives the factors of element k. The table for more than 4 elements begins at k = 1, that for up to 4 at k = 0 (fft_make_real_factors).
static s_real_factor factor_of(const s_real_factor *factors, int count, int k)
{
	return factors[count > 4 ? k - 1 : k];
}

// Makes the spectrum of real numbers from their complex transform of half the length, in place; direction is forward for that.
// With a = Z[k], b = Z[m - k], d = a - conj(b) and the factors p = cos(2*pi*k/n) / 2 and q = 1/2 - sin(2*pi*k/n) / 2 the formula above becomes
//   X[k] = conj(b) + (q - j*p) * d,  X[m - k] = conj(a - (q - j*p) * d),  X[m/2] = conj(Z[m/2])
// In the other direction the two are a - (q + j*p) * d and conj(conj(b) + (q + j*p) * d), and the middle one stays; nothing calls that.
// factors: from fft_make_real_factors. Fewer than 2 elements stay as they are.
// Stands for fft_recombine_real (0x3659b0). For 4 elements that one calculates with 53 bits on the coprocessor, here it is a float's 24 bits
// as for all others, so the last bits differ. No transform here has 4.
void fft_recombine_real(s_complex *vector, int count, int direction, const s_real_factor *factors)
{
	int k;

	if (count <= 1)
	{
		return;
	}
	for (k = 1; k < count / 2; k++)
	{
		s_complex a = vector[k], b = vector[count - k], product;
		s_real_factor factor = factor_of(factors, count, k);
		float re = a.re - b.re, im = b.im + a.im;    // d

		if (direction == _forward)
		{
			product.re = factor.p * im + factor.q * re;
			product.im = factor.q * im - factor.p * re;
			vector[k].re = b.re + product.re;
			vector[k].im = product.im - b.im;
			vector[count - k].re = a.re - product.re;
			vector[count - k].im = product.im - a.im;
		}
		else
		{
			product.re = factor.p * im - factor.q * re;    // with the opposite sign
			product.im = factor.q * im + factor.p * re;
			vector[k].re = a.re + product.re;
			vector[k].im = a.im - product.im;
			vector[count - k].re = b.re - product.re;
			vector[count - k].im = b.im - product.im;
		}
	}
	if (direction == _forward)
	{
		vector[count / 2].im = -vector[count / 2].im;
	}
}

// Makes 2 * Z, twice the transform of the pairs z, from the spectrum of real numbers: the complex inverse transform of it gives the numbers back, n
// times as large. direction is inverse for that. `dest` may be the source.
// With a = X[k], b = X[m - k], d = a - conj(b) and the factors p = cos(2*pi*k/n) and q = -sin(2*pi*k/n) it is
//   2*Z[k] = a + conj(b) + j*(p - j*q) * d,  2*Z[m - k] = conj(a + conj(b) - j*(p - j*q) * d),  2*Z[m/2] = 2 * conj(X[m/2])
// In the other direction q has the opposite sign and the middle one is not conjugated; nothing calls that.
// factors: from fft_make_spectrum_factors. Fewer than 2 elements write nothing.
// Stands for fft_recombine_real_to (0x365c20), with the same difference for 4 elements.
void fft_recombine_real_to(const s_complex *source, s_complex *dest, int count, int direction, const s_real_factor *factors)
{
	s_complex middle;
	int k;

	if (count <= 1)
	{
		return;
	}
	middle = source[count / 2];
	dest[count / 2].re = middle.re * 2.0f;
	dest[count / 2].im = middle.im * (direction == _forward ? 2.0f : -2.0f);
	for (k = 1; k < count / 2; k++)
	{
		s_complex a = source[k], b = source[count - k];
		s_real_factor factor = factor_of(factors, count, k);
		float re = a.re - b.re, im = a.im + b.im;                // d
		float sum_re = a.re + b.re, sum_im = a.im - b.im;        // a + conj(b)

		if (direction == _forward)
		{
			float product_re = factor.q * re + factor.p * im;    // with the opposite sign
			float product_im = factor.p * re - factor.q * im;

			dest[k].re = sum_re - product_re;
			dest[k].im = sum_im + product_im;
			dest[count - k].re = sum_re + product_re;
			dest[count - k].im = product_im - sum_im;
		}
		else
		{
			float product_re = factor.q * re - factor.p * im;
			float product_im = factor.q * im + factor.p * re;

			dest[k].re = sum_re + product_re;
			dest[k].im = sum_im + product_im;
			dest[count - k].re = sum_re - product_re;
			dest[count - k].im = product_im - sum_im;
		}
	}
}
