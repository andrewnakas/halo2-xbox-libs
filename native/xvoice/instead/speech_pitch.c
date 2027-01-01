//== in front
#include "four_floats.h"
//== #define CORRELATE_FOUR_LAGS_AT_ONCE
#define CORRELATE_FOUR_LAGS_AT_ONCE \
		for (lag = lag_low; lag <= lag_high; lag += 4) \
			four_store(values + lag, correlate_four_lags(work, lag, count));
//== #define CORRELATE_LAG_BY_LAG
#define CORRELATE_LAG_BY_LAG \
		for (lag = lag_low; lag <= lag_high; lag++) \
		{ \
			double sum = 0.0; \
 \
			for (i = 0; i < count - lag; i++) \
				sum += (double)work[i] * work[i + lag]; \
			values[lag] = (float)sum; \
		}
//== #define MULTIPLY_PIECES
#define MULTIPLY_PIECES \
			{ \
				double sum = 0.0; \
 \
				for (j = 0; j < compared; j++) \
					sum += (double)samples[early_start + j] * samples[early_start + lag + j]; \
				product_sum = (float)sum; \
			}
