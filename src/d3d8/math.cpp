// Calculations with floats: conversion, powers and roots, then vectors and matrices, and at the end the specular power as the chip wants it.
// A matrix has four rows of four, and a vector is multiplied from the left, as in Direct3D.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

// Converts to an integer and cuts the fraction off.
// @asm 0x3fcf00
// @retail 0x3fcf00
ASSEMBLY int __stdcall d3d_float_to_int(float value)
{
	__asm
	{
		cvttss2si eax, [esp + 4]
		ret 4
	}
}

// Returns e to the power of `value`: 2 to the power of value * log2(e), in two steps for the whole part and the fraction. The sign in `ch` is always
// 0. As in the original an infinite `value` gives a NaN, not infinity or 0.
// @asm 0x3fcf10
// @retail 0x3fcf10
ASSEMBLY float __stdcall d3d_exponential(float value)
{
	__asm
	{
		push ebp
		mov ebp, esp
		sub esp, 8
		fld dword ptr [ebp + 8]
		xor ch, ch
		fldl2e
		fmulp st(1), st
		// the whole part, and what is left: a fraction between -1 and 1
		fld st
		frndint
		ftst
		fstsw word ptr [ebp - 8]
		wait
		fxch
		fsub st, st(1)
		ftst
		fstsw word ptr [ebp - 4]
		// 2 to the power of its magnitude; one over that if it was negative
		fabs
		f2xm1
		fld1
		faddp st(1), st
		test word ptr [ebp - 3], 1
		je positive
		fld1
		fdivrp st(1), st
positive:
		// times 2 to the power of the whole part, if that is not 0
		test word ptr [ebp - 7], 40h
		jne whole
		fscale
whole:
		or ch, ch
		je done
		fchs
done:
		fxch
		fstp st
		mov esp, ebp
		pop ebp
		ret 4
	}
}

// Returns the natural logarithm.
// @asm 0x3fcf70
// @retail 0x3fcf70
ASSEMBLY float __stdcall d3d_logarithm(float value)
{
	__asm
	{
		fldln2
		fld dword ptr [esp + 4]
		fyl2x
		ret 4
	}
}

extern float g_root_guess_a, g_root_guess_b;     // the two factors of the first step in the next function: 0.47 and 1.47

// Returns about 1 / sqrt(value): a guess from the bits of the number, then two steps that make it better. The first one, guess * (1.47 - 0.47 * value
// * guess * guess), is assembly because the compiler puts the same in C into another order.
// @asm 0x3fcf80
// @retail 0x3fcf80
float __stdcall d3d_inverse_square_root(float value)
{
	float guess;
	__asm
	{
		mov eax, 0be800000h
		sub eax, value
		sar eax, 1
		mov guess, eax
		fld g_root_guess_a
		fmul value
		fld guess
		fld st(0)
		fmul st(0), st(1)
		fld g_root_guess_b
		fxch st(3)
		fmulp st(1), st(0)
		fsubp st(2), st(0)
		fmulp st(1), st(0)
		fstp guess
		mov eax, guess
		and eax, 7fffffffh
		mov guess, eax
	}
	return guess * (3.0f - guess * guess * value) * 0.5f;
}

// Gives a vector the length 1, about: see d3d_inverse_square_root. A vector of three zeros stays as it is.
// @retail 0x3fcfe0
void __stdcall d3d_normalize(float *vector)
{
	float scale = d3d_inverse_square_root(vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2]);
	vector[0] = scale * vector[0];
	vector[1] = scale * vector[1];
	vector[2] = scale * vector[2];
}

// Multiplies a vector, with `w` as its fourth component, with a matrix, which must be aligned to 16 bytes. The result has three components.
// @asm 0x3fd020
// @retail 0x3fd020
ASSEMBLY void __stdcall d3d_transform_vector(float *result, const float *vector, float w, const float *matrix)
{
	// each component of the vector times its row of the matrix, and the four products added up
	__asm
	{
		mov eax, [esp + 8]
		mov ecx, [esp + 10h]
		movss xmm2, [eax]
		shufps xmm2, xmm2, 0
		mulps xmm2, [ecx]
		movss xmm1, [eax + 4]
		shufps xmm1, xmm1, 0
		mulps xmm1, [ecx + 10h]
		addps xmm2, xmm1
		movss xmm1, [eax + 8]
		shufps xmm1, xmm1, 0
		mulps xmm1, [ecx + 20h]
		addps xmm2, xmm1
		mov eax, [esp + 4]
		movss xmm1, [esp + 0ch]
		shufps xmm1, xmm1, 0
		mulps xmm1, [ecx + 30h]
		addps xmm2, xmm1
		movlps [eax], xmm2
		shufps xmm2, xmm2, 2
		movss [eax + 8], xmm2
		ret 10h
	}
}

// Multiplies two matrices. All three must be aligned to 16 bytes; `result` may be one of the others.
// @asm 0x3fd080
// @retail 0x3fd080
ASSEMBLY void __stdcall d3d_multiply_matrices(float *result, const float *a, const float *b)
{
	// result[row][column] = the sum of a[row][k] * b[k][column] for k from 0 to 3. A row is made at once: each of the four elements in the same row of
	// `a` times its row of `b`, and the four products added up. The rows are made in xmm2, xmm3, xmm4 and xmm5, and stored at the end; the code for one
	// begins before the one in front of it is done
	__asm
	{
		mov eax, [esp + 8]
		mov ecx, [esp + 0ch]
		movaps xmm2, [eax]
		shufps xmm2, xmm2, 0
		mulps xmm2, [ecx]
		movaps xmm1, [eax]
		shufps xmm1, xmm1, 55h
		mulps xmm1, [ecx + 10h]
		movaps xmm0, [eax]
		shufps xmm0, xmm0, 0aah
		mulps xmm0, [ecx + 20h]
		addps xmm2, xmm1
		movaps xmm1, [eax]
		shufps xmm1, xmm1, 0ffh
		mulps xmm1, [ecx + 30h]
		addps xmm2, xmm0
		movaps xmm3, [eax + 10h]
		shufps xmm3, xmm3, 0
		addps xmm2, xmm1
		mulps xmm3, [ecx]
		movaps xmm1, [eax + 10h]
		shufps xmm1, xmm1, 55h
		mulps xmm1, [ecx + 10h]
		movaps xmm0, [eax + 10h]
		shufps xmm0, xmm0, 0aah
		mulps xmm0, [ecx + 20h]
		addps xmm3, xmm1
		movaps xmm1, [eax + 10h]
		shufps xmm1, xmm1, 0ffh
		mulps xmm1, [ecx + 30h]
		addps xmm3, xmm0
		movaps xmm4, [eax + 20h]
		shufps xmm4, xmm4, 0
		addps xmm3, xmm1
		mulps xmm4, [ecx]
		movaps xmm1, [eax + 20h]
		shufps xmm1, xmm1, 55h
		mulps xmm1, [ecx + 10h]
		movaps xmm0, [eax + 20h]
		shufps xmm0, xmm0, 0aah
		mulps xmm0, [ecx + 20h]
		addps xmm4, xmm1
		movaps xmm1, [eax + 20h]
		shufps xmm1, xmm1, 0ffh
		mulps xmm1, [ecx + 30h]
		addps xmm4, xmm0
		movaps xmm5, [eax + 30h]
		shufps xmm5, xmm5, 0
		addps xmm4, xmm1
		mulps xmm5, [ecx]
		movaps xmm1, [eax + 30h]
		shufps xmm1, xmm1, 55h
		mulps xmm1, [ecx + 10h]
		movaps xmm0, [eax + 30h]
		shufps xmm0, xmm0, 0aah
		mulps xmm0, [ecx + 20h]
		addps xmm5, xmm1
		movaps xmm1, [eax + 30h]
		shufps xmm1, xmm1, 0ffh
		mulps xmm1, [ecx + 30h]
		mov ecx, [esp + 4]
		addps xmm5, xmm0
		addps xmm5, xmm1
		movaps [ecx], xmm2
		movaps [ecx + 10h], xmm3
		movaps [ecx + 20h], xmm4
		movaps [ecx + 30h], xmm5
		ret 0ch
	}
}

// For d3d_invert_matrix: what some of its variables hold at another time. The column w lies in those of the column y, which come back later,
// and at the end the rows 0 and 1 of the inverse lie in those of z and y. With variables of their own the places on the stack are others: see
// docs/STEERED.md.
#define w0 y0
#define w1 y1
#define w2 y2
#define w3 y3
#define a00 z0
#define a01 z1
#define a02 z2
#define a03 z3
#define a10 y0
#define a11 y1
#define a12 y2
#define a13 y3

// The two ways in which it stores an element of the inverse: divided by the determinant (`determinant` is one through it by then), or only with
// its sign.
#define PUT_DIVIDED(place, element) \
	result[place] = determinant * element;
#define PUT_WITH_SIGN(place, element) \
	*(dword *)&element ^= sign; \
	result[place] = element;

// Inverts a matrix. With `exact` the result is divided by the determinant, as exactly as d3d_inverse_square_root calculates. Without it only the sign
// of the determinant counts, and the result is right up to a positive factor, which is enough for normals that the chip normalizes. Returns 0, or -1
// if there is no inverse; `result` is not written then.
// @retail 0x3fd180
dword __stdcall d3d_invert_matrix(float *result, const float *matrix, dword exact)
{
	// Element a01 of the inverse, in row 0 and column 1, is a determinant of 3 x 3 elements of the matrix, with its sign, divided by the
	// determinant of the matrix; so are the others. Those of 3 x 3 are put together from those of 2 x 2: d01 to d23, the two numbers being the
	// rows. x0 to w3 are the elements of the matrix: the column and the number of the row.

	// the determinants of 2 x 2 elements in the columns x and y; with them and the columns z and w the rows 2 and 3 of the inverse
	float x0 = matrix[0], y0 = matrix[1];
	float x1 = matrix[4], y1 = matrix[5];
	float x2 = matrix[8], y2 = matrix[9];
	float x3 = matrix[12], y3 = matrix[13];
	float d01 = y1 * x0 - x1 * y0;
	float d02 = y2 * x0 - x2 * y0;
	float d03 = y3 * x0 - x3 * y0;
	float d12 = y2 * x1 - x2 * y1;
	float d13 = y3 * x1 - x3 * y1;
	float d23 = y3 * x2 - x3 * y2;
	float z0 = matrix[2];
	w0 = matrix[3];
	float z1 = matrix[6];
	w1 = matrix[7];
	float z2 = matrix[10];
	w2 = matrix[11];
	float z3 = matrix[14];
	w3 = matrix[15];
	float a33 = z0 * d12 - z1 * d02 + z2 * d01;
	float a32 = z1 * d03 - z3 * d01 - z0 * d13;
	float a31 = z0 * d23 - z2 * d03 + z3 * d02;
	float a30 = z2 * d13 - z3 * d12 - z1 * d23;
	float a23 = d02 * w1 - d01 * w2 - w0 * d12;
	float a22 = w0 * d13 - d03 * w1 + d01 * w3;
	float a21 = d03 * w2 - d02 * w3 - w0 * d23;
	float a20 = d23 * w1 - d13 * w2 + d12 * w3;
	// the determinants of 2 x 2 elements in the columns z and w; with them and the columns x and y the rows 0 and 1
	d01 = z0 * w1 - z1 * w0;
	d02 = z0 * w2 - z2 * w0;
	d03 = z0 * w3 - z3 * w0;
	d12 = z1 * w2 - z2 * w1;
	d13 = z1 * w3 - z3 * w1;
	d23 = z2 * w3 - z3 * w2;
	x0 = matrix[0];
	x1 = matrix[4];
	x2 = matrix[8];
	x3 = matrix[12];
	y0 = matrix[1];
	y1 = matrix[5];
	y2 = matrix[9];
	y3 = matrix[13];
	a03 = d02 * y1 - d01 * y2 - d12 * y0;
	a02 = d13 * y0 - d03 * y1 + d01 * y3;
	a01 = d03 * y2 - d02 * y3 - d23 * y0;
	a00 = d23 * y1 - d13 * y2 + d12 * y3;
	a13 = d12 * x0 - d02 * x1 + d01 * x2;
	a12 = x1 * d03 - d01 * x3 - d13 * x0;
	a11 = d23 * x0 - d03 * x2 + d02 * x3;
	a10 = d13 * x2 - d12 * x3 - d23 * x1;
	// the determinant of the whole matrix; then the division by it, or without `exact` only its sign
	float determinant = a03 * x3 + a02 * x2 + a01 * x1 + a00 * x0;
	if (determinant == 0.0f)
		return 0xffffffff;
	if (exact != 0)
	{
		float scale = d3d_inverse_square_root(determinant * determinant);      // one through its absolute value; the sign comes back below
		determinant = as_float(as_dword(determinant) & 0x80000000 | as_dword(scale));
		PUT_DIVIDED(0, a00)
		PUT_DIVIDED(4, a10)
		PUT_DIVIDED(1, a01)
		PUT_DIVIDED(8, a20)
		PUT_DIVIDED(2, a02)
		PUT_DIVIDED(12, a30)
		PUT_DIVIDED(3, a03)
		PUT_DIVIDED(5, a11)
		PUT_DIVIDED(9, a21)
		PUT_DIVIDED(6, a12)
		PUT_DIVIDED(13, a31)
		PUT_DIVIDED(7, a13)
		PUT_DIVIDED(10, a22)
		PUT_DIVIDED(14, a32)
		PUT_DIVIDED(11, a23)
		PUT_DIVIDED(15, a33)
	}
	else
	{
		dword sign = *(dword *)&determinant & 0x80000000;
		PUT_WITH_SIGN(0, a00)
		PUT_WITH_SIGN(4, a10)
		PUT_WITH_SIGN(1, a01)
		PUT_WITH_SIGN(8, a20)
		PUT_WITH_SIGN(2, a02)
		PUT_WITH_SIGN(12, a30)
		PUT_WITH_SIGN(3, a03)
		PUT_WITH_SIGN(5, a11)
		PUT_WITH_SIGN(9, a21)
		PUT_WITH_SIGN(6, a12)
		PUT_WITH_SIGN(13, a31)
		PUT_WITH_SIGN(7, a13)
		PUT_WITH_SIGN(10, a22)
		PUT_WITH_SIGN(14, a32)
		PUT_WITH_SIGN(11, a23)
		PUT_WITH_SIGN(15, a33)
	}
	return 0;
}

// Both tables are read by the logarithm of the power: three entries for each factor of 2, so entry i is for 2^(i / 3).
#define k_specular_entries 32
extern const float g_specular_offsets[k_specular_entries], g_specular_slopes[k_specular_entries];
#define k_entries_per_e 4.328084946f            // 3 / ln 2
#define k_logarithm_of_64 4.158883095f          // to the base e

// Finds the two numbers that stand for a specular power in the chip: from tables, between whose entries it interpolates, or for a power
// below 1 by a formula. With them (x + offset) / (slope * x + offset + 1 - slope), or 0 where that is negative, is about x ^ power for x from
// 0 to 1: for powers from 1.5 to 1,000 the difference is at most 0.04, for others it can be larger. The tables end at a power of about
// 1,290, which is not checked.
// @retail 0x3fd6b0
void __stdcall d3d_specular_factors(float power, float *offset, float *slope)
{
	if (power < 1.0f)
	{
		float value = power == 0.0f ? 0.0f : d3d_exponential(-k_logarithm_of_64 / power);
		*offset = -value;
		*slope = 1.0f - (1.0f - value) * power;
	}
	else
	{
		power = d3d_logarithm(power) * k_entries_per_e;
		int index = d3d_float_to_int(power);
		float part = power - (float)index;
		float rest = 1.0f - part;
		*offset = rest * g_specular_offsets[index] + part * g_specular_offsets[index + 1];
		*slope = rest * g_specular_slopes[index] + part * g_specular_slopes[index + 1];
	}
}
