// Chat codec: fills in for frames that are missing with noise like that of the pauses. The codec never says that a frame is missing.
// @flags /O2
#include "chat_codec.h"

void *memcpy(void *, const void *, unsigned int);

#define k_noise_pitch 125.0f           // samples; without voicing it only says how close the sines stand
#define k_noise_gain_rise 0.014355f    // of the lowest gain, for each unvoiced frame that is louder

extern float g_first_noise[k_chat_codec_order]; // the spectrum of the pauses until one was heard

// Puts noise like that of the pauses in place of a missing frame, and is meant to let the voice come back softly after it. As in the
// original `countdown` begins at 1 and is 0 when it is used, so the voice comes back at once. As long as no frame is missing the
// function only learns how the pauses sound: the lowest gain, which rises a little with each unvoiced frame.
// @retail 0x33cc20
void conceal_frame(s_concealment *fade, s_frame_parameters *frame)
{
	s_frame_parameters *params = frame;
	float excess;

	if (fade->is_good == 0)
	{
		params->gain = fade->gain;
		params->pitch = k_noise_pitch;
		params->first_pitch = k_noise_pitch;
		params->voicing[0] = 0.0f;
		params->first_voicing[0] = 0.0f;
		memcpy(params->spectrum, fade->spectrum, sizeof(params->spectrum));
	}
	else if (params->first_voicing[0] == 0.0f && params->voicing[0] == 0.0f)
	{
		memcpy(fade->spectrum, params->spectrum, sizeof(params->spectrum));
		if (params->gain < fade->gain)
			fade->gain = params->gain;
		else
			fade->gain += k_noise_gain_rise;
	}
	if (fade->is_good == 1 && fade->was_good == 0)
		fade->countdown = 1;
	if (fade->countdown > 0)
	{
		fade->countdown--;
		if (params->gain > fade->gain)
		{
			excess = params->gain - fade->gain;
			excess *= 1.0f - fade->countdown;
			params->gain = excess + fade->gain;
		}
	}
	fade->was_good = fade->is_good;
	fade->is_good = 1;
}

// Makes the state of conceal_frame. 1 without memory, else 0; the caller must free what was made.
// @retail 0x33cd10
word concealment_create(s_concealment **out)
{
	s_concealment *fade = chat_codec_allocate(sizeof(s_concealment), k_chat_memory_concealment);

	*out = fade;
	if (fade == 0)
		return 1;
	fade->spectrum = chat_codec_allocate(k_chat_codec_order * sizeof(float), k_chat_memory_noise);
	if (fade->spectrum == 0)
		return 1;
	memcpy(fade->spectrum, g_first_noise, k_chat_codec_order * sizeof(float));
	fade->countdown = 0;
	fade->is_good = 1;
	fade->was_good = 1;
	fade->gain = 0.0f;
	return 0;
}

// Frees the state of conceal_frame. Returns 0.
// @retail 0x33cd80
word concealment_free(s_concealment **fade)
{
	if (*fade != 0)
	{
		chat_codec_free((*fade)->spectrum, k_chat_memory_noise);
		chat_codec_free(*fade, k_chat_memory_concealment);
	}
	return 0;
}

// Returns 0 if the current frame is missing, else 1.
// @retail 0x33cdb0
int concealment_is_frame_good(s_concealment *fade)
{
	return fade->is_good;
}

// Notes that the next frame is missing, if the decoder still has parameters (`needs_frame` is 0) and the last one was missing
// too. As in the original it takes a missing frame to note one, so it never happens.
// @retail 0x33cdc0
void concealment_note_frame(s_concealment *fade, int needs_frame)
{
	if (needs_frame == 0 && fade->was_good == 0)
		fade->is_good = 0;
}
