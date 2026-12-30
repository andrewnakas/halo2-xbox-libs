// The fast Fourier transform of 8 to 1024 complex numbers, forward and inverse. Begin with fft_radix4.
//
// The C version of src/xvoice/fft_radix4.asm, and of the passes in include/ipps_fft.inc:
//   fft_radix4 with vector_of_pairs       fft_radix4_forward (0x360710), fft_radix4_inverse (0x361e30)
//   fft_radix4_to with vector_of_pairs    fft_radix4_forward_to (0x35fba0), fft_radix4_inverse_to (0x3612c0)
// With vector_of_arrays they serve fft_radix4_split.c. The original works in a buffer if the vector is at no multiple of 16, and can leave the
// result in groups of four real and four imaginary parts for the next step of a longer transform; neither is needed here.
//
// How it works. The transform of n numbers can be put together from those of its four quarters, if quarter q holds the numbers whose index
// has the remainder q when it is divided by 4. That is true of each quarter again, down to single numbers; the order of the numbers in which
// all quarters lie side by side is the one with the bits of the indexes reversed. So the vector starts in that order, and each pass makes
// blocks of n numbers from blocks of n/4: element k of each quarter is turned by the angle that its place in the original order asks for,
// then four sums and differences give the elements k, k + n/4, k + n/2 and k + 3n/4 of the block. (Bit-reversed the quarters come as 0, 2, 1,
// 3, so it is the third that has remainder 1.) A length that is no power of 4 has one pass with halves in between, for blocks of 8.
#include "signal.h"

// The turns by 0, 1, 2 and 3 eighths of a circle: the cosine, and the sine with a minus. As in the original (g_eighth_turns) the root of 1/2 is one
// step above the nearest float, 0.70710677, which fft_short_complex.c has.
static const s_complex k_eighth_turns[4] =
{
	{ 1.0f, 0.0f }, { 0.70710683f, -0.70710683f }, { 0.0f, -1.0f }, { -0.70710683f, -0.70710683f }
};

// Puts four elements together, one from each quarter of a block, which are turned already. With s = first + second, t = third + fourth,
// u = first - second and v = third - fourth the results are s + t, u - j*v, s - t and u + j*v; the inverse transform exchanges the second and
// the fourth. They go to `place` and to the same place in the three quarters behind it; `quarter` is the length of one.
static void put_together(s_vector vector, int place, int quarter, s_complex first, s_complex second, s_complex third, s_complex fourth,
	int direction)
{
	s_complex s = complex_sum(first, second), t = complex_sum(third, fourth);
	s_complex u = complex_difference(first, second), v = complex_difference(third, fourth);

	vector_set(vector, place, complex_sum(s, t));
	vector_set(vector, place + quarter, direction == _forward ? minus_j_times(u, v) : plus_j_times(u, v));
	vector_set(vector, place + 2 * quarter, complex_difference(s, t));
	vector_set(vector, place + 3 * quarter, direction == _forward ? plus_j_times(u, v) : minus_j_times(u, v));
}

// Transforms `count` numbers in place. They are in bit-reversed order at the beginning, the result is in natural order. count is a power of two;
// nothing checks it. The original is made for 8 to 1024 numbers, and leaves a longer transform unfinished.
// factors: from fft_make_pass_factors. For each pass from blocks of 16 (or 32) on, and in it for each k below a quarter of the block's length
// n, it has the turns by k, 2k and 3k n-ths of a circle, for the third, the second and the fourth quarter.
void fft_radix4(s_vector vector, int count, const s_complex *factors, int direction)
{
	int block, length = 4, k;

	// Blocks of 4, where nothing has to be turned.
	for (block = 0; block < count; block += 4)
	{
		put_together(vector, block, 1, vector_get(vector, block), vector_get(vector, block + 1), vector_get(vector, block + 2),
			vector_get(vector, block + 3), direction);
	}

	// For 8, 32, 128 or 512 numbers: blocks of 8 from two halves. These lengths have an odd power of two, a bit at an odd place.
	if (count & 0xaaaaaaaa)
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

				put_together(vector, place, quarter, vector_get(vector, place),
					complex_turned(vector_get(vector, place + quarter), turns[1], direction),
					complex_turned(vector_get(vector, place + 2 * quarter), turns[0], direction),
					complex_turned(vector_get(vector, place + 3 * quarter), turns[2], direction), direction);
			}
		}
		factors += 3 * quarter;
	}
}

// Transforms `count` numbers in natural order; the result is in natural order, too. `dest` may be the source.
// order: from fft_make_order_table, for each index below count/4 twice the index with its bits reversed.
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
