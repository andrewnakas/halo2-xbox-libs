// The parts of the Fourier transform of a long vector, one of more than 1024 numbers. fft_tables.c calls them.
//
// The C version of src/xvoice/fft_columns.asm. s_vector stands for both ways a vector lies in memory:
//   fft_columns_to_rows    fft_columns_to_rows (0x36a180), fft_split_columns_to_rows (0x36a700)
//   fft_rows_to_columns    fft_rows_to_columns (0x36acf0), fft_split_rows_to_columns (0x36aea0)
//   fft_join_halves        fft_forward_join_halves (0x36af90), fft_inverse_join_halves (0x36b3d0),
//                          fft_split_forward_join_halves (0x36b810), fft_split_inverse_join_halves (0x36ba60)
//
// For a matrix, transform the rows first. Move four columns to adjacent rows of a work buffer, rotating each value on the way.
// Transform those rows and copy them back as columns. For a split into halves, fft_join_halves combines the two transforms.
#include "signal.h"

// Rotates four adjacent columns and writes each as a row of `count` complex numbers.
// `stride` is the distance in complex numbers between source rows. The factors run across each row, four per row.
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

// Puts four rows of `count` elements back as four adjacent columns starting at dest.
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

// Combines the transforms of the even and odd inputs. Rotate odd bin k by k/count turns, clockwise for the forward transform.
// The sum goes to k and the difference to k + count/2. fft_make_joining_factors stores just the first quarter turn.
// Multiply by -j to extend the table into the next quadrant before applying the direction.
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
