//== in front
#include "four_floats.h"
//== pitch_find_candidates
		for (lag = lag_low; lag <= lag_high; lag += 4)
			four_store(values + lag, correlate_four_lags(work, lag, count));
//== pitch_find_candidates, piece 2
		for (lag = lag_low; lag <= lag_high; lag++)
		{
			double sum = 0.0;

			for (i = 0; i < count - lag; i++)
				sum += (double)work[i] * work[i + lag];
			values[lag] = (float)sum;
		}
//== pitch_find_candidates, piece 3
			{
				double sum = 0.0;

				for (j = 0; j < compared; j++)
					sum += (double)samples[early_start + j] * samples[early_start + lag + j];
				product_sum = (float)sum;
			}
