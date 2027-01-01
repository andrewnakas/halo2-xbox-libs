// The fast Fourier transform of 8 to 1024 complex numbers, forward and inverse. Begin with fft_radix4.
//
// The C version of src/xvoice/fft_radix4.asm, and of the passes in include/ipps_fft.inc:
//   fft_radix4 with vector_of_pairs       fft_radix4_forward (0x360710), fft_radix4_inverse (0x361e30)
//   fft_radix4_to with vector_of_pairs    fft_radix4_forward_to (0x35fba0), fft_radix4_inverse_to (0x3612c0)
// With vector_of_arrays they serve fft_radix4_split.c. The original works in a buffer if the vector is at no multiple of 16, and can leave the
// result in groups of four real and four imaginary parts for the next step of a longer transform; neither is needed here.
//
// Each radix-4 pass combines four smaller transforms into one. The four inputs collect indices with remainders 0, 1, 2 and 3 modulo 4.
// Reversing the index bits puts those groups side by side in the order 0, 2, 1, 3. This explains why the second quarter
// uses turns[1] and the third uses turns[0]. When log2(count) is odd, one pass combines just two groups.
#include "signal.h"

#define k_odd_bit_positions 0xaaaaaaaaU

// The turns by 0, 1, 2 and 3 eighths of a circle: the cosine, and the sine with a minus. As in the original (g_eighth_turns) the root of 1/2 is one
// step above the nearest float, 0.70710677, which fft_short_complex.c has.
static const s_complex k_eighth_turns[4] =
{
	{ 1.0f, 0.0f }, { 0.70710683f, -0.70710683f }, { 0.0f, -1.0f }, { -0.70710683f, -0.70710683f }
};

// Combines one bin from each quarter. The inputs have already been rotated. Store the four outputs `quarter` elements apart.
// The inverse transform exchanges the two results that involve j.
static void combine_quarters(s_vector vector, int place, int quarter, s_complex first, s_complex second, s_complex third, s_complex fourth,
	int direction)
{
	s_complex s = complex_sum(first, second), t = complex_sum(third, fourth);
	s_complex u = complex_difference(first, second), v = complex_difference(third, fourth);

	vector_set(vector, place, complex_sum(s, t));
	vector_set(vector, place + quarter, direction == _forward ? minus_j_times(u, v) : plus_j_times(u, v));
	vector_set(vector, place + 2 * quarter, complex_difference(s, t));
	vector_set(vector, place + 3 * quarter, direction == _forward ? plus_j_times(u, v) : minus_j_times(u, v));
}

// Transforms a bit-reversed vector in place and returns it in natural order. Supply a power of two from 8 through 1024.
// For each block length n from 16 or 32 onward, fft_make_pass_factors supplies three rotations per bin k.
// They cover k/n, 2k/n and 3k/n of a turn.
void fft_radix4(s_vector vector, int count, const s_complex *factors, int direction)
{
	int block, length = 4, k;

	// Blocks of 4, where nothing has to be turned.
	for (block = 0; block < count; block += 4)
	{
		combine_quarters(vector, block, 1, vector_get(vector, block), vector_get(vector, block + 1), vector_get(vector, block + 2),
			vector_get(vector, block + 3), direction);
	}

	// The mask selects odd bit positions. Lengths 8, 32, 128 and 512 need one two-way pass after the first four-way pass.
	if (count & k_odd_bit_positions)
	{
		length = 8;
		for (block = 0; block < count; block += 8)
		{
			for (k = 0; k < 4; k++)
			{
				s_complex even = vector_get(vector, block + k);
				s_complex odd = complex_turned(vector_get(vector, block + k + 4), k_eighth_turns[k], direction);

				vector_set(vector, block + k, complex_sum(even, odd));
				vector_set(vector, block + k + 4, complex_difference(even, odd));
			}
		}
	}

	// Every further pass makes the blocks four times as long.
	while (length < count)
	{
		int quarter = length;

		length *= 4;
		for (block = 0; block < count; block += length)
		{
			for (k = 0; k < quarter; k++)
			{
				const s_complex *turns = factors + 3 * k;
				int place = block + k;

				combine_quarters(vector, place, quarter, vector_get(vector, place),
					complex_turned(vector_get(vector, place + quarter), turns[1], direction),
					complex_turned(vector_get(vector, place + 2 * quarter), turns[0], direction),
					complex_turned(vector_get(vector, place + 3 * quarter), turns[2], direction), direction);
			}
		}
		factors += 3 * quarter;
	}
}

// Transforms natural-order input to natural-order output, optionally in place. fft_make_order_table stores twice each reversed index
// within a quarter. In place, swap each pair only when visiting its smaller index.
void fft_radix4_to(s_vector source, s_vector dest, int count, const s_complex *factors, const int *order, int direction)
{
	int quarter = count / 4, i;

	for (i = 0; i < count; i++)
	{
		// The two lowest bits of i are the two highest ones of its reverse.
		static const int k_quarter_of_reverse[4] = { 0, 2, 1, 3 };
		int reverse = order[i / 4] / 2 + k_quarter_of_reverse[i % 4] * quarter;

		if (dest.re != source.re)
		{
			vector_set(dest, i, vector_get(source, reverse));
		}
		else if (i < reverse)
		{
			s_complex kept = vector_get(source, i);

			vector_set(dest, i, vector_get(source, reverse));
			vector_set(dest, reverse, kept);
		}
	}
	fft_radix4(dest, count, factors, direction);
}
