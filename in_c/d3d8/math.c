// Calculations with floats: conversion, powers and roots, vectors and matrices. A matrix has four rows of four, and a vector is multiplied from the
// left, as in Direct3D.
//
// The C version of the assembly in src/d3d8/math.cpp.
#include <math.h>
#include <string.h>
#include "d3d.h"

#define k_log2_e 1.44269504088896340735992468100189214L

// Converts to an integer and cuts the fraction off. A number that does not fit becomes the lowest integer.
// Stands for d3d_float_to_int (0x3fcf00).
int d3d_float_to_int(float value)
{
	return value >= -2147483648.0f && value < 2147483648.0f ? (int)value : INT32_MIN;
}

// Returns e to the power of `value`: 2 to the power of value * log2(e). As in the original the result for an infinite value is a NaN, not infinity
// or 0: that one calculates with the part behind the point, which is infinity minus infinity then.
// Stands for d3d_exponential (0x3fcf10).
float d3d_exponential(float value)
{
	return isinf(value) ? NAN : (float)exp2l(value * k_log2_e);
}

// Returns the natural logarithm. That of 0 is minus infinity, that of a number below 0 is a NaN.
// Stands for d3d_logarithm (0x3fcf70).
float d3d_logarithm(float value)
{
	return (float)logl(value);
}

// Returns about 1 / sqrt(value), at most 0.006 percent too small, for a positive number of the usual range (from 1.2e-38 on); for 0 it is 3.05e19.
// The first guess comes from the bits of the number: read as an integer they grow about like its logarithm, so half of the difference between a
// constant and them belongs to 1 over the root. Then two steps make it better. The second one is that of Newton,
// guess * (3 - value * guess^2) / 2; the first has other factors, which suit the error of the first guess.
// Stands for d3d_inverse_square_root (0x3fcf80).
float d3d_inverse_square_root(float value)
{
	uint32_t bits;
	float guess;

	memcpy(&bits, &value, sizeof bits);
	bits = 0xbe800000 - bits;
	bits = bits >> 1 | (bits & 0x80000000);
	memcpy(&guess, &bits, sizeof guess);
	guess = fabsf((float)((1.47f - 0.47f * (double)value * ((double)guess * guess)) * guess));
	return (float)(guess * (3.0 - (double)guess * guess * value) * 0.5);
}

// Multiplies a vector, with `w` as its fourth component, with a matrix. The result has three components; it may lie in the vector or the matrix.
// Stands for d3d_transform_vector (0x3fd020).
void d3d_transform_vector(float *result, const float *vector, float w, const float *matrix)
{
	float sum[3];
	int column;

	for (column = 0; column < 3; column++)
	{
		sum[column] = vector[0] * matrix[column] + vector[1] * matrix[4 + column] + vector[2] * matrix[8 + column] + w * matrix[12 + column];
	}
	memcpy(result, sum, sizeof sum);
}

// Multiplies two matrices; `result` may be one of them. Each row of the result is the same row of `a`, as a vector, times `b`.
// Stands for d3d_multiply_matrices (0x3fd080).
void d3d_multiply_matrices(float *result, const float *a, const float *b)
{
	float product[16];
	int row, column;

	for (row = 0; row < 4; row++)
	{
		const float *from = a + 4 * row;

		for (column = 0; column < 4; column++)
		{
			product[4 * row + column] = from[0] * b[column] + from[1] * b[4 + column] + from[2] * b[8 + column] + from[3] * b[12 + column];
		}
	}
	memcpy(result, product, sizeof product);
}
