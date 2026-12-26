// Low-rate speech codec: synthesis of the two halves of a frame.
// @flags /O2 /QIf
#include "nelly_lib.h"

void NellySWSynth(void *state, int, float *output, float *work, float *from, float pitch, float voicing, float *magnitude, float *old_magnitude,
	float *phase, float *old_phase, float position, int restart, int *first);

void SubFrameSynth(s_nelly_decoder *decoder, s_nelly_params *params, float *output, float *magnitude, float *phase, int *count)
{
	float *out = output;
	float work[8];
	float position;
	float length = decoder->field_5c * 160.0f;
	int restart = 0;
	int i;

	for (i = 0; i < 2; i++)
	{
		int flag = 0;

		if (decoder->field_64 <= length)
		{
			s_nelly_half *half;
			int *counts;

			position = decoder->field_64 / length;
			if (position < 0.25f)
			{
				half = (s_nelly_half *)decoder->field_28;
				counts = &decoder->field_84;
			}
			else
			{
				if (position < 0.75f)
				{
					half = (s_nelly_half *)&params->field_0;
					counts = &decoder->field_88;
				}
				else
				{
					half = (s_nelly_half *)&params->field_28;
					counts = &decoder->field_8c;
				}
				restart = decoder->field_7c;
			}
			counts[1]++;
			if (restart > 0)
			{
				flag = 1;
				decoder->field_7c = 0;
			}
			NellySWSynth(decoder->high_frequency, 1, out, work, decoder->field_c, half->pitch, half->voicing[0], magnitude, decoder->field_1c,
				phase, decoder->field_20, position, flag, &decoder->field_18);
			out += 80;
			*count += 80;
			decoder->field_64 += 80.0f;
		}
	}
	if (decoder->field_64 > length)
	{
		decoder->field_60 = 1;
		decoder->field_64 -= length;
	}
}
