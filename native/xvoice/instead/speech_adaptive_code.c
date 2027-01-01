//== in front
#include "four_floats.h"
//== #define MAKE_SAMPLES_SSE
// Makes the samples from number i on: each goes to `samples` and to `output`.
#define MAKE_SAMPLES_SSE(next) \
	for (; i < count; i++) \
		output[i] = samples[i] = filter_16(samples + i - whole - k_taps_before, filter);
//== #define FILTER_NEXT_LAG_X87
#define FILTER_NEXT_LAG_X87(now, last) \
	{ \
		float first = excitation[-i]; \
		double squares = (double)first * first, products = (double)first * target[0]; \
		int k; \
\
		now[0] = first; \
		for (k = 1; k < count; k++) \
		{ \
			double v = (double)first * filter[k] + last[k - 1]; \
\
			now[k] = (float)v; \
			products += v * target[k]; \
			squares += v * v; \
		} \
		cross = (float)products; \
		energy = (float)squares; \
	}
//== adaptive_code_decode
			float *samples = excitation;

			i = 0;
//== adaptive_code_store
			float *samples = history;
//== adaptive_code_store, piece 2
//== excitation_interpolate
		for (i = -longest; i < count - shortest; i++)
			output[i] = filter_16(excitation + i - k_taps_before, filter);
//== lag_search_range
			filter_next(filtered_now, filtered_last, filter, target, excitation[-i], count, &energy, &cross);
