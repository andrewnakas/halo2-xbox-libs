// Sums, products, copies and convolutions of vectors. Each function does one small thing; speech_muladd, speech_convolve and
// speech_dot_product only hand over to their twins or are twins themselves.
// @flags /O1 /Oi
#include "wmav_lib.h"

double fabs(double);
void *memcpy(void *, const void *, unsigned int);
#pragma intrinsic(memcpy, fabs)

#define k_noise_seeds 0xffff

int cpu_has_sse(void);
float float_dot_product(const float *a, const float *b, word count);

// The first `count` samples of a convolution. The SSE code needs a count that is a multiple of 4 and at least 8, and computes the first
// four of each block with the processor's stack of floats.
// @retail 0x342263
void convolve_start(float *to, const float *a, const float *b, short count)
{
	if (cpu_has_sse())
	{
		int fours = count / 4;

		__asm
		{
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
		block:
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
		next:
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

// The same as convolve_start.
// @retail 0x3423b6
void speech_convolve(float *out, const float *a, const float *b, short count)
{
	convolve_start(out, a, b, count);
}

// Sum of some values.
// @retail 0x3423bb
float float_sum(const float *values, word count)
{
	float sum = 0.0f;

	while (count--)
		sum += *values++;
	return sum;
}

// The largest value and its place; the last one of equals.
// @retail 0x3423db
float float_max_signed(const float *values, short count, short *index)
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

// The largest value and its place, the last one of equals. Reads the first value even if there are none; else as float_max_signed.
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
void float_sub(const float *a, const float *b, float *out, word count)
{
	while (count--)
		*out++ = *a++ - *b++;
}

// A multiple of a vector plus another one: out = factor * a + b.
// @retail 0x342479
void float_muladd(const float *a, float factor, const float *b, float *out, word count)
{
	if (factor == 0.0)
	{
		while (count--)
			*out++ = *b++;
	}
	else
	{
		while (count--)
			*out++ = factor * *a++ + *b++;
	}
}

// The same as float_muladd.
// @retail 0x3424db
void speech_muladd(const float *a, float factor, const float *b, float *out, word count)
{
	if (factor == 0.0f)
	{
		while (count--)
			*out++ = *b++;
	}
	else
	{
		while (count--)
			*out++ = factor * *a++ + *b++;
	}
}

// Copies 16-bit values.
// @retail 0x34253d
void short_copy(const short *from, short *to, word count)
{
	while (count--)
		*to++ = *from++;
}

// Mean of the magnitudes of `size` values, at least 1.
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

// The same as float_dot_product.
// @retail 0x3425b3
float speech_dot_product(const float *a, const float *b, word count)
{
	return float_dot_product(a, b, count);
}

// Multiplies a vector by a number.
// @retail 0x3425b8
void float_mul(const float *a, float factor, float *out, word count)
{
	while (count--)
		*out++ = factor * *a++;
}

// Sets values to 0.
// @retail 0x3425de
void float_clear(float *values, word count)
{
	while (count--)
		*values++ = 0.0f;
}

// The magnitude of a number.
// @retail 0x3425f6
float float_magnitude(float value)
{
	if (value > 0.0f)
		return value;
	return -value;
}

// The first `count` samples of a convolution with a vector `b` that is mostly 0.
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

// Sum of the products of two vectors.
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
	many:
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
	three:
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
	sums:
		fxch st(3)
		faddp st(4), st
		faddp st(1), st
		fxch st(1)
		faddp st(2), st
		faddp st(1), st
	rest:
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

// Copies values.
// @retail 0x34778b
void float_copy(const float *from, float *to, short count)
{
	memcpy(to, from, count * sizeof(float));
}

// Adds one vector to another.
// @retail 0x3477ae
void float_add(const float *a, const float *b, float *out, word count)
{
	word i;

	for (i = count; i != 0; i--)
		*out++ = *a++ + *b++;
}

// Sets 16-bit values to a number.
// @retail 0x3477db
void short_fill(short *to, short value, word count)
{
	word i;

	for (i = count; i != 0; i--)
		*to++ = value;
}

// Sets values to a number.
// @retail 0x347807
void float_fill(float *to, float value, word count)
{
	word i;

	for (i = count; i != 0; i--)
		*to++ = value;
}

// Turns samples into 16-bit values: cuts the fraction off and limits them.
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

// The next seed of the noise.
// @retail 0x341f4d
void noise_next_seed(word *seed)
{
	*seed = (*seed + 1) % k_noise_seeds;
}
