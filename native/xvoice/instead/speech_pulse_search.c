//== in front
#include "four_floats.h"
//== tracks_search
		// Each group of four places begins with the products that not all four have, and ends with the others.
		int n, k;

		for (n = 0; n < quarter; n++)
		{
			const float *h = impulse, *t = target + count - 4 * (n + 1);
			float *to = filtered + count - 4 * (n + 1);
			four sums;

			to[0] = (float)((double)h[0] * t[0] + ((double)h[1] * t[1] + ((double)h[2] * t[2] + (double)h[3] * t[3])));
			to[1] = (float)((double)h[0] * t[1] + ((double)h[1] * t[2] + (double)h[2] * t[3]));
			to[2] = (float)((double)h[0] * t[2] + (double)h[1] * t[3]);
			to[3] = (float)((double)h[0] * t[3]);
			sums = four_load(to);
			for (k = 1; k <= 4 * n; k++)
			{
				four turned = { h[k + 3], h[k + 2], h[k + 1], h[k] };

				sums += turned * four_times(t[k + 3]);
			}
			four_store(to, sums);
		}
//== tracks_search, piece 2
	{
		int apart, k;

		for (apart = 1; apart < count; apart++)
		{
			double sum = 0.0;

			for (k = 0; k < count - apart; k++)
			{
				int row = count - 1 - k, column = row - apart;

				sum += (double)impulse[k] * impulse[k + apart];
				matrix[row * k_most_part + column] = matrix[column * k_most_part + row] = (float)sum;
			}
		}
	}
