// Chat codec: fills in for frames that are missing with noise like that of the pauses. The codec never says that a frame is missing.
// @flags /O2
#include "chat_codec.h"

void *memcpy(void *, const void *, unsigned int);

#define k_noise_pitch 125.0f           // samples; without voicing it only says how close the sines stand
#define k_noise_gain_rise 0.014355f    // added to the gain of the pauses by an unvoiced frame that is not quieter

extern float g_first_noise[k_chat_codec_order]; // the spectrum of the pauses until one was heard

// Puts noise like that of the pauses in place of a missing frame, and is meant to let the voice come back softly after it. As in the
// original `countdown` begins at 1 and is 0 when it is used, so the voice comes back at once. As long as no frame is missing the
// function only learns how the pauses sound, from each frame that is not voiced at all: it takes its spectrum, and its gain if that
// is lower than the one it has; else it raises its own by a fixed step.
// @retail 0x33cc20
void conceal_frame(s_concealment *concealment, s_frame_parameters *frame)
{
	s_frame_parameters *params = frame;          // a second name for the compiler only
	float excess;

	if (concealment->is_good == 0)
	{
		params->gain = concealment->gain;
		params->pitch = k_noise_pitch;
		params->first_pitch = k_noise_pitch;
		params->voicing[0] = 0.0f;
		params->first_voicing[0] = 0.0f;
		memcpy(params->spectrum, concealment->spectrum, sizeof(params->spectrum));
	}
	else if (params->first_voicing[0] == 0.0f && params->voicing[0] == 0.0f)
	{
		memcpy(concealment->spectrum, params->spectrum, sizeof(params->spectrum));
		if (params->gain < concealment->gain)
			concealment->gain = params->gain;
		else
			concealment->gain += k_noise_gain_rise;
	}
	if (concealment->is_good == 1 && concealment->was_good == 0)
		concealment->countdown = 1;
	if (concealment->countdown > 0)
	{
		concealment->countdown--;
		if (params->gain > concealment->gain)
		{
			excess = params->gain - concealment->gain;
			excess *= 1.0f - concealment->countdown;
			params->gain = excess + concealment->gain;
		}
	}
	concealment->was_good = concealment->is_good;
	concealment->is_good = 1;
}

// Makes the state of conceal_frame. 1 without memory, else 0; the caller must free what was made.
// @retail 0x33cd10
word concealment_create(s_concealment **out)
{
	s_concealment *concealment = chat_codec_allocate(sizeof(s_concealment), k_chat_memory_concealment);

	*out = concealment;
	if (concealment == 0)
		return 1;
	concealment->spectrum = chat_codec_allocate(k_chat_codec_order * sizeof(float), k_chat_memory_noise);
	if (concealment->spectrum == 0)
		return 1;
	memcpy(concealment->spectrum, g_first_noise, k_chat_codec_order * sizeof(float));
	concealment->countdown = 0;
	concealment->is_good = 1;
	concealment->was_good = 1;
	concealment->gain = 0.0f;
	return 0;
}

// Frees the state of conceal_frame. Returns 0.
// @retail 0x33cd80
word concealment_free(s_concealment **concealment)
{
	if (*concealment != 0)
	{
		chat_codec_free((*concealment)->spectrum, k_chat_memory_noise);
		chat_codec_free(*concealment, k_chat_memory_concealment);
	}
	return 0;
}

// Returns 0 if the current frame is missing, else 1.
// @retail 0x33cdb0
int concealment_is_frame_good(s_concealment *concealment)
{
	return concealment->is_good;
}

// Notes that the next frame is missing, if the decoder still has parameters (`needs_frame` is 0) and the last one was missing
// too. As in the original it takes a missing frame to note one, so it never happens.
// @retail 0x33cdc0
void concealment_note_frame(s_concealment *concealment, int needs_frame)
{
	if (needs_frame == 0 && concealment->was_good == 0)
		concealment->is_good = 0;
}
