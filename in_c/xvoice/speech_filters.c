// The two filters of the speech codec: synthesis_filter turns excitation into speech, prediction_filter turns speech into what the prediction leaves
// of it. With the same coefficients and the same speech in the history each undoes what the other does, but for rounding.
//
// The C version of the assembly in src/xvoice/speech_filters.c.
#include "codecs.h"

// Makes the next four outputs of synthesis_filter. The coefficients from filter[3] on, the last one first, only meet outputs of before; their products
// are taken off with the 24 bits of a float. The first three also meet the outputs that are made here: those are calculated with the 53 bits of a
// double. An output that goes into the very next one goes there before it is rounded to a float, into later ones after that.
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

// Turns excitation into speech: to[n] = from[n] - filter[0] * to[n - 1] - filter[1] * to[n - 2] and so on. `to` may be `from`. The filter reads the
// last `order` outputs in front of `to`. With `load` it first writes the history there, newest value first; without it they are there already.
// With `save` the last `order` outputs go to the history; if `count` is smaller, those in front of `to` are among them. With an order of 0 nothing is
// written.
// Stands for synthesis_filter (0x342966). The bits are those of a processor with SSE, as the console has it: for the orders 10 and 16 four samples
// are made at a time. Without SSE the original makes them one by one, as here for any other order; the last bits differ then. It must not get a
// `count` of 0, and for the orders 10 and 16 needs a multiple of 4; here `count` can be any.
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

// Turns speech into what the prediction leaves of it: to[n] = from[n] + filter[0] * from[n - 1] + filter[1] * from[n - 2] and so on. `to` may be
// `from`. The history, newest value first, is read and written. Always returns 0.
// Stands for prediction_filter (0x342d86). That one has room for 1040 samples together with the history. With SSE it is made for the orders 10 and 16
// and a `count` that is a multiple of 4 and not 0. With any other order it gives each group of four samples only one of the coefficients, which is
// wrong; no caller has such an order. Without SSE it takes the coefficients in the opposite order, the first one first, so the last bits differ.
int prediction_filter(float *to, const float *from, const float *filter, float *history, unsigned short count, unsigned short order)
{
	int i, j;

	for (i = 0; i < count; i++)
	{
		float input = from[i], left = input;

		// The last coefficient comes first, as in the original with SSE, which keeps the rounding the same.
		for (j = order - 1; j >= 0; j--)
		{
			left += filter[j] * history[j];
		}
		for (j = order - 1; j > 0; j--)
		{
			history[j] = history[j - 1];
		}
		if (order > 0)
		{
			history[0] = input;
		}
		to[i] = left;
	}
	return 0;
}
