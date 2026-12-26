// SCMR3200 speech codec: fading out the last good frame while frames are missing.
// @flags /O2
#include "nelly_lib.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
extern float data_418874[12];

void NellyFadeSC(s_nelly_fade *fade, s_nelly_params *frame)
{
	s_nelly_params *params = frame;
	float excess;

	if (fade->field_0 == 0)
	{
		params->gain = fade->gain;
		params->field_28 = 125.0f;
		params->field_0 = 125.0f;
		params->field_2c[0] = 0.0f;
		params->field_4[0] = 0.0f;
		memcpy(params->field_54, fade->spectrum, sizeof(params->field_54));
	}
	else if (params->field_4[0] == 0.0f && params->field_2c[0] == 0.0f)
	{
		memcpy(fade->spectrum, params->field_54, sizeof(params->field_54));
		if (params->gain < fade->gain)
			fade->gain = params->gain;
		else
			fade->gain += 0.014355f;
	}
	if (fade->field_0 == 1 && fade->field_4 == 0)
		fade->field_10 = 1;
	if (fade->field_10 > 0)
	{
		fade->field_10--;
		if (params->gain > fade->gain)
		{
			excess = params->gain - fade->gain;
			excess *= 1.0f - fade->field_10;
			params->gain = excess + fade->gain;
		}
	}
	fade->field_4 = fade->field_0;
	fade->field_0 = 1;
}

word NellyinitFadeSC(s_nelly_fade **out)
{
	s_nelly_fade *fade = NCISysAlloc(sizeof(s_nelly_fade), 0x800b);

	*out = fade;
	if (fade == 0)
		return 1;
	fade->spectrum = NCISysAlloc(12 * sizeof(float), 0x800c);
	if (fade->spectrum == 0)
		return 1;
	memcpy(fade->spectrum, data_418874, 12 * sizeof(float));
	fade->field_10 = 0;
	fade->field_0 = 1;
	fade->field_4 = 1;
	fade->gain = 0.0f;
	return 0;
}

word NellyfreeFadeSC(s_nelly_fade **fade)
{
	if (*fade != 0)
	{
		NCISysFree((*fade)->spectrum, 0x800c);
		NCISysFree(*fade, 0x800b);
	}
	return 0;
}

int GetCurrentFrameStateSC(s_nelly_fade *fade)
{
	return fade->field_0;
}

void UpdateFadeStateSC(s_nelly_fade *fade, int good)
{
	if (good == 0 && fade->field_4 == 0)
		fade->field_0 = 0;
}
