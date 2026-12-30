// Fourier transforms of real numbers, the functions that are called from outside. ippsFFTInitAlloc_R_32f makes the description of a
// transform and ippsFFTFree_R_32f releases it; ippsFFTFwd_RToCCS_32f goes forward, ippsFFTInv_CCSToR_32f back; ippsFFTGetBufSize_R_32f tells the
// size of the work space. The checked entry of the dot product is here, too.
//
// The C version of src/xvoice/fft_real.asm, and of ippsDotProd_32f in vector_entries.asm.
//
// The transform of n = 2^order real numbers x gives the spectrum X[k], the sum of x[i] * exp(-2*pi*j*i*k/n), for k = 0 to n/2. These are n/2 + 1
// complex numbers, the real part first; the names of the functions call this order CCS. The other half says nothing new: X[n - k] is X[k] with
// the sign of its imaginary part changed. X[0] and X[n/2] are real: the forward transform writes 0 as their imaginary parts, the inverse one does
// not look at these. For n = 1 there is only X[0].
//
// Up to n = 8 the transforms are written out. A longer vector is taken as n/2 complex numbers, each even number with the odd one after it, and
// transformed as such; fft_recombine.c makes the spectrum from the result. The inverse transform does the same steps in reverse.
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "signal.h"

#define k_largest_order 30
#define k_largest_short_order 3         // the transforms of up to 8 numbers are written out
#define k_largest_ordered_order 9       // up to 512 complex numbers are read through the order table, more are put in order first

// Where a transform divides, for ippsFFTInitAlloc_R_32f.
enum e_fft_divide
{
	_divide_forward = 1,        // by n
	_divide_inverse = 2,        // by n
	_divide_both = 4,           // by the root of n
	_divide_nowhere = 8
};

// Makes the tables of a complex transform of 2^order numbers and works out how much work space it needs. sine: a table of sines, or null, then one
// is made here and released again. Returns 0, or a number below 0 without memory; what was made by then stays in the spec.
// Stands for fft_make_complex_tables (0x3552d8).
// The work space has the size that the original asks for: room for the vector up to order 10, above it for 1024 numbers and for four columns; and
// 16 bytes more, to begin at a multiple of 16. Here only the buffer for the columns is used.
int fft_make_complex_tables(s_fft_spec *spec, int order, const float *sine, int sine_order)
{
	const unsigned int number = (unsigned int)sizeof(s_complex);
	float *own_sine = 0;
	int result = k_signal_ok;

	spec->element_order = order <= k_largest_ordered_order ? fft_make_order_table(order) : fft_make_swap_table(order);
	if (spec->element_order == 0)
	{
		return k_signal_no_memory;
	}
	if (sine == 0)
	{
		own_sine = fft_make_sine_table(order);
		if (own_sine == 0)
		{
			return k_signal_no_memory;
		}
		sine = own_sine;
		sine_order = order;
	}
	if (order > k_largest_radix4_order)
	{
		spec->work_bytes = 0;
		result = fft_make_long_tables(spec, order, sine, sine_order);
		if (result == k_signal_ok)
		{
			spec->work_bytes += (1u << k_largest_radix4_order) * number + 16;
		}
	}
	else
	{
		spec->pass_factors = fft_make_pass_factors(order, sine, sine_order);
		if (spec->pass_factors == 0)
		{
			result = k_signal_no_memory;
		}
		else
		{
			spec->work_bytes = (1u << order) * number + 16;
		}
	}
	signal_free(own_sine);
	return result;
}

// Releases the tables and the description of a transform; a null pointer is allowed.
// Stands for fft_delete_spec (0x3553e8).
void fft_delete_spec(s_fft_spec *spec)
{
	int level;

	if (spec == 0)
	{
		return;
	}
	signal_free(spec->element_order);
	signal_free(spec->pass_factors);
	signal_free(spec->joining_factors);
	signal_free(spec->real_factors);
	signal_free(spec->spectrum_factors);
	for (level = 0; level < k_fft_levels; level++)
	{
		signal_free(spec->column_factors[level]);
		signal_free(spec->matrix_factors[level]);
	}
	spec->kind = 0;
	signal_free(spec);
}

// Makes the tables of a transform of 2^order real numbers, order above 3. Returns 0, or a number below 0 without memory.
static int make_tables(s_fft_spec *spec, int order)
{
	float *sine = fft_make_sine_table(order);
	int result;

	if (sine == 0)
	{
		return k_signal_no_memory;
	}
	result = fft_make_complex_tables(spec, order - 1, sine, order);
	if (result == k_signal_ok)
	{
		spec->real_factors = fft_make_real_factors(order, sine);
		if (spec->real_factors != 0)
		{
			spec->spectrum_factors = fft_make_spectrum_factors(order, sine);
		}
		if (spec->spectrum_factors == 0)
		{
			result = k_signal_no_memory;
		}
	}
	signal_free(sine);
	return result;
}

// Makes the description of a transform of 2^order real numbers, order 0 to 30. flag: one value of e_fft_divide. hint: not used. Returns 0, or a
// number below 0 for wrong arguments or without memory; *result is written only if all went well.
// Stands for ippsFFTInitAlloc_R_32f (0x3554b8).
int ippsFFTInitAlloc_R_32f(s_fft_spec **result, int order, int flag, int hint)
{
	s_fft_spec *spec;
	float length;
	int error = k_signal_ok;

	if (result == 0)
	{
		return k_signal_null_pointer;
	}
	if (order < 0 || order > k_largest_order)
	{
		return k_signal_bad_order;
	}
	spec = (s_fft_spec *)signal_allocate(1, (int)sizeof(s_fft_spec));
	if (spec == 0)
	{
		return k_signal_no_memory;
	}
	memset(spec, 0, sizeof *spec);
	spec->kind = k_fft_real_numbers;
	spec->order = order;
	spec->hint = hint;
	length = (float)(1 << order);
	switch (flag)
	{
	case _divide_forward:
		spec->scale_forward = 1;
		spec->factor = 1.0f / length;
		break;
	case _divide_inverse:
		spec->scale_inverse = 1;
		spec->factor = 1.0f / length;
		break;
	case _divide_both:
		spec->scale_forward = 1;
		spec->scale_inverse = 1;
		spec->factor = 1.0f / sqrtf(length);
		break;
	case _divide_nowhere:
		break;
	default:
		error = k_signal_bad_flag;
		break;
	}
	if (error == k_signal_ok && order > k_largest_short_order)
	{
		error = make_tables(spec, order);
	}
	if (error != k_signal_ok)
	{
		fft_delete_spec(spec);
		return error;
	}
	*result = spec;
	return k_signal_ok;
}

// Tells how many bytes of work space a transform needs, 0 up to n = 8. Returns 0, or a number below 0 for a null pointer or a wrong description,
// and then writes nothing.
// Stands for ippsFFTGetBufSize_R_32f (0x355cf8).
int ippsFFTGetBufSize_R_32f(const s_fft_spec *spec, int *bytes)
{
	if (spec == 0 || bytes == 0)
	{
		return k_signal_null_pointer;
	}
	if (spec->kind != k_fft_real_numbers)
	{
		return k_signal_bad_spec;
	}
	*bytes = (int)spec->work_bytes;
	return k_signal_ok;
}

// Releases a description that ippsFFTInitAlloc_R_32f has made, with its tables. Returns 0, or a number below 0 for a null pointer or a wrong
// description.
// Stands for ippsFFTFree_R_32f (0x355d38).
int ippsFFTFree_R_32f(s_fft_spec *spec)
{
	if (spec == 0)
	{
		return k_signal_null_pointer;
	}
	if (spec->kind != k_fft_real_numbers)
	{
		return k_signal_bad_spec;
	}
	fft_delete_spec(spec);
	return k_signal_ok;
}

// The transform of one number is the number itself, in both directions. Like the longer ones it is multiplied by `factor`, which is 1 where the
// assembly has none.
// Stands for fft_real_1 (0x355d98) and fft_real_scaled_1 (0x355d78).
void fft_real_1(const float *from, float *to, float factor)
{
	to[0] = from[0] * factor;
}

// Finds the place in the work space where the buffer begins, at a multiple of 16. If the caller gave no work space it is allocated, and *own is
// its address. Returns 0, or a number below 0 without memory.
static int find_work_space(const s_fft_spec *spec, unsigned char *work, s_complex **buffer, void **own)
{
	*own = 0;
	if (work == 0)
	{
		work = (unsigned char *)signal_allocate((int)spec->work_bytes, 1);
		if (work == 0)
		{
			return k_signal_no_memory;
		}
		*own = work;
	}
	*buffer = (s_complex *)(void *)(work + (16 - (uintptr_t)work % 16) % 16);
	return k_signal_ok;
}

// Transforms 2^order complex numbers, times the factor if the spec has one for this direction. Both vectors are in natural order; `to` may be
// `from`. buffer: from find_work_space.
static void transform_numbers(const s_fft_spec *spec, const s_complex *from, s_complex *to, int order, s_complex *buffer, int direction)
{
	int count = 1 << order;

	if (order <= k_largest_ordered_order)
	{
		fft_radix4_to(vector_of_pairs(from), vector_of_pairs(to), count, spec->pass_factors, spec->element_order, direction);
	}
	else
	{
		if (from != to)
		{
			memcpy(to, from, (size_t)count * sizeof *to);
		}
		swap_order(to, count, sizeof *to, spec->element_order);
		if (order > k_largest_radix4_order)
		{
			fft_long(spec, to, order, buffer, direction);        // applies the factor itself
			return;
		}
		fft_radix4(vector_of_pairs(to), count, spec->pass_factors, direction);
	}
	fft_scale(spec, to, count, direction);
}

// Transforms n real numbers to their spectrum, times the factor if the spec has one for this direction. `to` needs room for n + 2 floats (2 for
// n = 1) and may be `from`. work: ippsFFTGetBufSize_R_32f bytes at any address, or null, then it is allocated here; up to n = 8 it is not
// used. Returns 0, or a number below 0 for a null pointer, a wrong description or without memory.
// Stands for ippsFFTFwd_RToCCS_32f (0x355708).
int ippsFFTFwd_RToCCS_32f(const float *from, float *to, const s_fft_spec *spec, unsigned char *work)
{
	int length, half;
	float factor;

	if (spec == 0)
	{
		return k_signal_null_pointer;
	}
	if (spec->kind != k_fft_real_numbers)
	{
		return k_signal_bad_spec;
	}
	if (from == 0 || to == 0)
	{
		return k_signal_null_pointer;
	}
	length = 1 << spec->order;
	half = length / 2;
	factor = spec->scale_forward ? spec->factor : 1.0f;
	switch (spec->order)
	{
	case 0:
		fft_real_1(from, to, factor);
		break;
	case 1:
		fft_real_2(from, to, factor);
		break;
	case 2:
		fft_real_forward_4(from, to, factor);
		break;
	case 3:
		fft_real_forward_8(from, to, factor);
		break;
	default:
	{
		s_complex *numbers = (s_complex *)(void *)to, *buffer, first;
		void *own;

		if (find_work_space(spec, work, &buffer, &own) != k_signal_ok)
		{
			return k_signal_no_memory;
		}
		transform_numbers(spec, (const s_complex *)(const void *)from, numbers, spec->order - 1, buffer, _forward);

		// Both ends of the spectrum come from the first complex number.
		first = numbers[0];
		numbers[0].re = first.im + first.re;
		numbers[0].im = first.re - first.im;
		fft_recombine_real(numbers, half, _forward, spec->real_factors);
		signal_free(own);
		break;
	}
	}

	// The last number of the spectrum moves from to[1] to its place.
	if (length > 1)
	{
		to[length] = to[1];
		to[length + 1] = 0.0f;
	}
	to[1] = 0.0f;
	return k_signal_ok;
}

// Transforms a spectrum of n/2 + 1 complex numbers back to n real ones, times the factor if the spec has one for this direction; without a factor
// in either direction they come back n times as large. `to` needs room for n floats and may be `from`. `work` and what is returned are the same as
// for the forward transform.
// Stands for ippsFFTInv_CCSToR_32f (0x3559f8).
int ippsFFTInv_CCSToR_32f(const float *from, float *to, const s_fft_spec *spec, unsigned char *work)
{
	int length, half;
	float factor, last;

	if (spec == 0)
	{
		return k_signal_null_pointer;
	}
	if (spec->kind != k_fft_real_numbers)
	{
		return k_signal_bad_spec;
	}
	if (from == 0 || to == 0)
	{
		return k_signal_null_pointer;
	}
	length = 1 << spec->order;
	half = length / 2;
	factor = spec->scale_inverse ? spec->factor : 1.0f;
	if (spec->order <= k_largest_short_order)
	{
		// The written out transforms want the last number in place 1.
		if (length > 1)
		{
			last = from[length];
			memmove(to, from, (size_t)length * sizeof(float));
			to[1] = last;
		}
		switch (spec->order)
		{
		case 0:
			fft_real_1(from, to, factor);
			break;
		case 1:
			fft_real_2(to, to, factor);
			break;
		case 2:
			fft_real_inverse_4(to, to, factor);
			break;
		default:
			fft_real_inverse_8(to, to, factor);
			break;
		}
	}
	else
	{
		s_complex *numbers = (s_complex *)(void *)to, *buffer;
		float first = from[0];
		void *own;

		if (find_work_space(spec, work, &buffer, &own) != k_signal_ok)
		{
			return k_signal_no_memory;
		}
		last = from[length];
		numbers[0].re = first + last;
		numbers[0].im = first - last;
		fft_recombine_real_to((const s_complex *)(const void *)from, numbers, half, _inverse, spec->spectrum_factors);
		transform_numbers(spec, numbers, numbers, spec->order - 1, buffer, _inverse);
		signal_free(own);
	}
	return k_signal_ok;
}

// Calculates the sum of the products a[i] * b[i]. Returns 0, or a number below 0 for a null pointer or a count below 1.
// Stands for ippsDotProd_32f (0x355db8).
int ippsDotProd_32f(const float *a, const float *b, int count, float *sum)
{
	if (a == 0 || b == 0 || sum == 0)
	{
		return k_signal_null_pointer;
	}
	if (count <= 0)
	{
		return k_signal_bad_count;
	}
	sum_products_float(a, b, count, sum);
	return k_signal_ok;
}
