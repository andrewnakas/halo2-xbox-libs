//== in front
#include "four_floats.h"

// The part of a distance that one coefficient has: weight * (sum so far + offset + gain * entry - target)^2, on the processor's stack of floats.
#define TERM(k) \
	((((double)sum[k] + *stage_offset) + (double)entry[k] * *gain - target[k]) * (((double)sum[k] + *stage_offset) + (double)entry[k] * *gain - target[k]) \
		* weights[k])

// The parts of four coefficients, with SSE.
static inline four four_terms(const float *sum, const float *entry, const float *target, const float *weights, float gain, float offset)
{
	four v = four_load(sum) + four_times(offset);

	v += four_load(entry) * four_times(gain);
	v -= four_load(target);
	return v * v * four_load(weights);
}
#define FOUR_TERMS(k) four_terms(sum + (k), entry + (k), target + (k), weights + (k), *gain, *stage_offset)
//== #define ADD_TERMS_X87
//== #define FIRST_TERM_AND_FOUR
//== lsf_weights
	for (i = 0; i < order; i++)
	{
		double twice = (double)lsf[i] + lsf[i], angle = twice, real = 1.0, imaginary = 0.0;
		int k;

		for (k = 0; k < order; k++, angle += twice)
		{
			double place = angle * scale, rest, cosine, sine;
			const float *row;

			table_index = (int)lrint(place);
			rest = place - table_index;
			row = g_sine + (table_index & 0x1ff);
			cosine = (row[0x100] * (1.0 - rest) + row[0x101] * rest) * lpc[k];
			sine = (row[0] * (1.0 - rest) + row[1] * rest) * lpc[k];
			if (table_index & 0x200)
			{
				real -= cosine;
				imaginary += sine;
			}
			else
			{
				real += cosine;
				imaginary -= sine;
			}
		}
		weights[i] = (float)(imaginary * imaginary + real * real);
	}
//== vector_quantize_stages
				if (sse && order == 5)
					distance = (float)(TERM(0) + four_sum(FOUR_TERMS(1)));
				else if (sse && order == 6)
					distance = (float)(TERM(0) + TERM(1) + four_sum(FOUR_TERMS(2)));
				else if (sse && order == 10)
					distance = (float)(TERM(0) + TERM(1) + four_sum(FOUR_TERMS(2) + FOUR_TERMS(6)));
				else if (sse && order % 4 == 0)
				{
					four squares = four_times(0.0f);

					for (j = 0; j < order; j += 4)
						squares += FOUR_TERMS(j);
					distance = four_sum(squares);
				}
				else
				{
					double squares = 0.0;

					for (j = order - 1; j >= 0; j--)
						squares += TERM(j);
					distance = (float)squares;
				}
//== vector_quantize_stages, piece 2
				if (distance < best_distances[k_paths - 1])
				{
					int place = k_paths - 1;

					for (; place > 0 && distance < best_distances[place - 1]; place--)
					{
						best_distances[place] = best_distances[place - 1];
						for (j = 0; j <= stage; j++)
							paths[place][j] = paths[place - 1][j];
					}
					best_distances[place] = distance;
					for (j = 0; j < stage; j++)
						paths[place][j] = old_paths[path][j];
					paths[place][stage] = entry_index;
				}
