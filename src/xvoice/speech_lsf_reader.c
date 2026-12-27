// Reads line spectral frequencies: the decoder's side of speech_lsf_quantizer.c. decoder_read_lsf (speech_decode_frame.c) calls it.
// @flags /O1 /Oi
// @symbol _g_lsf_16_high_sizes 0x42d4b8
// @symbol _g_lsf_16_high_stages 0x42d4bc
// @symbol _g_lsf_16_high_widths 0x42d4b4
// @symbol _g_lsf_16_low_stages 0x42d4d8
// @symbol _g_lsf_16_middle_stages 0x42d4d8
// @symbol _g_pair_16_high_sizes 0x42d4b8
// @symbol _g_pair_16_high_stages 0x42d4bc
// @symbol _g_pair_16_high_widths 0x42d4b4
// @symbol _g_pair_16_low_sizes 0x42d4b8
// @symbol _g_pair_16_low_stages 0x42d4bc
// @symbol _g_pair_16_low_widths 0x42d4b4
// @symbol _g_pair_16_middle_sizes 0x42d4b8
// @symbol _g_pair_16_middle_stages 0x42d4bc
// @symbol _g_pair_16_middle_widths 0x42d4b4
#include "wmav_lib.h"

void bits_get_numbers(const byte *data, int *position, int size, word *out, short low, short high, int count);

// Mixtures of the last superframe and this one: shares of the former in the first and in the second frame, with scale and offset
extern const float g_mixture_scale_22k, g_mixture_offset_22k, g_mixture_scale_16k, g_mixture_offset_16k, g_mixture_scale_11k,
	g_mixture_offset_11k, g_mixture_scale_8k, g_mixture_offset_8k;
extern const word g_mixtures_22k[], g_mixtures_16k[], g_mixtures_11k[], g_mixtures_8k[];
extern const word g_lsf_mixture_width;
extern const int g_lsf_mixture_count;
extern const int g_pair_16_middle_start, g_pair_16_high_start, g_pair_16_low_length, g_pair_16_middle_length, g_pair_16_high_length,
	g_lsf_16_middle_start, g_lsf_16_high_start, g_lsf_16_low_length, g_lsf_16_middle_length, g_lsf_16_high_length;

// Multi-stage code books: bits of the indices, stages, entries of each stage, gains and offsets, vectors
// (low, middle, high: the parts of 16 coefficients; pair: what the mixture misses in the first two frames. The linker folded constants with
// equal contents, so some names stand for one address, and the compiler must not know it)
extern const word g_lsf_16_high_widths[], g_pair_16_low_widths[], g_pair_16_middle_widths[], g_pair_16_high_widths[], g_lsf_16_middle_widths[],
	g_lsf_16_low_widths[], g_pair_10_widths[], g_lsf_10_widths[];
extern const int g_lsf_16_high_stages, g_pair_16_low_stages, g_pair_16_middle_stages, g_pair_16_high_stages, g_lsf_16_low_stages,
	g_lsf_16_middle_stages, g_pair_10_stages, g_lsf_10_stages;
extern const int g_lsf_16_high_sizes[], g_pair_16_low_sizes[], g_pair_16_middle_sizes[], g_pair_16_high_sizes[], g_lsf_16_middle_sizes[],
	g_lsf_16_low_sizes[], g_pair_10_sizes[], g_lsf_10_sizes[];
extern const float g_pair_16_high_offsets[], g_pair_16_high_gains[], g_pair_16_middle_offsets[], g_pair_16_middle_gains[],
	g_pair_16_low_offsets[], g_pair_16_low_gains[], g_pair_10_offsets[], g_pair_10_gains[];
extern const float g_lsf_16_high_offsets[], g_lsf_16_high_gains[], g_lsf_16_middle_offsets[], g_lsf_16_middle_gains[], g_lsf_16_low_offsets[],
	g_lsf_16_low_gains[], g_lsf_10_offsets[], g_lsf_10_gains[];
extern const byte g_lsf_16_high_vectors[], g_lsf_16_middle_vectors[], g_lsf_16_low_vectors[], g_lsf_10_vectors[], g_pair_16_high_vectors[],
	g_pair_16_middle_vectors[], g_pair_16_low_vectors[], g_pair_10_vectors[];

// Adds up the vectors of a multi-stage quantiser.
// @retail 0x35234d
void vector_dequantize_stages(float *out, const byte *codebook, int stages, const int *sizes, const word *indices, int order, const float *gains,
	const float *offsets)
{
	const byte *vectors;
	short i, j;

	for (i = 0; i < order; i++)
		out[i] = 0.0f;
	vectors = codebook;
	for (i = 0; i < stages; i++)
	{
		if (i > 0)
			vectors += sizes[i - 1] * order;
		for (j = 0; j < order; j++)
			out[j] += vectors[indices[i] * order + j] * gains[i] + offsets[i];
	}
}

// Reads the line spectral frequencies of one frame, order 10, without their mean. As in all four readers the bits must be there:
// decoder_read_lsf has made sure of that. k_wmav_fail if the tables do not have the stages it is made for.
// @retail 0x351514
HRESULT lsf_read_10(const byte *data, int *position, float *lsf)
{
	word indices[4];
	int end = *position;
	short i;

	if (g_lsf_10_stages != 4)
		return k_wmav_fail;
	for (i = 0; i < g_lsf_10_stages; i++)
	{
		end += g_lsf_10_widths[i];
		bits_get_numbers(data, position, end, &indices[i], 0, (short)(g_lsf_10_sizes[i] - 1), 1);
	}
	vector_dequantize_stages(lsf, g_lsf_10_vectors, g_lsf_10_stages, g_lsf_10_sizes, indices, 10, g_lsf_10_gains, g_lsf_10_offsets);
	return k_wmav_ok;
}

// Reads the line spectral frequencies of one frame, order 16, in three parts. k_wmav_fail if the tables have too many stages.
// @retail 0x35159d
HRESULT lsf_read_16(const byte *data, int *position, float *lsf)
{
	word indices[6];
	int end = *position;
	short i;
	int first_index;

	if (g_lsf_16_low_stages + g_lsf_16_middle_stages + g_lsf_16_high_stages > 5)
		return k_wmav_fail;
	for (i = 0; i < g_lsf_16_low_stages; i++)
	{
		end += g_lsf_16_low_widths[i];
		bits_get_numbers(data, position, end, &indices[i], 0, (short)(g_lsf_16_low_sizes[i] - 1), 1);
	}
	first_index = g_lsf_16_low_stages;
	for (i = 0; i < g_lsf_16_middle_stages; i++)
	{
		end += g_lsf_16_middle_widths[i];
		bits_get_numbers(data, position, end, &indices[first_index + i], 0, (short)(g_lsf_16_middle_sizes[i] - 1), 1);
	}
	first_index += g_lsf_16_middle_stages;
	for (i = 0; i < g_lsf_16_high_stages; i++)
	{
		end += g_lsf_16_high_widths[i];
		bits_get_numbers(data, position, end, &indices[first_index + i], 0, (short)(g_lsf_16_high_sizes[i] - 1), 1);
	}
	vector_dequantize_stages(lsf, g_lsf_16_low_vectors, g_lsf_16_low_stages, g_lsf_16_low_sizes, indices, g_lsf_16_low_length, g_lsf_16_low_gains, g_lsf_16_low_offsets);
	first_index = g_lsf_16_low_stages;
	vector_dequantize_stages(lsf + g_lsf_16_middle_start, g_lsf_16_middle_vectors, g_lsf_16_middle_stages, g_lsf_16_middle_sizes, &indices[first_index],
			g_lsf_16_middle_length, g_lsf_16_middle_gains, g_lsf_16_middle_offsets);
	first_index += g_lsf_16_middle_stages;
	vector_dequantize_stages(lsf + g_lsf_16_high_start, g_lsf_16_high_vectors, g_lsf_16_high_stages, g_lsf_16_high_sizes, &indices[first_index],
			g_lsf_16_high_length, g_lsf_16_high_gains, g_lsf_16_high_offsets);
	return k_wmav_ok;
}

// Reads the line spectral frequencies of the first two frames of a superframe, order 10: `out` is a mixture of the last superframe's
// (`previous`) and of this one's last frame (`lsf`), one frame after the other, `residual` what that misses, both frames in turn.
// `rate_index` is 0 for 8000 Hz, 1 for 11025. k_wmav_fail if the tables do not have the stages it is made for.
// @retail 0x351762
HRESULT lsf_read_pair_10(const byte *data, int *position, const float *lsf, const float *previous, float *out, float *residual, short rate_index)
{
	word indices[4];
	int end = *position;
	short i;
	float first_share, second_share;

	if (g_pair_10_stages + 1 != 4)
		return k_wmav_fail;
	end += g_lsf_mixture_width;
	bits_get_numbers(data, position, end, &indices[0], 0, (short)(g_lsf_mixture_count - 1), 1);
	for (i = 0; i < g_pair_10_stages; i++)
	{
		end += g_pair_10_widths[i];
		bits_get_numbers(data, position, end, &indices[i + 1], 0, (short)(g_pair_10_sizes[i] - 1), 1);
	}
	// The casts to double are for the compiler, here and in lsf_read_pair_16.
	for (i = 0; i < 10; i++)
	{
		if (rate_index == 0)
		{
			first_share = g_mixtures_8k[(short)indices[0] * 20 + i] * g_mixture_scale_8k + (double)g_mixture_offset_8k;
			second_share = g_mixtures_8k[(short)indices[0] * 20 + 10 + i] * g_mixture_scale_8k + (double)g_mixture_offset_8k;
		}
		else
		{
			first_share = g_mixtures_11k[(short)indices[0] * 20 + i] * g_mixture_scale_11k + (double)g_mixture_offset_11k;
			second_share = g_mixtures_11k[(short)indices[0] * 20 + 10 + i] * g_mixture_scale_11k + (double)g_mixture_offset_11k;
		}
		out[i] = (1.0f - first_share) * lsf[i] + first_share * previous[i];
		out[i + 10] = (1.0f - second_share) * lsf[i] + second_share * previous[i];
	}
	vector_dequantize_stages(residual, g_pair_10_vectors, g_pair_10_stages, g_pair_10_sizes, &indices[1], 20, g_pair_10_gains, g_pair_10_offsets);
	return k_wmav_ok;
}

// The same as lsf_read_pair_10 for order 16, in three parts; `rate_index` is 0 for 16000 Hz, 1 for 22050. k_wmav_fail if the tables have
// too many stages; as in the original it lets four pass, but there is only room for three behind the index of the mixture.
// @retail 0x3518d8
HRESULT lsf_read_pair_16(const byte *data, int *position, const float *lsf, const float *previous, float *out, float *residual, short rate_index)
{
	word indices[4];
	int end = *position;
	short i;
	int first_index;
	float first_share, second_share;

	if (g_pair_16_low_stages + g_pair_16_middle_stages + g_pair_16_high_stages > 4)
		return k_wmav_fail;
	first_index = 1;
	end += g_lsf_mixture_width;
	bits_get_numbers(data, position, end, &indices[0], 0, (short)(g_lsf_mixture_count - 1), 1);
	for (i = 0; i < g_pair_16_low_stages; i++)
	{
		end += g_pair_16_low_widths[i];
		bits_get_numbers(data, position, end, &indices[first_index + i], 0, (short)(g_pair_16_low_sizes[i] - 1), 1);
	}
	first_index += g_pair_16_low_stages;
	for (i = 0; i < g_pair_16_middle_stages; i++)
	{
		end += g_pair_16_middle_widths[i];
		bits_get_numbers(data, position, end, &indices[first_index + i], 0, (short)(g_pair_16_middle_sizes[i] - 1), 1);
	}
	first_index += g_pair_16_middle_stages;
	for (i = 0; i < g_pair_16_high_stages; i++)
	{
		end += g_pair_16_high_widths[i];
		bits_get_numbers(data, position, end, &indices[first_index + i], 0, (short)(g_pair_16_high_sizes[i] - 1), 1);
	}
	for (i = 0; i < 16; i++)
	{
		if (rate_index == 0)
		{
			first_share = g_mixtures_16k[(short)indices[0] * 32 + i] * g_mixture_scale_16k + (double)g_mixture_offset_16k;
			second_share = g_mixtures_16k[(short)indices[0] * 32 + 16 + i] * g_mixture_scale_16k + (double)g_mixture_offset_16k;
		}
		else
		{
			first_share = g_mixtures_22k[(short)indices[0] * 32 + i] * g_mixture_scale_22k + (double)g_mixture_offset_22k;
			second_share = g_mixtures_22k[(short)indices[0] * 32 + 16 + i] * g_mixture_scale_22k + (double)g_mixture_offset_22k;
		}
		out[i] = (1.0f - first_share) * lsf[i] + first_share * previous[i];
		out[i + 16] = (1.0f - second_share) * lsf[i] + second_share * previous[i];
	}
	first_index = 1;
	vector_dequantize_stages(residual, g_pair_16_low_vectors, g_pair_16_low_stages, g_pair_16_low_sizes, &indices[first_index], g_pair_16_low_length,
			g_pair_16_low_gains, g_pair_16_low_offsets);
	first_index += g_pair_16_low_stages;
	vector_dequantize_stages(residual + g_pair_16_middle_start, g_pair_16_middle_vectors, g_pair_16_middle_stages, g_pair_16_middle_sizes,
			&indices[first_index], g_pair_16_middle_length, g_pair_16_middle_gains, g_pair_16_middle_offsets);
	first_index += g_pair_16_middle_stages;
	vector_dequantize_stages(residual + g_pair_16_high_start, g_pair_16_high_vectors, g_pair_16_high_stages, g_pair_16_high_sizes, &indices[first_index],
			g_pair_16_high_length, g_pair_16_high_gains, g_pair_16_high_offsets);
	return k_wmav_ok;
}
