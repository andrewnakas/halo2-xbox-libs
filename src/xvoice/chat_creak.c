// Chat codec: finds a creaky voice, where the pitch seems to be twice as long as before.
// @flags /O2 /QIf
#include "chat_codec.h"

double fabs(double);
void *memset(void *, int, unsigned int);

extern const float g_cepstrum_weights[12];

// Notes the pitch of a frame, and for how many frames it has been steady. After a jump a voiced frame begins with its voicing as the
// count, and one more if the pitch of its first half was the same.
// @retail 0x348af0
void creak_note_frame(s_frame_parameters *params, s_creak_detector *state)
{
	float old = state->pitch;
	float pitch = params->pitch;
	float count;

	if (old > (float)(0.8f * pitch) && 1.2f * pitch > old)
	{
		pitch = pitch * 0.7f + old * 0.3f;
		count = state->count + 1.0f;
	}
	else if (params->voicing[0] >= 0.3f)
		count = params->voicing[0];
	else
	{
		pitch = 1000.0f;
		count = 0.0f;
	}
	if (pitch > params->first_pitch * 0.9f && pitch < params->first_pitch * 1.1f)
		count += 1.0f;
	state->count = count;
	state->pitch = pitch;
}

// Compares the cepstrum of a frame with that of the frames before: `level` gets the difference in loudness and `distance` that
// in shape. The new one is kept.
// @retail 0x348ba0
static void creak_compare_spectrum(float *cepstrum, float *distance, const float *coefficients, int order, float gain, float *level)
{
	float values[13];
	float change;
	int i;

	filter_to_cepstrum(gain, coefficients, order, values, 13);
	*level = (float)fabs(cepstrum[0] - values[0]);
	*distance = 0.0f;
	for (i = 1; i <= 12; i++)
	{
		values[i] = g_cepstrum_weights[i - 1] * values[i];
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

// Makes the state of creak_detect. 1 without memory; the caller must free what was made.
// @retail 0x348e50
short creak_detector_create(s_creak_detector **out)
{
	s_creak_detector *state = chat_codec_allocate(sizeof(s_creak_detector), k_chat_memory_creak);

	*out = state;
	if (state == 0)
		return 1;
	state->cepstrum = chat_codec_allocate(13 * sizeof(float), k_chat_memory_creak_cepstrum);
	if (state->cepstrum == 0)
		return 1;
	state->pitch = 1000.0f;
	state->count = 0.0f;
	memset(state->cepstrum, 0, 13 * sizeof(float));
	return 0;
}

// Frees it. Returns 0.
// @retail 0x348eb0
short creak_detector_free(s_creak_detector **out)
{
	s_creak_detector *state = *out;

	if (state != 0)
	{
		chat_codec_free(state->cepstrum, k_chat_memory_creak_cepstrum);
		chat_codec_free(state, k_chat_memory_creak);
	}
	return 0;
}

// 1 if the voice creaks: after a steady pitch the period seems to be twice as long, but the sound has not changed. Every second
// pulse is weak then, and the real pitch is the old one.
// @retail 0x348ee0
int creak_detect(s_frame_parameters *params, s_creak_detector *state, const float *coefficients, int order)
{
	float old = state->pitch;
	float count = state->count;
	float level, distance, half;

	creak_compare_spectrum(state->cepstrum, &distance, coefficients, order, params->gain, &level);
	if (old < params->pitch && params->voicing[0] >= 0.2f)
	{
		half = params->pitch * 0.5f;
		if (0.87f * half < old && old < 1.15f * half && level <= 2.0f)
		{
			if (distance <= 0.5f && count >= 3.5f || distance <= 0.4f && count >= 2.5f || distance <= 0.1 && count >= 1.5f)
				return 1;
		}
	}
	return 0;
}
