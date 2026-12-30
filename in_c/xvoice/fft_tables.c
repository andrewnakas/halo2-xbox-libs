// The tables of the Fourier transforms, and the way a transform of 2048 and more numbers is cut into smaller ones that fit the cache (nothing in
// this program has so many). The library's allocation of memory is here, too.
//
// The C version of src/xvoice/fft_tables.asm. fft_make_long_tables makes the turns of a long transform, fft_long runs one. Both look in
// g_column_orders whether the vector is halved (fft_halves) or taken as a matrix (fft_matrix).
//
// `order` is the exponent of a length, 2^order. `sine` is always the table of fft_make_sine_table for 2^sine_order parts of a circle; the
// other tables pick their numbers from it. A turn by k n-ths of a circle is the number cos(2*pi*k/n) - j*sin(2*pi*k/n).
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "signal.h"

// By the order of a long transform, from 11 on: the order of the transform of its columns, or 0 if it is halved instead.
#define k_first_long_order 11
extern const int g_column_orders[20];

#define k_largest_radix4 (1 << k_largest_radix4_order)

// ---- memory ----

#define k_memory_alignment 32

// Allocates memory for `count` elements of `size` bytes at a multiple of 32; what malloc returned stands in front of it. Returns null without
// memory, for a count below 1, or if a size_t cannot say how much it is.
// Stands for ippsMalloc_8u (0x35e6b4), size 1, and ippsMalloc_32u (0x35e6f4), size 4. In the original count * 4 can overflow its 32 bits, and then it
// allocates too little.
void *signal_allocate(int count, int size)
{
	unsigned char *block, *memory;

	if (count <= 0 || (size_t)count > (SIZE_MAX - sizeof block - k_memory_alignment) / (size_t)size)
	{
		return 0;
	}
	block = (unsigned char *)malloc((size_t)count * (size_t)size + sizeof block + k_memory_alignment);
	if (block == 0)
	{
		return 0;
	}
	memory = block + sizeof block + k_memory_alignment - 1;
	memory -= (uintptr_t)memory % k_memory_alignment;
	memcpy(memory - sizeof block, &block, sizeof block);
	return memory;
}

// Releases what signal_allocate has given; a null pointer is allowed.
// Stands for ippsFree (0x35e734).
void signal_free(void *memory)
{
	if (memory != 0)
	{
		void *block;

		memcpy(&block, (unsigned char *)memory - sizeof block, sizeof block);
		free(block);
	}
}

// ---- the tables of the order ----

// Gives the index with its lowest `bits` bits in reverse order.
static int reversed(int index, int bits)
{
	int result = 0;

	for (; bits > 0; bits--)
	{
		result = result * 2 + (index & 1);
		index >>= 1;
	}
	return result;
}

// Makes the table for swap_order and copy_order (fft_order.c): the pairs of indexes that change places, a 0, the indexes that stay, a 0. It
// covers the indexes below a quarter of the length, and an entry is four times such an index i, which is twice the index 2i of an element. For
// orders below 2 there is one entry without a value. Returns null if there is no memory.
// Stands for fft_make_swap_table (0x35cdc4), which allocates four times as much as it needs. So does fft_make_order_table.
int *fft_make_swap_table(int order)
{
	int count = order < 2 ? 0 : 1 << (order - 2);
	int *table = (int *)signal_allocate(count + 1, (int)sizeof(int));
	int pair = 0, single = count - 1, i;

	if (table == 0 || order < 2)
	{
		return table;
	}

	// The pairs go in from the front, the indexes that stay from the back, so the latter fall.
	for (i = 1; i < count; i++)
	{
		int reverse = reversed(i, order - 2);

		if (i < reverse)
		{
			table[pair++] = 4 * i;
			table[pair++] = 4 * reverse;
		}
		else if (i == reverse)
		{
			table[single--] = 4 * i;
		}
	}
	table[pair] = 0;
	table[count] = 0;
	return table;
}

// Makes the table for fft_radix4_to: for each index below a quarter of the length twice the index with its bits reversed, then a 0. For orders
// below 2 there is one entry without a value. Returns null if there is no memory.
// Stands for fft_make_order_table (0x35cec4).
int *fft_make_order_table(int order)
{
	int count = order < 2 ? 0 : 1 << (order - 2);
	int *table = (int *)signal_allocate(count + 1, (int)sizeof(int));
	int i;

	if (table == 0 || order < 2)
	{
		return table;
	}
	for (i = 0; i < count; i++)
	{
		table[i] = 2 * reversed(i, order - 2);
	}
	table[count] = 0;
	return table;
}

// ---- the sines and the turns ----

// Makes a table of sin(2*pi*k / 2^order) for a quarter of a circle, both ends included, or for the orders 0 and 1, which have no quarter, only of
// sin(0). The upper half comes from the cosine of the rest, since the result is most exact for small angles. Returns null if there is no memory.
// Stands for fft_make_sine_table (0x35cf74), which has the coprocessor calculate sine and cosine.
float *fft_make_sine_table(int order)
{
	int quarter = (1 << order) / 4, k;
	double step = 6.283185307179586 / (double)(1 << order);
	float *sine = (float *)signal_allocate(quarter + 1, (int)sizeof(float));

	if (sine == 0)
	{
		return 0;
	}
	for (k = 0; k <= quarter; k++)
	{
		sine[k] = k <= (1 << order) / 8 ? (float)sin((double)k * step) : (float)cos((double)(quarter - k) * step);
	}
	return sine;
}

// Gives the turn by `angle` parts of a circle of 2^order parts, less than the whole circle. The table of sines ends at a quarter of a circle, so
// the angle is looked up by its distance from the quarters before and after it.
static s_complex turn_by(int angle, int order, const float *sine, int sine_order)
{
	int step = 1 << (sine_order - order), quarter = (1 << order) / 4, rest = angle % quarter;
	float rising = sine[rest * step], falling = sine[(quarter - rest) * step];
	s_complex turn;

	// 0 - x, not -x: a zero of the table stays +0.
	switch (angle / quarter)
	{
	case 0:
		turn.re = falling;
		turn.im = 0.0f - rising;
		break;
	case 1:
		turn.re = 0.0f - rising;
		turn.im = 0.0f - falling;
		break;
	case 2:
		turn.re = 0.0f - falling;
		turn.im = rising;
		break;
	default:
		turn.re = rising;
		turn.im = falling;
		break;
	}
	return turn;
}

// Makes the turns for the passes of fft_radix4, the shortest pass first. The passes make blocks of 16, 64 and so on if `order` is even, and of 32,
// 128 and so on if it is odd. For a pass with blocks of n numbers and each k below n/4 the table has the turns by k, 2k and 3k n-ths of a circle.
// Orders up to 3 need none and get memory without values. Returns null if there is no memory.
// Stands for fft_make_pass_factors (0x35e1d4).
s_complex *fft_make_pass_factors(int order, const float *sine, int sine_order)
{
	int count = order <= 3 ? 1 : 1 << order, pass, k;
	s_complex *factors = (s_complex *)signal_allocate(count, (int)sizeof(s_complex)), *next = factors;

	if (factors == 0)
	{
		return 0;
	}
	for (pass = 4 + (order & 1); pass <= order; pass += 2)
	{
		for (k = 0; k < (1 << pass) / 4; k++)
		{
			*next++ = turn_by(k, pass, sine, sine_order);
			*next++ = turn_by(2 * k, pass, sine, sine_order);
			*next++ = turn_by(3 * k, pass, sine, sine_order);
		}
	}
	return factors;
}

// Makes the turns for fft_join_halves in transforms of order 11 and more, the longest first: for a length n the turns by k n-ths of a circle,
// k below n/4. Returns null if there is no memory.
// Stands for fft_make_joining_factors (0x35d034).
static s_complex *fft_make_joining_factors(int order, const float *sine, int sine_order)
{
	s_complex *factors = (s_complex *)signal_allocate((1 << order) / 2, (int)sizeof(s_complex)), *next = factors;
	int k;

	if (factors == 0)
	{
		return 0;
	}
	for (; order > k_largest_radix4_order; order--)
	{
		for (k = 0; k < (1 << order) / 4; k++)
		{
			*next++ = turn_by(k, order, sine, sine_order);
		}
	}
	return factors;
}

// Makes the turns of a long transform seen as a matrix, and of all levels below it. The matrix has 2^column_order rows, which are transformed
// first. Then the element in row r and column c, whose rows are in bit-reversed order, is turned by reversed(r) * c parts of a circle of 2^order.
// The table has these turns for four columns at a time, row by row, as fft_columns_to_rows takes them. Returns 0, or a number below 0 without
// memory; what was made by then stays in the spec.
// Stands for fft_make_matrix_factors (0x35d584).
static int fft_make_matrix_factors(s_fft_spec *spec, int order, const float *sine, int sine_order, int level)
{
	int column_order = g_column_orders[order - k_first_long_order], row_order = order - column_order;
	int row_count = 1 << column_order, row_length = 1 << row_order;
	unsigned int block_bytes = (unsigned int)(k_columns * row_count) * (unsigned int)sizeof(s_complex);
	s_complex *next;
	int first, row, column;

	// The rows: they may be a matrix themselves, or halved.
	if (row_order > k_largest_radix4_order && g_column_orders[row_order - k_first_long_order] != 0)
	{
		int result = fft_make_matrix_factors(spec, row_order, sine, sine_order, level + 1);

		if (result != k_signal_ok)
		{
			return result;
		}
	}
	else
	{
		if (row_order > k_largest_radix4_order)
		{
			spec->joining_factors = fft_make_joining_factors(row_order, sine, sine_order);
			if (spec->joining_factors == 0)
			{
				return k_signal_no_memory;
			}
			row_order = k_largest_radix4_order;
		}
		spec->pass_factors = fft_make_pass_factors(row_order, sine, sine_order);
		if (spec->pass_factors == 0)
		{
			return k_signal_no_memory;
		}
	}

	// The columns, and the turns between rows and columns.
	spec->column_factors[level] = fft_make_pass_factors(column_order, sine, sine_order);
	if (spec->column_factors[level] == 0)
	{
		return k_signal_no_memory;
	}
	next = (s_complex *)signal_allocate(1 << order, (int)sizeof(s_complex));
	spec->matrix_factors[level] = next;
	if (next == 0)
	{
		return k_signal_no_memory;
	}
	for (first = 0; first < row_length; first += k_columns)
	{
		for (row = 0; row < row_count; row++)
		{
			for (column = first; column < first + k_columns; column++)
			{
				*next++ = turn_by(reversed(row, column_order) * column, order, sine, sine_order);
			}
		}
	}
	if (block_bytes > spec->work_bytes)
	{
		spec->work_bytes = block_bytes;
	}
	return k_signal_ok;
}

// Makes the turns of a transform of order 11 and more; spec->work_bytes becomes the size of the largest buffer that four columns need. Returns 0,
// or a number below 0 without memory.
// Stands for fft_make_long_tables (0x35da74).
int fft_make_long_tables(s_fft_spec *spec, int order, const float *sine, int sine_order)
{
	if (g_column_orders[order - k_first_long_order] != 0)
	{
		return fft_make_matrix_factors(spec, order, sine, sine_order, 0);
	}
	spec->joining_factors = fft_make_joining_factors(order, sine, sine_order);
	if (spec->joining_factors == 0)
	{
		return k_signal_no_memory;
	}
	spec->pass_factors = fft_make_pass_factors(k_largest_radix4_order, sine, sine_order);
	return spec->pass_factors == 0 ? k_signal_no_memory : k_signal_ok;
}

// Allocates a table for fft_recombine.c: a factor for each k in a quarter of a circle of 2^order parts. *count gets their number, 2^order/4, and
// *first the first k: 1 above order 3, else 0. Returns null if there is no memory.
static s_real_factor *allocate_real_factors(int order, int *count, int *first)
{
	*count = (1 << order) / 4;
	*first = order > 3 ? 1 : 0;
	return (s_real_factor *)signal_allocate(order > 3 ? *count : 2, (int)sizeof(s_real_factor));
}

// Makes the factors for fft_recombine_real: p = cos(2*pi*k/n) / 2 and q = 1/2 - sin(2*pi*k/n) / 2 with n = 2^order. Returns null if there is no
// memory.
// Stands for fft_make_real_factors (0x35e764). Only orders above 3 are asked for.
s_real_factor *fft_make_real_factors(int order, const float *sine)
{
	int quarter, first, i;
	s_real_factor *factors = allocate_real_factors(order, &quarter, &first);

	if (factors == 0)
	{
		return 0;
	}
	for (i = 0; i < quarter; i++)
	{
		factors[i].p = sine[quarter - first - i] * 0.5f;
		factors[i].q = sine[first + i] * -0.5f + 0.5f;
	}
	return factors;
}

// Makes the factors for fft_recombine_real_to: p = cos(2*pi*k/n) and q = -sin(2*pi*k/n). Returns null if there is no memory.
// Stands for fft_make_spectrum_factors (0x35e994). Only orders above 3 are asked for.
s_real_factor *fft_make_spectrum_factors(int order, const float *sine)
{
	int quarter, first, i;
	s_real_factor *factors = allocate_real_factors(order, &quarter, &first);

	if (factors == 0)
	{
		return 0;
	}
	for (i = 0; i < quarter; i++)
	{
		factors[i].p = sine[quarter - first - i];
		factors[i].q = 0.0f - sine[first + i];
	}
	return factors;
}

// ---- long transforms ----

// Multiplies `count` numbers by the factor of the spec, if it has one for this direction.
void fft_scale(const s_fft_spec *spec, s_complex *vector, int count, int direction)
{
	if (direction == _forward ? spec->scale_forward : spec->scale_inverse)
	{
		scale_floats(spec->factor, &vector->re, 2 * count);
	}
}

// Transforms `count` numbers, 2048 or more: first both halves, by itself down to 1024 numbers, then it joins them. factors: from
// fft_make_joining_factors, those for this length first.
// Stands for fft_forward_halves (0x35d264) and fft_inverse_halves (0x35d3a4), and with spec->joining_factors for fft_forward_by_halves (0x35d4e4)
// and fft_inverse_by_halves (0x35d534).
void fft_halves(const s_fft_spec *spec, s_complex *vector, int count, const s_complex *factors, int direction)
{
	int half = count / 2, i;

	for (i = 0; i < count; i += half)
	{
		if (half == k_largest_radix4)
		{
			fft_radix4(vector_of_pairs(vector + i), half, spec->pass_factors, direction);
			fft_scale(spec, vector + i, half, direction);
		}
		else
		{
			fft_halves(spec, vector + i, half, factors + count / 4, direction);
		}
	}
	fft_join_halves(vector_of_pairs(vector), count, factors, direction);
}

// Transforms 2^order numbers as a matrix: first its rows, one after the other, then its columns, four at a time in `buffer`, which holds four
// columns. level: 0 for the whole vector, 1 for its rows if they are a matrix too, and so on.
// Stands for fft_forward_matrix (0x35db14) and fft_inverse_matrix (0x35de74).
void fft_matrix(const s_fft_spec *spec, s_complex *vector, int order, int level, s_complex *buffer, int direction)
{
	int column_order = g_column_orders[order - k_first_long_order], row_order = order - column_order;
	int row_count = 1 << column_order, row_length = 1 << row_order;
	const s_complex *factors = spec->matrix_factors[level];
	int row, column, i;

	for (row = 0; row < row_count; row++)
	{
		s_complex *numbers = vector + row * row_length;

		if (row_order <= k_largest_radix4_order)
		{
			fft_radix4(vector_of_pairs(numbers), row_length, spec->pass_factors, direction);
			fft_scale(spec, numbers, row_length, direction);
		}
		else if (g_column_orders[row_order - k_first_long_order] == 0)
		{
			fft_halves(spec, numbers, row_length, spec->joining_factors, direction);
		}
		else
		{
			fft_matrix(spec, numbers, row_order, level + 1, buffer, direction);
		}
	}
	for (column = 0; column < row_length; column += k_columns)
	{
		fft_columns_to_rows(vector_of_pairs(vector + column), buffer, factors, direction, row_length, row_count);
		for (i = 0; i < k_columns; i++)
		{
			fft_radix4(vector_of_pairs(buffer + i * row_count), row_count, spec->column_factors[level], direction);
		}
		fft_rows_to_columns(vector_of_pairs(vector + column), buffer, row_length, row_count);
		factors += k_columns * row_count;
	}
}

// Transforms 2^order numbers in place, order 11 or more, times the factor if the spec has one for this direction. They are in bit-reversed order at
// the beginning, the result is in natural order. buffer: spec->work_bytes, needed only for a matrix.
// Stands for fft_forward_long (0x35de04) and fft_inverse_long (0x35e164).
void fft_long(const s_fft_spec *spec, s_complex *vector, int order, s_complex *buffer, int direction)
{
	if (g_column_orders[order - k_first_long_order] == 0)
	{
		fft_halves(spec, vector, 1 << order, spec->joining_factors, direction);
	}
	else
	{
		fft_matrix(spec, vector, order, 0, buffer, direction);
	}
}
