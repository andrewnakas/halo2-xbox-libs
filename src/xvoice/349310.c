// Low-rate speech codec: takes the constant part out of the input, with half the sample rate if wanted.
// @flags /O2 /QIf
#include "nelly_lib.h"

typedef struct                  // 0xc bytes
{
	float input;                 // 0x0   last sample
	float output;                // 0x4
	float factor;                // 0x8
} s_preprocess;

void NellyPreProcess(const short *input, float *output, int count, s_preprocess *state, int downsample)
{
	float factor = state->factor;
	float last_input = state->input;
	float last_output = state->output;
	float sample;

	if ((last_output > 0.0f ? last_output : -last_output) < 1e-05f)
		last_output = 0.0f;
	if (downsample)
	{
		for (; count > 0; count--)
		{
			sample = (float)((*input << 1) >> 1);
			input += 2;
			last_output = sample - last_input + last_output * factor;
			last_input = sample;
			*output++ = last_output;
		}
	}
	else
	{
		for (; count > 0; count--)
		{
			sample = (float)*input++;
			last_output = sample - last_input + last_output * factor;
			last_input = sample;
			*output++ = last_output;
		}
	}
	state->input = last_input;
	state->output = last_output;
}

short NellyInitPreProc(s_preprocess **state, float factor)
{
	short result = 0;

	*state = NCISysAlloc(sizeof(s_preprocess), 0x24);
	if (*state == 0)
		result = 1;
	else
	{
		(*state)->input = 0.0f;
		(*state)->output = 0.0f;
		(*state)->factor = factor;
	}
	return result;
}

void NellyFreePreProc(s_preprocess **state)
{
	NCISysFree(*state, 0x24);
	*state = 0;
}
