// Chat codec: the 12 spectrum parameters become numbers (spectrum_quantize) and come back (spectrum_dequantize): vector quantization. They
// are taken in six pairs. After the first, each is predicted from those before it. The first four pairs have a code book with two stages, see
// chat_pair_codes.c. The last two pairs have a small book with one stage.
// @flags /O2 /QIf
#include "chat_codec.h"

#define k_voiced_enough 0.8f              // above it the tables for voiced frames are used
#define k_tried_pairs 2                   // of the first table, see pair_quantize
#define k_spectrum_pairs (k_chat_codec_order / 2)
#define k_two_stage_pairs 4               // the first ones; the others have g_small_code_books

extern const float g_voiced_mean[k_chat_codec_order], g_unvoiced_mean[k_chat_codec_order];
extern const float *const g_voiced_predictors[k_spectrum_pairs];          // matrices with two rows
extern const float *const g_unvoiced_predictors[k_spectrum_pairs];
extern const s_pair_code_book g_voiced_code_book, g_unvoiced_code_book, g_code_book_2, g_code_book_3, g_code_book_4;
extern const s_small_code_book *const g_small_code_books[k_spectrum_pairs - k_two_stage_pairs];

// The tables for a frame: mean, predictors and the code books of the first four pairs. All but the last three books depend on its
// voicing.
#define CHOOSE_TABLES(voicing) \
	if (voicing > k_voiced_enough) \
	{ \
		mean = g_voiced_mean; \
		predictors = g_voiced_predictors; \
		books[0] = &g_voiced_code_book; \
	} \
	else \
	{ \
		mean = g_unvoiced_mean; \
		predictors = g_unvoiced_predictors; \
		books[0] = &g_unvoiced_code_book; \
	} \
	books[1] = &g_code_book_2; \
	books[2] = &g_code_book_3; \
	books[3] = &g_code_book_4;

// Adds the prediction to pair `k` and goes on to the next one: the last step for each pair in both functions, so that the encoder predicts
// from the same values as the decoder.
#define ADD_PREDICTION \
	for (i = 0; i < 2; i++) \
	{ \
		residual[n] += prediction[i]; \
		n++; \
	}

// Multiplies a matrix of `rows` rows by a vector of `columns` values.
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

// Encodes the 12 spectrum parameters in six pairs. After subtracting the means, it predicts each pair from the earlier
// pairs as the decoder reconstructs them. It looks up only the difference from the prediction in a code book.
// `codes` gets two numbers per pair. The second number is zero for the last two pairs. After the means go back in,
// `spectrum` holds the values the decoder gets. `count` is always 12.
// @retail 0x347bf0
void spectrum_quantize(float *spectrum, int *codes, int count, float voicing)
{
	const s_pair_code_book *books[k_two_stage_pairs];
	const float *const *predictors;
	const float *mean;
	float residual[k_chat_codec_order];
	float prediction[2];
	int i, n, k;

	CHOOSE_TABLES(voicing)
	for (i = 0; i < count; i++)
		residual[i] = spectrum[i] - (double)mean[i];
	n = 0;
	for (k = 0; k < k_spectrum_pairs; k++)
	{
		matrix_multiply(predictors[k], residual, n, prediction, 2);
		for (i = 0; i < 2; i++)
			residual[n + i] -= prediction[i];
		if (k < k_two_stage_pairs)
			pair_quantize(&codes[n], &residual[n], k_tried_pairs, books[k]->count, books[k]->pairs, books[k]->rotations, books[k]->count_2,
				books[k]->pairs_2, books[k]->special_pairs_2,
				books[k]->special_count, books[k]->specials);
		else
		{
			codes[n] = pair_find_nearest(&residual[n], g_small_code_books[k - k_two_stage_pairs]->values,
				g_small_code_books[k - k_two_stage_pairs]->count);
			codes[n + 1] = 0;
			pair_get(codes[n], g_small_code_books[k - k_two_stage_pairs]->values, g_small_code_books[k - k_two_stage_pairs]->count,
				&residual[n]);
		}
		ADD_PREDICTION
	}
	for (i = 0; i < count; i++)
		spectrum[i] = residual[i] + mean[i];
}

// Reconstructs 12 spectrum parameters in pairs, using voicing to select the predictors and the first code book.
// @retail 0x347eb0
void spectrum_dequantize(int *codes, float *spectrum, int count, float voicing)
{
	const float *mean;
	const float *const *predictors;
	const s_pair_code_book *books[k_two_stage_pairs];
	float residual[k_chat_codec_order];
	float prediction[2];
	int i, k, n;

	CHOOSE_TABLES(voicing)
	n = 0;
	// pair by pair: its rest from the code books, plus what the pairs before it let one expect; the means come last
	for (k = 0; k < k_spectrum_pairs; k++)
	{
		if (k < k_two_stage_pairs)
			pair_dequantize(&codes[n], &residual[n], books[k]->count, books[k]->pairs, books[k]->rotations, books[k]->count_2,
				books[k]->pairs_2, books[k]->special_pairs_2,
				books[k]->special_count, books[k]->specials);
		else
			pair_get(codes[n], g_small_code_books[k - k_two_stage_pairs]->values, g_small_code_books[k - k_two_stage_pairs]->count,
				&residual[n]);
		matrix_multiply(predictors[k], residual, n, prediction, 2);
		ADD_PREDICTION
	}
	for (i = 0; i < count; i++)
		spectrum[i] = residual[i] + mean[i];
}
