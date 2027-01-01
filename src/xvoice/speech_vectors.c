// Sums, products, copies and convolutions of vectors: one small thing in each function, and at the end the step from one seed of the noise to
// the next. convolve_start has assembly for SSE, and after it the same in C; float_dot_product is assembly for the processor's stack of floats.
// Some are here twice under two names (convolve_start and speech_convolve, float_muladd and speech_muladd, float_dot_product and
// speech_dot_product); the callers use both.
// @flags /O1 /Oi
#include "wmav_functions.h"

double fabs(double);
void *memcpy(void *, const void *, unsigned int);
#pragma intrinsic(memcpy, fabs)

// Gives the first `count` samples of the convolution of `a` with `b`, the output of the filter `b` for the input `a`; the C
// code at the end shows it best. The code for SSE needs a count that is a multiple of 4 and at least 8, and makes four sums at a
// time (`block`): the products with the last four values of `a` that they need come from the processor's stack of floats, those
// with each earlier value of `a` are added to all four at once (`next`).
// @retail 0x342263
void convolve_start(float *to, const float *a, const float *b, short count)
{
	if (cpu_has_sse())
	{
		int fours = count / 4;

		__asm
		{
			// the first four sums, which have one to four products
			mov esi, a
			mov edx, b
			fld dword ptr [edx]
			fmul dword ptr [esi]
			fld dword ptr [edx]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi]
			faddp st(1), st
			fld dword ptr [edx]
			fmul dword ptr [esi + 8]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 8]
			fmul dword ptr [esi]
			faddp st(1), st
			faddp st(1), st
			fld dword ptr [edx]
			fmul dword ptr [esi + 0xc]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi + 8]
			fld dword ptr [edx + 8]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 0xc]
			fmul dword ptr [esi]
			mov edi, to
			mov ecx, 1
			add esi, 0x10
			faddp st(1), st
			faddp st(1), st
			faddp st(1), st
			fstp dword ptr [edi + 0xc]
			fstp dword ptr [edi + 8]
			fstp dword ptr [edi + 4]
			fstp dword ptr [edi]
		block:                      // the next four sums: the products with the last four values of `a`
			fld dword ptr [edx]
			fmul dword ptr [esi]
			add edi, 0x10
			fld dword ptr [edx]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi]
			faddp st(1), st
			fld dword ptr [edx]
			fmul dword ptr [esi + 8]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 8]
			fmul dword ptr [esi]
			faddp st(1), st
			faddp st(1), st
			fld dword ptr [edx]
			fmul dword ptr [esi + 0xc]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi + 8]
			fld dword ptr [edx + 8]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 0xc]
			fmul dword ptr [esi]
			add edx, 4
			mov ebx, esi
			add esi, 0x10
			faddp st(1), st
			sub ebx, 4
			faddp st(1), st
			mov eax, ecx
			faddp st(1), st
			shl eax, 2
			fstp dword ptr [edi + 0xc]
			fstp dword ptr [edi + 8]
			fstp dword ptr [edi + 4]
			fstp dword ptr [edi]
			movups xmm7, [edi]
		next:                       // four values of `b` times one earlier value of `a`
			movups xmm0, [edx]
			movss xmm1, [ebx]
			shufps xmm1, xmm1, 0
			mulps xmm0, xmm1
			add edx, 4
			sub ebx, 4
			dec eax
			addps xmm7, xmm0
			jne next
			mov edx, b
			inc ecx
			cmp ecx, fours
			movups [edi], xmm7
			jl block
		}
	}
	else
	{
		const float *a_backwards, *b_forwards;
		float *sum = to;
		short i, j;

		for (i = 0; i < count; i++, sum++)
		{
			*sum = 0.0f;
			b_forwards = b;
			a_backwards = a + i;
			for (j = 0; j <= i; j++)
				*sum += *b_forwards++ * *a_backwards--;
		}
	}
}

// Gives the first `count` values of the convolution of `a` and `b`, see convolve_start.
// @retail 0x3423b6
void speech_convolve(float *out, const float *a, const float *b, short count)
{
	convolve_start(out, a, b, count);
}

// Returns the sum of `count` floats, or 0 for an empty vector.
// @retail 0x3423bb
float float_sum(const float *values, word count)
{
	float sum = 0.0f;

	while (count--)
		sum += *values++;
	return sum;
}

// Finds the largest value and its place, the last one of equals. Without values it gives k_lowest_float and place 0.
// @retail 0x3423db
float float_max_allow_empty(const float *values, short count, short *index)
{
	float most = k_lowest_float;
	short i;

	*index = 0;
	for (i = 0; i < count; i++, values++)
	{
		if (most <= *values)
		{
			most = *values;
			*index = i;
		}
	}
	return most;
}

// Finds the largest value and its place, the last one of equals. There must be at least one value: it is read in any case.
// @retail 0x342413
float float_max(const float *values, short count, short *index)
{
	float most = values[0];
	short i;

	*index = 0;
	for (i = 1; i < count; i++)
	{
		if (most <= values[i])
		{
			most = values[i];
			*index = i;
		}
	}
	return most;
}

// Subtracts one vector from another.
// @retail 0x34244c
void float_sub(const float *a, const float *b, float *out, short count)
{
	while (count--)
		*out++ = *a++ - *b++;
}

// What float_muladd and speech_muladd do; one compares with a double, the other with a float.
#define ADD_MULTIPLE(zero) \
	if (factor == zero) \
	{ \
		while (count--) \
			*out++ = *b++; \
	} \
	else \
	{ \
		while (count--) \
			*out++ = factor * *a++ + *b++; \
	}

// Adds a multiple of a vector to another one: out = factor * a + b.
// @retail 0x342479
void float_muladd(const float *a, float factor, const float *b, float *out, word count)
{
	ADD_MULTIPLE(0.0)
}

// Adds a multiple of a vector to another one: out = factor * a + b. float_muladd does the same.
// @retail 0x3424db
void speech_muladd(const float *a, float factor, const float *b, float *out, word count)
{
	ADD_MULTIPLE(0.0f)
}

// Copies `count` shorts from `from` to `to` in forward order.
// @retail 0x34253d
void short_copy(const short *from, short *to, word count)
{
	while (count--)
		*to++ = *from++;
}

// Gives the mean of the magnitudes of `size` values in `mean`, or 1 if it is less. `size` must not be 0.
// @retail 0x342562
void mean_magnitude(const float *values, float *mean, word size)
{
	int count = size;
	float scale;
	short i;

	*mean = 0.0f;
	for (i = 0; i < count; i++)
		*mean += (float)fabs(values[i]);
	scale = 1.0f / count;
	*mean *= scale;
	if (*mean < 1.0f)
		*mean = 1.0f;
}

// Returns the sum of the products of two vectors. float_dot_product does the same.
// @retail 0x3425b3
float speech_dot_product(const float *a, const float *b, word count)
{
	return float_dot_product(a, b, count);
}

// Writes a[i] times `factor` to out[i] for each of `count` floats.
// @retail 0x3425b8
void float_mul(const float *a, float factor, float *out, word count)
{
	while (count--)
		*out++ = factor * *a++;
}

// Multiplies a vector by a number. float_mul does the same: the linker of the original has made one function of both.
void speech_mul(const float *a, float factor, float *out, word count)
{
	while (count--)
		*out++ = factor * *a++;
}

// Sets the first `count` floats in `values` to zero.
// @retail 0x3425de
void float_clear(float *values, word count)
{
	while (count--)
		*values++ = 0.0f;
}

// Returns the magnitude of a number.
// @retail 0x3425f6
float float_magnitude(float value)
{
	if (value > 0.0f)
		return value;
	return -value;
}

// Gives the first `count` samples of the convolution of `a` with `b`, like convolve_start, but fast if most values of `b` are
// 0.
// @retail 0x342674
void convolve_sparse(float *out, const float *a, const float *b, short count)
{
	short i;
	short left;

	float_clear(out, count);
	if (count > 0)
	{
		left = count;
		for (i = 0; i < count; i++)
		{
			if (b[i] != 0.0f)
				float_muladd(a, b[i], out + i, out + i, left);
			left--;
		}
	}
}

// Returns the sum of the products of two vectors.
// @asm 0x3476eb
// @retail 0x3476eb
float float_dot_product(const float *a, const float *b, short count)
{
	__asm
	{
		movsx ecx, count
		cmp ecx, 4
		mov esi, a
		mov edi, b
		jg many
		fldz
		jmp rest
	many:                           // five products: three begin the three sums, two wait
		fld dword ptr [esi + ecx*4 - 4]
		fmul dword ptr [edi + ecx*4 - 4]
		fld dword ptr [esi + ecx*4 - 8]
		fmul dword ptr [edi + ecx*4 - 8]
		fld dword ptr [esi + ecx*4 - 12]
		fmul dword ptr [edi + ecx*4 - 12]
		fld dword ptr [esi + ecx*4 - 16]
		fmul dword ptr [edi + ecx*4 - 16]
		fld dword ptr [esi + ecx*4 - 20]
		fmul dword ptr [edi + ecx*4 - 20]
		sub ecx, 5
		cmp ecx, 2
		jle sums
	three:                          // makes three more products and adds three to the sums; again two wait
		fld dword ptr [esi + ecx*4 - 4]
		fxch st(2)
		faddp st(5), st
		fxch st(1)
		fmul dword ptr [edi + ecx*4 - 4]
		fld dword ptr [esi + ecx*4 - 8]
		fxch st(2)
		faddp st(4), st
		fxch st(1)
		fmul dword ptr [edi + ecx*4 - 8]
		fld dword ptr [esi + ecx*4 - 12]
		fxch st(2)
		faddp st(3), st
		fxch st(1)
		fmul dword ptr [edi + ecx*4 - 12]
		sub ecx, 3
		cmp ecx, 2
		jg three
	sums:                           // the three sums and the two products become one
		fxch st(3)
		faddp st(4), st
		faddp st(1), st
		fxch st(1)
		faddp st(2), st
		faddp st(1), st
	rest:                           // the values that are left, one by one
		cmp ecx, 0
		jle done
		jmp first
	one:
		faddp st(1), st
	first:
		fld dword ptr [esi + ecx*4 - 4]
		fmul dword ptr [edi + ecx*4 - 4]
		dec ecx
		jne one
		faddp st(1), st
	done:
	}
}

// Copies `count` floats from `from` to `to` with memcpy.
// @retail 0x34778b
void float_copy(const float *from, float *to, short count)
{
	memcpy(to, from, count * sizeof(float));
}

// Writes the sum of each pair a[i] and b[i] to out[i].
// @retail 0x3477ae
void float_add(const float *a, const float *b, float *out, short count)
{
	word i;

	for (i = count; i != 0; i--)
		*out++ = *a++ + *b++;
}

// Fills the first `count` shorts in `to` with `value`.
// @retail 0x3477db
void short_fill(short *to, short value, word count)
{
	word i;

	for (i = count; i != 0; i--)
		*to++ = value;
}

// Fills the first `count` floats in `to` with `value`.
// @retail 0x347807
void float_fill(float *to, float value, word count)
{
	word i;

	for (i = count; i != 0; i--)
		*to++ = value;
}

// Turns floats into 16-bit samples: limits them and cuts the fraction off.
// @retail 0x3454c6
void samples_to_short(const float *from, short *to, int count)
{
	float value;

	while (count--)
	{
		value = *from;
		if (value < -32768.0f)
			value = -32768.0f;
		else if (value > 32767.0f)
			value = 32767.0f;
		from++;
		*to++ = (short)value;
	}
}

// Moves the seed of the noise on to the next one.
// @retail 0x341f4d
void noise_next_seed(word *seed)
{
	update_seed(seed);
}
