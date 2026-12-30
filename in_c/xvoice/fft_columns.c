// The parts of the Fourier transform of a long vector, one of more than 1024 numbers. fft_tables.c calls them.
//
// The C version of src/xvoice/fft_columns.asm. s_vector stands for both ways a vector lies in memory:
//   fft_columns_to_rows    fft_columns_to_rows (0x36a180), fft_split_columns_to_rows (0x36a700)
//   fft_rows_to_columns    fft_rows_to_columns (0x36acf0), fft_split_rows_to_columns (0x36aea0)
//   fft_join_halves        fft_forward_join_halves (0x36af90), fft_inverse_join_halves (0x36b3d0),
//                          fft_split_forward_join_halves (0x36b810), fft_split_inverse_join_halves (0x36ba60)
//
// There are two ways. A long vector is seen as a matrix with `count` rows of `stride` elements: after the transforms of its rows,
// fft_columns_to_rows cuts out four columns at a time and turns their elements, each by an angle of its own; the caller transforms them, and
// fft_rows_to_columns puts them back. Four at a time because the cache reads 32 bytes at once, which are four elements side by side. Or each half
// of the vector is transformed, and fft_join_halves makes the whole from them.
#include "signal.h"

// Cuts the first four columns out of the matrix, turns their elements and writes them to `dest` as four rows, one after the other, `count`
// elements each. factors: from fft_make_matrix_factors, for each row of the matrix the turns of the four elements.
void fft_columns_to_rows(s_vector source, s_complex *dest, const s_complex *factors, int direction, int stride, int count)
{
	int row, column;

	for (row = 0; row < count; row++)
	{
		for (column = 0; column < k_columns; column++)
		{
			dest[column * count + row] = complex_turned(vector_get(source, row * stride + column), factors[row * k_columns + column],
				direction);
		}
	}
}

// Puts four rows of `count` elements back as the first four columns of the matrix.
void fft_rows_to_columns(s_vector dest, const s_complex *source, int stride, int count)
{
	int row, column;

	for (row = 0; row < count; row++)
	{
		for (column = 0; column < k_columns; column++)
		{
			vector_set(dest, row * stride + column, source[column * count + row]);
		}
	}
}

// Makes the transform of `count` numbers from those of its two halves, the first of the numbers with even index, the second of those with odd
// index: element k of the second is turned by k count-ths of a circle, then its sum with element k of the first is element k, the difference
// element k + count/2. factors: the turns up to a quarter of a circle (fft_make_joining_factors); beyond that they are turned by a quarter
// once more, that is multiplied by -j.
void fft_join_halves(s_vector vector, int count, const s_complex *factors, int direction)
{
	int half = count / 2, quarter = count / 4, k;

	for (k = 0; k < half; k++)
	{
		s_complex even = vector_get(vector, k), odd = vector_get(vector, k + half), turn = factors[k % quarter];

		if (k >= quarter)
		{
			s_complex further = { turn.im, -turn.re };

			turn = further;
		}
		odd = complex_turned(odd, turn, direction);
		vector_set(vector, k, complex_sum(even, odd));
		vector_set(vector, k + half, complex_difference(even, odd));
	}
}
