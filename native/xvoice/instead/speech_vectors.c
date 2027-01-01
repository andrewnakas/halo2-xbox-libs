//== in front
#include "four_floats.h"
//== convolve_start
		// Each group of four sums begins with the products of the last four values of `a` that it needs, and ends with those of the earlier ones.
		int n, k;

		for (n = 0; n < fours; n++, to += 4)
		{
			const float *last = a + 4 * n;
			four sums;

			to[0] = (float)((double)b[0] * last[0]);
			to[1] = (float)((double)b[0] * last[1] + (double)b[1] * last[0]);
			to[2] = (float)((double)b[0] * last[2] + ((double)b[1] * last[1] + (double)b[2] * last[0]));
			to[3] = (float)((double)b[0] * last[3] + ((double)b[1] * last[2] + ((double)b[2] * last[1] + (double)b[3] * last[0])));
			sums = four_load(to);
			for (k = 1; k <= 4 * n; k++)
				sums += four_load(b + k) * four_times(last[-k]);
			four_store(to, sums);
		}
