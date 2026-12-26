// Low-rate speech codec: creaky voice, where the pitch found is twice the real one.
// @flags /O2 /QIf
#include "nelly_lib.h"

double fabs(double);
void *memset(void *, int, unsigned int);

typedef struct                  // 0xc bytes
{
	float pitch;                 // 0x0   of the last frame
	float count;                 // 0x4   how long the pitch has been steady
	float *cepstrum;             // 0x8   13 values
} s_vocal_fry;

void NellyAsToCs(float gain, const float *coefficients, int order, float *cepstrum, int count);

extern const float data_42cab0[12];     // weights of the cepstrum

void UpdateVF_States(s_nelly_params *params, s_vocal_fry *state)
{
	float old = state->pitch;
	float pitch = params->field_28;
	float count;

	if (old > (float)(0.8f * pitch) && 1.2f * pitch > old)
	{
		pitch = pitch * 0.7f + old * 0.3f;
		count = state->count + 1.0f;
	}
	else if (params->field_2c[0] >= 0.3f)
		count = params->field_2c[0];
	else
	{
		pitch = 1000.0f;
		count = 0.0f;
	}
	if (pitch > params->field_0 * 0.9f && pitch < params->field_0 * 1.1f)
		count += 1.0f;
	state->count = count;
	state->pitch = pitch;
}

// how far the spectrum is from that of the frames before
static void function_348ba0(float *cepstrum, float *distance, const float *coefficients, int order, float gain, float *level)
{
	float values[13];
	float change;
	int i;

	NellyAsToCs(gain, coefficients, order, values, 13);
	*level = (float)fabs(cepstrum[0] - values[0]);
	*distance = 0.0f;
	for (i = 1; i <= 12; i++)
	{
		values[i] = data_42cab0[i - 1] * values[i];
		change = values[i] - cepstrum[i];
		*distance += change * change;
	}
	*distance *= 1.0f / 12.0f;
	if (*distance < 0.05f)
	{
		for (i = 0; i < 13; i++)
			cepstrum[i] = cepstrum[i] * 0.1f + values[i] * 0.9f;
	}
	else
	{
		for (i = 0; i < 13; i++)
			cepstrum[i] = values[i];
	}
}

short NellyInitVocalFry(s_vocal_fry **out)
{
	s_vocal_fry *state = NCISysAlloc(sizeof(s_vocal_fry), 0x8006);

	*out = state;
	if (state == 0)
		return 1;
	state->cepstrum = NCISysAlloc(13 * sizeof(float), 0x8007);
	if (state->cepstrum == 0)
		return 1;
	state->pitch = 1000.0f;
	state->count = 0.0f;
	memset(state->cepstrum, 0, 13 * sizeof(float));
	return 0;
}

short NellyFreeVocalFry(s_vocal_fry **out)
{
	s_vocal_fry *state = *out;

	if (state != 0)
	{
		NCISysFree(state->cepstrum, 0x8007);
		NCISysFree(state, 0x8006);
	}
	return 0;
}

int Detect_VocalFry(s_nelly_params *params, s_vocal_fry *state, const float *coefficients, int order)
{
	float old = state->pitch;
	float count = state->count;
	float level, distance, half;

	function_348ba0(state->cepstrum, &distance, coefficients, order, params->gain, &level);
	if (old < params->field_28 && params->field_2c[0] >= 0.2f)
	{
		half = params->field_28 * 0.5f;
		if (0.87f * half < old && old < 1.15f * half && level <= 2.0f)
		{
			if (distance <= 0.5f && count >= 3.5f || distance <= 0.4f && count >= 2.5f || distance <= 0.1 && count >= 1.5f)
				return 1;
		}
	}
	return 0;
}
