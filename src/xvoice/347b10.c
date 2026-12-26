// Low-rate speech codec: vector quantization of the spectrum, 12 values in 6 stages of two values, each predicted from those before it.
// @flags /O2 /QIf
#include "nelly_lib.h"

typedef struct { int count; const float *a, *b; int count_2; const float *a_2, *b_2; int field_18; const byte *field_1c; } s_codebook;
typedef struct { int count; const float *values; } s_small_codebook;

void RS2StageVQ2Enc(int *codes, float *values, int, int, const float *, const float *, int, const float *, const float *, int, const byte *);
void RS2StageVQ2Dec(int *codes, float *values, int, const float *, const float *, int, const float *, const float *, int, const byte *);
int Dim2VectorQuantize(const float *values, const float *table, int count);
void Dim2VectorLUT(int code, const float *table, int count, float *values);

extern const float data_42b4c0[12], data_42b4f0[12];     // means
extern const float *const data_464454[6];                // predictors: matrices of two rows
extern const float *const data_46446c[6];
extern const s_codebook data_42bb2c, data_42bf7c, data_42c2d8, data_42c5ac, data_42c840;
extern const s_small_codebook *const data_464484[2];

static void function_347b10(const float *matrix, const float *vector, int columns, float *out, int rows)
{
	int i, j;
	float sum;

	for (i = 0; i < rows; i++)
	{
		const float *row = matrix + i * columns;

		sum = 0.0f;
		for (j = 0; j < columns; j++)
			sum += row[j] * vector[j];
		out[i] = sum;
	}
}

void NellyMSVQEncPred(float *spectrum, int *codes, int count, float voicing)
{
	const s_codebook *books[4];
	const float *const *predictors;
	const float *mean;
	float residual[12];
	float prediction[2];
	int i, n, k;

	if (voicing > 0.8f)
	{
		mean = data_42b4c0;
		predictors = data_464454;
		books[0] = &data_42bb2c;
	}
	else
	{
		mean = data_42b4f0;
		predictors = data_46446c;
		books[0] = &data_42bf7c;
	}
	books[1] = &data_42c2d8;
	books[2] = &data_42c5ac;
	books[3] = &data_42c840;
	for (i = 0; i < count; i++)
		residual[i] = spectrum[i] - (double)mean[i];
	n = 0;
	for (k = 0; k < 6; k++)
	{
		function_347b10(predictors[k], residual, n, prediction, 2);
		for (i = 0; i < 2; i++)
			residual[n + i] -= prediction[i];
		if (k < 4)
			RS2StageVQ2Enc(&codes[n], &residual[n], 2, books[k]->count, books[k]->a, books[k]->b, books[k]->count_2, books[k]->a_2, books[k]->b_2,
				books[k]->field_18, books[k]->field_1c);
		else
		{
			codes[n] = Dim2VectorQuantize(&residual[n], data_464484[k - 4]->values, data_464484[k - 4]->count);
			codes[n + 1] = 0;
			Dim2VectorLUT(codes[n], data_464484[k - 4]->values, data_464484[k - 4]->count, &residual[n]);
		}
		for (i = 0; i < 2; i++)
		{
			residual[n] += prediction[i];
			n++;
		}
	}
	for (i = 0; i < count; i++)
		spectrum[i] = residual[i] + mean[i];
}

void NellyMSVQDecPred(int *codes, float *spectrum, int count, float voicing)
{
	const float *mean;
	const float *const *predictors;
	const s_codebook *books[4];
	float residual[12];
	float prediction[2];
	int i, k, n;

	if (voicing > 0.8f)
	{
		mean = data_42b4c0;
		predictors = data_464454;
		books[0] = &data_42bb2c;
	}
	else
	{
		mean = data_42b4f0;
		predictors = data_46446c;
		books[0] = &data_42bf7c;
	}
	books[1] = &data_42c2d8;
	books[2] = &data_42c5ac;
	books[3] = &data_42c840;
	n = 0;
	for (k = 0; k < 6; k++)
	{
		if (k < 4)
			RS2StageVQ2Dec(&codes[n], &residual[n], books[k]->count, books[k]->a, books[k]->b, books[k]->count_2, books[k]->a_2, books[k]->b_2,
				books[k]->field_18, books[k]->field_1c);
		else
			Dim2VectorLUT(codes[n], data_464484[k - 4]->values, data_464484[k - 4]->count, &residual[n]);
		function_347b10(predictors[k], residual, n, prediction, 2);
		for (i = 0; i < 2; i++)
		{
			residual[n] += prediction[i];
			n++;
		}
	}
	for (i = 0; i < count; i++)
		spectrum[i] = residual[i] + mean[i];
}
