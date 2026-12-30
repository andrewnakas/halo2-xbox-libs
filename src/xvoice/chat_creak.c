// Chat codec: finds a creaky voice, where every second pulse is weak and the pitch seems to be twice as long as before
// (creak_detect), and keeps what that needs of the frames before (creak_note_frame).
// @flags /O2 /QIf
#include "chat_codec.h"

double fabs(double);
void *memset(void *, int, unsigned int);

#define k_no_pitch 1000.0f             // longer than any real one
#define k_cepstrum_size 13             // the gain, and 12 values for the shape
#define k_least_voicing_after_jump 0.3f // with less, a frame whose pitch has jumped counts as one without a pitch
#define k_least_voicing_to_creak 0.2f
#define k_alike 0.05f                  // a smaller distance of two cepstra: the sound has not changed

// for creak_detect: how far the old pitch may be from half of the new one, and how much louder or quieter the frame may be, as a binary logarithm
#define k_least_half_ratio 0.87f
#define k_most_half_ratio 1.15f
#define k_most_gain_difference 2.0f
// the most distance of the two cepstra, and the least steadiness of the pitch that goes with it
#define k_far 0.5f
#define k_steady_if_far 3.5f
#define k_near 0.4f
#define k_steady_if_near 2.5f
#define k_nearly_alike 0.1             // a double, as in the code of the original
#define k_steady_if_nearly_alike 1.5f

// 1 + 6 sin(pi n / 12), for n = 1 to 12: the values in the middle count most.
extern const float g_cepstrum_weights[k_cepstrum_size - 1];

// Notes the pitch of a frame, and for how long it has been steady. After a jump a voiced frame begins with its voicing
// instead of 0. If the pitch of its first half was the same, that counts as one more.
// @retail 0x348af0
void creak_note_frame(s_frame_parameters *params, s_creak_detector *state)
{
	float old = state->pitch;
	float pitch = params->second.pitch;
	float lowest = 0.8f * pitch, highest = 1.2f * pitch;      // between these the old pitch counts as the same
	float steadiness;

	if (old > lowest && old < highest)
	{
		pitch = pitch * 0.7f + old * 0.3f;
		steadiness = state->steadiness + 1.0f;
	}
	else if (params->second.voicing[0] >= k_least_voicing_after_jump)
		steadiness = params->second.voicing[0];
	else
	{
		pitch = k_no_pitch;
		steadiness = 0.0f;
	}
	if (pitch > params->first.pitch * 0.9f && pitch < params->first.pitch * 1.1f)
		steadiness += 1.0f;
	state->steadiness = steadiness;
	state->pitch = pitch;
}

// Compares the cepstrum of a frame, whose gain and filter are given, with `cepstrum`, that of the frames before: `level` gets the
// difference in loudness, as a binary logarithm, and `distance` the mean square of the weighted differences in shape. Then
// `cepstrum` gets the new one, with a tenth of the old one if both are alike.
// @retail 0x348ba0
static void creak_compare_spectrum(float *cepstrum, float *distance, const float *coefficients, int order, float gain, float *level)
{
	float values[k_cepstrum_size];
	float change;
	int i;

	filter_to_cepstrum(gain, coefficients, order, values, k_cepstrum_size);
	*level = (float)fabs(cepstrum[0] - values[0]);
	*distance = 0.0f;
	for (i = 1; i <= k_cepstrum_size - 1; i++)
	{
		values[i] = g_cepstrum_weights[i - 1] * values[i];
		change = values[i] - cepstrum[i];
		*distance += change * change;
	}
	*distance *= 1.0f / (k_cepstrum_size - 1);
	if (*distance < k_alike)
	{
		for (i = 0; i < k_cepstrum_size; i++)
			cepstrum[i] = cepstrum[i] * 0.1f + values[i] * 0.9f;
	}
	else
	{
		for (i = 0; i < k_cepstrum_size; i++)
			cepstrum[i] = values[i];
	}
}

// Makes the state of creak_detect. Returns 1 without memory, else 0; the caller must free what was made.
// @retail 0x348e50
short creak_detector_create(s_creak_detector **out)
{
	s_creak_detector *state = chat_codec_allocate(sizeof(s_creak_detector), k_chat_memory_creak);

	*out = state;
	if (state == 0)
		return 1;
	state->cepstrum = chat_codec_allocate(k_cepstrum_size * sizeof(float), k_chat_memory_creak_cepstrum);
	if (state->cepstrum == 0)
		return 1;
	state->pitch = k_no_pitch;
	state->steadiness = 0.0f;
	memset(state->cepstrum, 0, k_cepstrum_size * sizeof(float));
	return 0;
}

// Frees the state of creak_detect. Returns 0.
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

// Returns 1 if the voice creaks, else 0: after a steady pitch the period seems to be twice as long, but the sound has not
// changed. Every second pulse is weak then, and the real pitch is the old one. The better the sound agrees, the shorter is the
// time for which the pitch must have been steady. `coefficients` and `order` are the filter of the frame.
// @retail 0x348ee0
int creak_detect(s_frame_parameters *params, s_creak_detector *state, const float *coefficients, int order)
{
	float old = state->pitch;
	float steadiness = state->steadiness;
	float level, distance, half_period;

	creak_compare_spectrum(state->cepstrum, &distance, coefficients, order, params->gain, &level);
	if (old < params->second.pitch && params->second.voicing[0] >= k_least_voicing_to_creak)
	{
		half_period = params->second.pitch * 0.5f;
		if (k_least_half_ratio * half_period < old && old < k_most_half_ratio * half_period && level <= k_most_gain_difference)
		{
			if (distance <= k_far && steadiness >= k_steady_if_far || distance <= k_near && steadiness >= k_steady_if_near
				|| distance <= k_nearly_alike && steadiness >= k_steady_if_nearly_alike)
				return 1;
		}
	}
	return 0;
}
