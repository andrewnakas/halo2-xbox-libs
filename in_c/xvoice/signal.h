// What the C versions of the signal functions share: complex numbers, the ways a vector lies in memory, the description of a transform,
// and the functions that call each other across files. docs/IN_C.md says what these files are.
//
// Words. j is the imaginary unit. exp(j*a) stands for cos(a) + j*sin(a), a complex number of magnitude 1: to multiply by it turns a number
// about 0 by the angle a, so such numbers are called turns here (in textbooks: twiddle factors). A transform is a Fourier transform: of the
// numbers x[0] to x[n - 1] it makes the n sums over i of x[i] * w^(i*k), k = 0 to n - 1, where w = exp(-2*pi*j/n), the turn by one n-th of a
// circle. This is the forward one; the inverse one has exp(+2*pi*j/n). It turns samples of a sound into the strengths of its frequencies, and
// back. Nothing divides by n unless a function says so, so there and back multiplies by n.
//
// The chat codec (src/xvoice/chat_fft.c) transforms 64 to 512 real numbers. The library can do more, up to 2^30, but nothing in this program
// asks for it.
//
// The assembly keeps many vectors in groups, four real parts and then their four imaginary parts, because its registers hold four numbers.
// Here the two parts of a number are side by side, in the tables too, or in two arrays (s_vector).
#ifndef IN_C_XVOICE_SIGNAL_H
#define IN_C_XVOICE_SIGNAL_H

typedef struct s_complex
{
	float re, im;
} s_complex;

// Which way a transform goes.
enum e_direction
{
	_inverse = -1,
	_forward = 1
};

// A vector of complex numbers that may lie in memory in two ways: as pairs, or with the real and the imaginary parts in two arrays. Element k
// is re[k * step] and im[k * step]. The two functions below take constant memory, too: such a vector is only for reading.
typedef struct s_vector
{
	float *re, *im;
	int step;
} s_vector;

static inline s_vector vector_of_pairs(const s_complex *pairs)
{
	s_vector vector = { (float *)pairs, (float *)pairs + 1, 2 };

	return vector;
}

static inline s_vector vector_of_arrays(const float *re, const float *im)
{
	s_vector vector = { (float *)re, (float *)im, 1 };

	return vector;
}

static inline s_complex vector_get(s_vector vector, int k)
{
	s_complex value = { vector.re[k * vector.step], vector.im[k * vector.step] };

	return value;
}

static inline void vector_set(s_vector vector, int k, s_complex value)
{
	vector.re[k * vector.step] = value.re;
	vector.im[k * vector.step] = value.im;
}

static inline s_complex complex_sum(s_complex a, s_complex b)
{
	s_complex result = { a.re + b.re, a.im + b.im };

	return result;
}

static inline s_complex complex_difference(s_complex a, s_complex b)
{
	s_complex result = { a.re - b.re, a.im - b.im };

	return result;
}

static inline s_complex complex_scaled(s_complex a, float factor)
{
	s_complex result = { a.re * factor, a.im * factor };

	return result;
}

// a - j*b.
static inline s_complex minus_j_times(s_complex a, s_complex b)
{
	s_complex result = { a.re + b.im, a.im - b.re };

	return result;
}

// a + j*b.
static inline s_complex plus_j_times(s_complex a, s_complex b)
{
	s_complex result = { a.re - b.im, a.im + b.re };

	return result;
}

// a times a turn of the forward transform. The inverse transform turns the other way, by the same number with the sign of its imaginary part
// changed.
static inline s_complex complex_turned(s_complex a, s_complex turn, int direction)
{
	s_complex result;

	if (direction == _forward)
	{
		result.re = a.re * turn.re - a.im * turn.im;
		result.im = a.im * turn.re + a.re * turn.im;
	}
	else
	{
		result.re = a.re * turn.re + a.im * turn.im;
		result.im = a.im * turn.re - a.re * turn.im;
	}
	return result;
}

// The factor that joins the elements k and n/2 - k of a transform of n real numbers (fft_recombine.c).
typedef struct s_real_factor
{
	float p, q;
} s_real_factor;

#define k_largest_radix4_order 10       // fft_radix4.c takes up to 1024 numbers
#define k_columns 4                     // fft_columns.c cuts so many columns out of a matrix at a time

// The description of a transform of n = 2^order real numbers. Up to n = 8 there are no tables.
#define k_fft_levels 3
typedef struct s_fft_spec
{
	int kind;                       // k_fft_real_numbers, 0 after it was released
	int order;
	int scale_forward;              // 1 if the result of the forward transform is multiplied by `factor`
	int scale_inverse;              // the same for the inverse one
	float factor;                   // 1/n, or 1 over the root of n; 0 if neither direction multiplies by it
	int hint;                       // from the caller, not used
	unsigned int work_bytes;        // how much work space a transform needs
	int *element_order;             // the bit-reversed order of n/2 elements (fft_make_order_table up to n = 1024, fft_make_swap_table above)
	s_complex *pass_factors;        // turns for the passes of transforms of up to 1024 elements
	s_complex *joining_factors;     // turns for the joining of halves, above that
	s_real_factor *real_factors;    // for the step from n/2 complex numbers to the spectrum of n real ones
	s_real_factor *spectrum_factors;    // for the step back
	s_complex *column_factors[k_fft_levels];    // for a transform as a matrix, by level: turns for the transforms of its columns
	s_complex *matrix_factors[k_fft_levels];    // and those between its rows and its columns
} s_fft_spec;

#define k_fft_real_numbers 6

// What the functions with public names return.
#define k_signal_ok 0
#define k_signal_bad_count (-6)
#define k_signal_null_pointer (-8)
#define k_signal_no_memory (-9)
#define k_signal_bad_order (-15)
#define k_signal_bad_flag (-16)
#define k_signal_bad_spec (-17)

// fft_short_complex.c
void fft_1(s_vector from, s_vector to, float factor);
void fft_2(s_vector from, s_vector to, float factor);
void fft_4(s_vector from, s_vector to, float factor, int direction);
void fft_8(s_vector from, s_vector to, float factor, int direction);

// fft_short.c
void fft_real_2(const float *from, float *to, float factor);
void fft_real_forward_4(const float *from, float *to, float factor);
void fft_real_inverse_4(const float *from, float *to, float factor);
void fft_real_forward_8(const float *from, float *to, float factor);
void fft_real_inverse_8(const float *from, float *to, float factor);

// fft_order.c
void swap_order(void *vector, int count, unsigned int size, const int *table);

// fft_radix4.c
void fft_radix4(s_vector vector, int count, const s_complex *factors, int direction);
void fft_radix4_to(s_vector source, s_vector dest, int count, const s_complex *factors, const int *order, int direction);

// fft_columns.c
void fft_columns_to_rows(s_vector source, s_complex *dest, const s_complex *factors, int direction, int stride, int count);
void fft_rows_to_columns(s_vector dest, const s_complex *source, int stride, int count);
void fft_join_halves(s_vector vector, int count, const s_complex *factors, int direction);

// fft_multiply.c
void scale_floats(float factor, float *vector, int count);

// fft_recombine.c
void fft_recombine_real(s_complex *vector, int count, int direction, const s_real_factor *factors);
void fft_recombine_real_to(const s_complex *source, s_complex *dest, int count, int direction, const s_real_factor *factors);

// fft_tables.c
int *fft_make_swap_table(int order);
int *fft_make_order_table(int order);
float *fft_make_sine_table(int order);
s_complex *fft_make_pass_factors(int order, const float *sine, int sine_order);
s_real_factor *fft_make_real_factors(int order, const float *sine);
s_real_factor *fft_make_spectrum_factors(int order, const float *sine);
int fft_make_long_tables(s_fft_spec *spec, int order, const float *sine, int sine_order);
void fft_scale(const s_fft_spec *spec, s_complex *vector, int count, int direction);
void fft_long(const s_fft_spec *spec, s_complex *vector, int order, s_complex *buffer, int direction);
void *signal_allocate(int count, int size);
void signal_free(void *memory);

// vector_sum_products.c
void sum_products_float(const float *a, const float *b, int count, float *sum);

// vector_fill.c
void copy_bytes(const void *source, void *dest, int bytes);

// vector_extremes.c, vector_largest.c, vector_search.c
void vector_extreme_float(const float *vector, int count, float *result, int largest);
float extreme_float_of_blocks(const float *vector, int count, int largest);
int ippsMax_32f(const float *vector, int count, float *result);
float find_extreme_float(const float *vector, int count, int *index, int largest);

#endif
