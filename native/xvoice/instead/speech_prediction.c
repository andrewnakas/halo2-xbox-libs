//== in front
#include "four_floats.h"
//== autocorrelate_windowed
		int i;

		if (sample_count <= 0)
			return;
		for (i = 0; i < sample_count; i++)
			work[i] = (float)(samples[i] * window[i]);
		work[sample_count] = work[sample_count + 1] = work[sample_count + 2] = 0.0f;
//== autocorrelate_windowed, piece 2
		int i;

		if (sample_count <= 0)
			return;
		for (i = 0; i < sample_count; i++)
			work[i] = (float)(samples[i] * window[i]);
//== autocorrelate_windowed, piece 3
		int lag;

		for (lag = 0; lag < lag_count; lag += 4)
			four_store(correlation + lag, correlate_four_lags(work, lag, sample_count));
//== autocorrelate_windowed, piece 4
		int lag, i;

		for (lag = 0; lag < lag_count; lag++)
		{
			double sum = 0.0;

			for (i = sample_count - lag - 1; i >= 0; i--)
				sum += (double)work[i] * work[i + lag];
			correlation[lag] = (float)sum;
		}
//== autocorrelate_windowed, piece 5
	{
		int lag;

		for (lag = 0; lag < lag_count; lag++)
			correlation[lag] = (float)(correlation[lag] * lag_window[lag]);
	}
