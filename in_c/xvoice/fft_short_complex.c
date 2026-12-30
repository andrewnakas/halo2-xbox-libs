// The Fourier transforms of 1, 2, 4 and 8 complex numbers, written out, and ippsCopy_16sc, which copies any vector. Begin with fft_4.
//
// The C version of src/xvoice/fft_short_complex.asm, and of ippsCopy_16sc in vector_entries.asm. `factor` multiplies the result; it is 1 where the assembly has none. s_vector stands for
// both ways a vector lies in memory, so that the functions serve fft_short.c too. `to` may be `from`: everything is read before the first
// element is written.
#include "signal.h"

// The root of 1/2, which is the cosine and the sine of an eighth of a circle.
static const float k_root_half = 0.70710677f;

// The transform of one number is the number itself.
// Stands for fft_complex_1 (0x352b78) and fft_complex_scaled_1 (0x352b98).
void fft_1(s_vector from, s_vector to, float factor)
{
	vector_set(to, 0, complex_scaled(vector_get(from, 0), factor));
}

// Transforms two numbers: their sum and their difference, the same in both directions.
// Stands for fft_complex_2 (0x352bc8) and fft_complex_scaled_2 (0x352c18).
void fft_2(s_vector from, s_vector to, float factor)
{
	s_complex a = vector_get(from, 0), b = vector_get(from, 1);

	vector_set(to, 0, complex_scaled(complex_sum(a, b), factor));
	vector_set(to, 1, complex_scaled(complex_difference(a, b), factor));
}

// Transforms the four numbers a, b, c, d. With s = a + c, t = b + d, u = a - c and v = b - d the results are s + t, u - j*v, s - t and
// u + j*v; the inverse transform exchanges the second and the fourth. The factor goes on s, t, u and v.
static void transform_4(s_complex a, s_complex b, s_complex c, s_complex d, float factor, int direction, s_complex result[4])
{
	s_complex s = complex_scaled(complex_sum(a, c), factor), t = complex_scaled(complex_sum(b, d), factor);
	s_complex u = complex_scaled(complex_difference(a, c), factor), v = complex_scaled(complex_difference(b, d), factor);

	result[0] = complex_sum(s, t);
	result[1] = direction == _forward ? minus_j_times(u, v) : plus_j_times(u, v);
	result[2] = complex_difference(s, t);
	result[3] = direction == _forward ? plus_j_times(u, v) : minus_j_times(u, v);
}

// Transforms four numbers.
// Stands for fft_complex_forward_4 (0x352c88), fft_complex_inverse_4 (0x352d48), fft_complex_forward_scaled_4 (0x352e08) and
// fft_complex_inverse_scaled_4 (0x352ef8).
void fft_4(s_vector from, s_vector to, float factor, int direction)
{
	s_complex result[4];
	int k;

	transform_4(vector_get(from, 0), vector_get(from, 1), vector_get(from, 2), vector_get(from, 3), factor, direction, result);
	for (k = 0; k < 4; k++)
	{
		vector_set(to, k, result[k]);
	}
}

// Transforms eight numbers: first those with even and those with odd index, four each. Then result k of the odd ones is turned by k eighths of a
// circle, clockwise forward and the other way for the inverse. Its sum with result k of the even ones is element k, the difference
// element k + 4. The factor goes on the first sums and differences of the two transforms of four.
// Stands for fft_complex_forward_8 (0x352fe8), fft_complex_inverse_8 (0x3532c8), fft_complex_forward_scaled_8 (0x3535a8) and
// fft_complex_inverse_scaled_8 (0x3538d8).
void fft_8(s_vector from, s_vector to, float factor, int direction)
{
	s_complex even[4], odd[4], turned;

	transform_4(vector_get(from, 0), vector_get(from, 2), vector_get(from, 4), vector_get(from, 6), factor, direction, even);
	transform_4(vector_get(from, 1), vector_get(from, 3), vector_get(from, 5), vector_get(from, 7), factor, direction, odd);

	vector_set(to, 0, complex_sum(even[0], odd[0]));
	vector_set(to, 4, complex_difference(even[0], odd[0]));

	// Turned by one eighth: a - j*a, times the root of 1/2.
	turned = direction == _forward ? minus_j_times(odd[1], odd[1]) : plus_j_times(odd[1], odd[1]);
	turned = complex_scaled(turned, k_root_half);
	vector_set(to, 1, complex_sum(even[1], turned));
	vector_set(to, 5, complex_difference(even[1], turned));

	// By two eighths: -j*a.
	vector_set(to, 2, direction == _forward ? minus_j_times(even[2], odd[2]) : plus_j_times(even[2], odd[2]));
	vector_set(to, 6, direction == _forward ? plus_j_times(even[2], odd[2]) : minus_j_times(even[2], odd[2]));

	// By three eighths: a + j*a, times minus the root of 1/2.
	turned = direction == _forward ? plus_j_times(odd[3], odd[3]) : minus_j_times(odd[3], odd[3]);
	turned = complex_scaled(turned, -k_root_half);
	vector_set(to, 3, complex_sum(even[3], turned));
	vector_set(to, 7, complex_difference(even[3], turned));
}

// Copies `count` complex numbers with 16-bit parts, 4 bytes each; the chat codec copies floats with it. The areas must not overlap. Returns 0, or
// a number below 0 for a null pointer or a count below 1.
// Stands for ippsCopy_16sc (0x352998). That one takes one of three ways to copy, by the length, which differ in what they do with the cache:
// up to 2047 numbers copy_bytes, up to 4095 stream_copy_bytes, and copy_bytes_by_page (0x352a38) above, which is why the latter has no C version
// of its own.
int ippsCopy_16sc(const void *source, void *dest, int count)
{
	if (source == 0 || dest == 0)
	{
		return k_signal_null_pointer;
	}
	if (count <= 0)
	{
		return k_signal_bad_count;
	}
	copy_bytes(source, dest, count * 4);
	return k_signal_ok;
}
