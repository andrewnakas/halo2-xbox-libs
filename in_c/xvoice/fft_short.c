// The Fourier transforms of 2, 4 and 8 real numbers, written out.
//
// The C version of src/xvoice/fft_short.asm. That file also has the transforms of 1, 2, 4 and 8 complex numbers in two arrays; they are the
// functions of fft_short_complex.c, called with vector_of_arrays:
//   fft_split_1 (0x353c08), fft_split_scaled_1 (0x353c28)                                            fft_1
//   fft_split_2 (0x353c68), fft_split_scaled_2 (0x353cc8)                                            fft_2
//   fft_split_forward_4 (0x353d38), .._inverse_4 (0x353e08), and scaled (0x353ed8, 0x353fc8)         fft_4
//   fft_split_forward_8 (0x3540b8), .._inverse_8 (0x354368), and scaled (0x354618, 0x354908)         fft_8
//
// The spectrum X of n real numbers has n/2 + 1 different complex numbers, since X[n - k] is X[k] with the sign of its imaginary part changed;
// X[0] and X[n/2] are real. Here it is packed into n floats: X[0], X[n/2], then the real and the imaginary part of X[1], X[2] and so on.
// `factor` multiplies the result; it is 1 where the assembly has none. `to` may be `from`.
#include "signal.h"

static const float k_root_half = 0.70710677f, k_root_two = 1.4142135f;

// Transforms two real numbers, the same in both directions.
// Stands for fft_real_2 (0x354bf8) and fft_real_scaled_2 (0x354c28).
void fft_real_2(const float *from, float *to, float factor)
{
	float a = from[0], b = from[1];

	to[0] = (a + b) * factor;
	to[1] = (a - b) * factor;
}

// Transforms four real numbers: X[k] is the sum of x[i] * (-j)^(i*k), so X[1] is (x[0] - x[2]) + j*(x[3] - x[1]).
// Stands for fft_real_forward_4 (0x354c68) and fft_real_forward_scaled_4 (0x354d38).
void fft_real_forward_4(const float *from, float *to, float factor)
{
	float even_sum = (from[0] + from[2]) * factor, even_difference = (from[0] - from[2]) * factor;
	float odd_sum = (from[3] + from[1]) * factor, odd_difference = (from[3] - from[1]) * factor;

	to[0] = even_sum + odd_sum;
	to[1] = even_sum - odd_sum;
	to[2] = even_difference;
	to[3] = odd_difference;
}

// Transforms back to four real numbers. X[1] counts twice, for itself and for X[3].
// Stands for fft_real_inverse_4 (0x354cc8) and fft_real_inverse_scaled_4 (0x354da8).
void fft_real_inverse_4(const float *from, float *to, float factor)
{
	float ends_sum = (from[0] + from[1]) * factor, ends_difference = (from[0] - from[1]) * factor;
	float real = (from[2] + from[2]) * factor, imaginary = (from[3] + from[3]) * factor;

	to[0] = ends_sum + real;
	to[1] = ends_difference - imaginary;
	to[2] = ends_sum - real;
	to[3] = ends_difference + imaginary;
}

// Transforms eight real numbers: those with even index and those with odd index as four each, then both together, the results 1 and 3 of the odd
// ones turned by one and by three eighths of a circle.
// Stands for fft_real_forward_8 (0x354e28) and fft_real_forward_scaled_8 (0x355058).
void fft_real_forward_8(const float *from, float *to, float factor)
{
	float sum_04 = (from[0] + from[4]) * factor, difference_04 = (from[0] - from[4]) * factor;
	float sum_26 = (from[2] + from[6]) * factor, difference_26 = (from[2] - from[6]) * factor;
	float sum_15 = (from[1] + from[5]) * factor, difference_15 = (from[1] - from[5]) * factor;
	float sum_37 = (from[3] + from[7]) * factor, difference_37 = (from[3] - from[7]) * factor;
	float even = sum_04 + sum_26, odd = sum_15 + sum_37;
	float real = (difference_15 - difference_37) * k_root_half;
	float imaginary = (difference_15 + difference_37) * -k_root_half;

	to[0] = even + odd;
	to[1] = even - odd;
	to[2] = difference_04 + real;
	to[3] = imaginary - difference_26;
	to[4] = sum_04 - sum_26;
	to[5] = sum_37 - sum_15;
	to[6] = difference_04 - real;
	to[7] = difference_26 + imaginary;
}

// Transforms back to eight real numbers. The frequencies 0, 2 and 4 give four values that repeat in the second half (`even`). The frequencies 1
// and 3 give four values whose sign changes there (`odd`). X[1], X[2] and X[3] count twice, for themselves and for X[7], X[6] and X[5]. For the
// numbers with odd index X[1] and X[3] are turned by one or three eighths of a circle, whose sine and cosine are the root of 1/2 or that with a minus;
// twice the root of 1/2 is the root of 2.
// Stands for fft_real_inverse_8 (0x354f28) and fft_real_inverse_scaled_8 (0x355188).
void fft_real_inverse_8(const float *from, float *to, float factor)
{
	float ends_sum = (from[0] + from[1]) * factor, ends_difference = (from[0] - from[1]) * factor;
	float real_2 = (from[4] + from[4]) * factor, imaginary_2 = (from[5] + from[5]) * factor;
	float real_sum = (from[2] + from[6]) * factor, real_difference = (from[2] - from[6]) * factor;
	float imaginary_sum = (from[3] + from[7]) * factor, imaginary_difference = (from[3] - from[7]) * factor;
	float even[4], odd[4];
	int i;

	even[0] = ends_sum + real_2;
	even[1] = ends_difference - imaginary_2;
	even[2] = ends_sum - real_2;
	even[3] = ends_difference + imaginary_2;
	odd[0] = real_sum + real_sum;
	odd[1] = (real_difference - imaginary_sum) * k_root_two;
	odd[2] = -(imaginary_difference + imaginary_difference);
	odd[3] = (real_difference + imaginary_sum) * -k_root_two;
	for (i = 0; i < 4; i++)
	{
		to[i] = even[i] + odd[i];
		to[i + 4] = even[i] - odd[i];
	}
}
