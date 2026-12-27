// Chat codec: vector quantization of the spectrum. The 12 values are taken in six pairs, each predicted from those before it. The first four
// pairs have a code book with two stages: the second one works on what the first left over, turned by an angle that belongs to the first
// number. The last two pairs have a small book with one stage.
// @flags /O2 /QIf
#include "chat_codec.h"

#define k_voiced_enough 0.8f              // above it the tables for voiced frames are used

extern const float g_voiced_mean[12], g_unvoiced_mean[12];
extern const float *const g_voiced_predictors[6];          // matrices with two rows
extern const float *const g_unvoiced_predictors[6];
extern const s_pair_code_book g_voiced_code_book, g_unvoiced_code_book, g_code_book_2, g_code_book_3, g_code_book_4;
extern const s_small_code_book *const g_small_code_books[2];

// Multiplies a matrix of `rows` rows with a vector.
// @retail 0x347b10
static void matrix_multiply(const float *matrix, const float *vector, int columns, float *out, int rows)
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

// Quantizes the 12 spectrum parameters in six pairs. Each pair is first predicted from those before it, and only the difference
// is searched in a code book. `spectrum` is then what the decoder will have.
// @retail 0x347bf0
void spectrum_quantize(float *spectrum, int *codes, int count, float voicing)
{
	const s_pair_code_book *books[4];
	const float *const *predictors;
	const float *mean;
	float residual[12];
	float prediction[2];
	int i, n, k;

	if (voicing > k_voiced_enough)
	{
		mean = g_voiced_mean;
		predictors = g_voiced_predictors;
		books[0] = &g_voiced_code_book;
	}
	else
	{
		mean = g_unvoiced_mean;
		predictors = g_unvoiced_predictors;
		books[0] = &g_unvoiced_code_book;
	}
	books[1] = &g_code_book_2;
	books[2] = &g_code_book_3;
	books[3] = &g_code_book_4;
	for (i = 0; i < count; i++)
		residual[i] = spectrum[i] - (double)mean[i];
	n = 0;
	for (k = 0; k < 6; k++)
	{
		matrix_multiply(predictors[k], residual, n, prediction, 2);
		for (i = 0; i < 2; i++)
			residual[n + i] -= prediction[i];
		if (k < 4)
			pair_quantize(&codes[n], &residual[n], 2, books[k]->count, books[k]->pairs, books[k]->rotations, books[k]->count_2,
				books[k]->pairs_2, books[k]->special_pairs_2,
				books[k]->special_count, books[k]->specials);
		else
		{
			codes[n] = pair_find_nearest(&residual[n], g_small_code_books[k - 4]->values, g_small_code_books[k - 4]->count);
			codes[n + 1] = 0;
			pair_get(codes[n], g_small_code_books[k - 4]->values, g_small_code_books[k - 4]->count, &residual[n]);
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

// Turns the numbers of spectrum_quantize back into the 12 spectrum parameters.
// @retail 0x347eb0
void spectrum_dequantize(int *codes, float *spectrum, int count, float voicing)
{
	const float *mean;
	const float *const *predictors;
	const s_pair_code_book *books[4];
	float residual[12];
	float prediction[2];
	int i, k, n;

	if (voicing > k_voiced_enough)
	{
		mean = g_voiced_mean;
		predictors = g_voiced_predictors;
		books[0] = &g_voiced_code_book;
	}
	else
	{
		mean = g_unvoiced_mean;
		predictors = g_unvoiced_predictors;
		books[0] = &g_unvoiced_code_book;
	}
	books[1] = &g_code_book_2;
	books[2] = &g_code_book_3;
	books[3] = &g_code_book_4;
	n = 0;
	for (k = 0; k < 6; k++)
	{
		if (k < 4)
			pair_dequantize(&codes[n], &residual[n], books[k]->count, books[k]->pairs, books[k]->rotations, books[k]->count_2,
				books[k]->pairs_2, books[k]->special_pairs_2,
				books[k]->special_count, books[k]->specials);
		else
			pair_get(codes[n], g_small_code_books[k - 4]->values, g_small_code_books[k - 4]->count, &residual[n]);
		matrix_multiply(predictors[k], residual, n, prediction, 2);
		for (i = 0; i < 2; i++)
		{
			residual[n] += prediction[i];
			n++;
		}
	}
	for (i = 0; i < count; i++)
		spectrum[i] = residual[i] + mean[i];
}
