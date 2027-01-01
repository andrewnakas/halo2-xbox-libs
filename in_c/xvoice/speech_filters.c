// The two filters of the speech codec: synthesis_filter turns excitation into speech, prediction_filter turns speech into what the prediction leaves
// of it. With the same coefficients and the same speech in the history each undoes what the other does, but for rounding.
//
// The C version of the assembly in src/xvoice/speech_filters.c.
#include "codecs.h"

// Synthesizes four samples. Coefficients 3 and up use only earlier groups, so their products accumulate in floats.
// The first three coefficients mix in new outputs in double precision. Only the next sample in the same group uses an unrounded output.
// For older outputs, read back the float stored in `to`.
static void synthesize_four(float *to, const float *from, const float *filter, int order)
{
	double first = filter[0], second = filter[1], third = filter[2], sample[3], last;
	float input[4];
	int i, j;

	for (i = 0; i < 4; i++)
	{
		input[i] = from[i];
		for (j = order - 1; j >= 3; j--)
		{
			input[i] -= to[i - 1 - j] * filter[j];
		}
	}
	sample[0] = input[0] - (to[-3] * third + to[-2] * second + to[-1] * first);
	sample[1] = input[1] - (to[-2] * third + to[-1] * second) - sample[0] * first;
	to[0] = (float)sample[0];
	sample[2] = input[2] - to[-1] * third - to[0] * second - sample[1] * first;
	to[1] = (float)sample[1];
	last = input[3] - sample[2] * first - to[1] * second - to[0] * third;
	to[2] = (float)sample[2];
	to[3] = (float)last;
}

// Synthesizes speech by subtracting the weighted previous outputs from each input. Input and output may coincide.
// Reserve `order` floats before `to` for previous outputs. With `load`, copy them from history first. With `save`, write back
// the last `order` outputs, including earlier ones for a short block. history[0] is newest. Order zero writes nothing.
// Stands for synthesis_filter (0x342966). With SSE the original processes orders 10 and 16 four samples at a time.
// Pass a positive count divisible by four for those orders. This version also handles a partial group.
// Without SSE the original processes one sample at a time, as here for other orders. The last bits can differ.
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save)
{
	int i = 0, j;

	if (order == 0)
	{
		return;
	}
	if (load)
	{
		for (j = 0; j < order; j++)
		{
			to[-1 - j] = history[j];
		}
	}
	if (order == 10 || order == 16)
	{
		for (; count - i >= 4; i += 4)
		{
			synthesize_four(to + i, from + i, filter, order);
		}
	}
	for (; i < count; i++)
	{
		double sample = from[i];

		for (j = 0; j < order; j++)
		{
			sample -= (double)filter[j] * to[i - 1 - j];
		}
		to[i] = (float)sample;
	}
	if (save)
	{
		for (j = 0; j < order; j++)
		{
			history[j] = to[count - 1 - j];
		}
	}
}

// Computes the prediction residual by adding the weighted previous inputs to each speech sample.
// Updates the input history, newest first. Input and output may coincide. Returns 0.
// Stands for prediction_filter (0x342d86). The original holds 1040 samples including history. With SSE, pass order 10 or 16
// and a positive count divisible by four. At other orders it applies just one coefficient per group of four.
// Without SSE it starts with the first coefficient instead of the last, which can change the rounding.
int prediction_filter(float *to, const float *from, const float *filter, float *history, unsigned short count, unsigned short order)
{
	int i, j;

	for (i = 0; i < count; i++)
	{
		float input = from[i], residual = input;

		// The last coefficient comes first, as in the original with SSE, which keeps the rounding the same.
		for (j = order - 1; j >= 0; j--)
		{
			residual += filter[j] * history[j];
		}
		for (j = order - 1; j > 0; j--)
		{
			history[j] = history[j - 1];
		}
		if (order > 0)
		{
			history[0] = input;
		}
		to[i] = residual;
	}
	return 0;
}
