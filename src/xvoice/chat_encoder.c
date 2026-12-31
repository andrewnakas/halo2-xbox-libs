// Chat codec: finds the parameters of a frame. Begin with encoder_analyze_frame at the end. It finds the pitch, chooses a window to fit it, and
// uses its spectrum to find the envelope and voicing of the second half.
// A voice effect can change the envelope here. The encoder then finds the pitch and voicing of the first half.
// Finally it applies the effect to the pitch and voicing of the second half and to the gain of the frame.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memcpy(void *, const void *, unsigned int);

#define k_input_ring 371                 // samples. A window of 291 centered 225 samples before the newest one just fits. The first half uses at most 261.

extern const float g_pitch_window[];   // first half of a window for 291 samples, its middle too

// Makes the state of an encoder. Returns 1 without memory, k_chat_codec_error_processor if processor_check fails; the caller must
// free what was made. As in the original it is not noticed if the memory for pitch_state, creak or onset is missing: the encoder
// counts as made, and stops the program at its first frame, where it reads through null. `codec_field_18` is kept, but nothing
// reads it; `mode` is not used.
// @retail 0x33c190
short encoder_state_create(s_encoder_state **out, dword codec_field_18, dword mode)
{
	s_encoder_state *encoder = chat_codec_allocate(sizeof(s_encoder_state), k_chat_memory_encoder);

	*out = encoder;
	if (encoder == 0)
		return 1;
	encoder->codec_field_18 = codec_field_18;
	encoder->uses_effect = 1;
	encoder->effect = chat_codec_allocate(sizeof(s_voice_effect), k_chat_memory_effect);
	if (encoder->effect == 0)
		return 1;
	if (sample_ring_create(k_input_ring, &encoder->input))
		return 1;
	if (input_high_pass_create(&encoder->preprocess, 0.99f))
		return 1;
	encoder->voicing_state = 0.0f;
	pitch_finder_create(&encoder->pitch_state);
	creak_detector_create(&encoder->creak);
	onset_finder_create(&encoder->onset);
	encoder->encode_mask = 1;
	encoder->frame_flags = 1;
	encoder->last_peak = 0.0f;
	encoder->last_voicing = 0.0f;
	encoder->last_pitch = k_initial_pitch;
	encoder->sent_voicing = 0.0f;
	encoder->sent_pitch = k_initial_pitch;
	if (processor_check())
		return k_chat_codec_error_processor;
	if (fft_create_tables())
		return 1;
	return 0;
}

// Frees the state of an encoder; it may be null. Returns 0. As in the original this function and decoder_state_free count one user
// of the transforms' tables out even if the codec could not be made and had not counted one in: the tables can be freed then while
// another codec still needs them.
// @retail 0x33c270
short encoder_state_free(s_encoder_state **state)
{
	s_encoder_state *encoder = *state;

	if (encoder != 0)
	{
		sample_ring_free(&encoder->input);
		input_high_pass_free(&encoder->preprocess);
		pitch_finder_free(&encoder->pitch_state);
		creak_detector_free(&encoder->creak);
		onset_finder_free(&encoder->onset);
		chat_codec_free(encoder->effect, k_chat_memory_effect);
		chat_codec_free(encoder, k_chat_memory_encoder);
		fft_free_tables();
	}
	return 0;
}

// Tells whether a voice effect changes anything.
#define CHANGES_VOICE(effect) ((effect)->is_scaled || (effect)->is_robot || (effect)->is_whisper)

// Gets `count` samples around the middle of the encoder's window, `position` samples earlier, as they are analyzed: twice as loud, and
// fading out at both ends.
static __inline void samples_get_window(s_sample_ring *input, int position, int count, float *samples)
{
	sample_ring_get(input, position + k_chat_codec_delay, count, samples);
	vector_scale(samples, count, 2.0f, samples);
	window_hamming(samples, count);
}

// Finds the pitch of the frame in the spectrum of the last 291 samples. `energy` gets their mean square, after the window.
// @retail 0x33c2d0
static float encoder_find_pitch(s_sample_ring *input, s_pitch_finder *pitch_state, float *energy)
{
	float samples[k_spectrum_circle + 2];

	sample_ring_get(input, k_chat_codec_delay, k_pitch_window, samples);
	window_symmetric(samples, g_pitch_window, samples, k_pitch_window);
	*energy = vector_dot_product(samples, samples, k_pitch_window) * (1.0f / k_pitch_window);
	fft_centered(samples, k_pitch_window, samples, k_spectrum_order);
	return pitch_find(samples, pitch_state);
}

// Makes the spectrum, 256 real and 256 imaginary parts, of a window that is as long as the pitch needs, moved away from the
// place where the voice changes. `width` gets its length and `position` how far it was moved, both in samples; a positive
// `position` means to an earlier place, a negative one to a later. `real` needs room for 514 values.
// @retail 0x33c360
static void encoder_get_spectrum(s_sample_ring *input, float *real, float pitch, s_onset_finder *onset_state, float *imaginary,
	int *width, int *position)
{
	float samples[k_longest_window];
	int count = window_length_for_pitch(pitch);
	int onset = onset_find(onset_state, input, k_chat_codec_delay, count, samples);

	*position = onset;
	samples_get_window(input, onset, count, samples);
	fft_centered(samples, count, real, k_spectrum_order);              // pairs, for the moment, and one more than 256
	pairs_split(real, real, imaginary, k_spectrum_size);
	*width = count;
}

// Finds envelope, voicing and the final pitch of the second half of the frame. `creak` gets 1 if the voice creaks, else 0; the
// pitch is halved then. `peak` gets how much the samples resemble themselves one period later, up to about 1. `real`,
// `imaginary`, `width` and `position` come from encoder_get_spectrum. Two arrays serve twice: first `coefficients` has the
// heights of the peaks and `reflections` their frequencies, then they have what their names say.
//
// If the effect changes anything, the envelope is read at envelope_scale times the frequency, and the gain is found before and
// after that. As in the original spectrum_warp is at work twice with an effect, because envelope_to_filter changes its envelope,
// but the decoder takes it back only once. That moves the resonances of the voice up, the lower ones by a quarter, even if a mask only
// asks for another pitch or a whisper; an envelope_scale above 1 moves them down again.
// @retail 0x33c400
static void encoder_find_parameters(s_encoder_state *encoder, s_sample_ring *input, float *real, float *imaginary,
	s_frame_parameters *params, int width, int position, int *creak, float *peak)
{
	s_voice_effect *effect = encoder->effect;
	float coefficients[k_max_peaks];
	float reflections[k_max_peaks];
	float envelope[k_spectrum_size];
	float samples[k_pitch_window];
	float scaled[k_spectrum_size];
	int count, k;
	float gain = 1.0f;
	s_half_frame *half = &params->second;
	float spacing;

	for (k = 0; k < k_max_peaks; k++)
		coefficients[k] = 0.0f;
	for (k = 0; k < k_max_peaks; k++)
		reflections[k] = 0.0f;
	// envelope and voicing from the peaks
	spectrum_find_peaks(real, imaginary, envelope, coefficients, reflections, &count);
	spacing = (float)k_spectrum_circle / half->pitch;
	envelope_from_peaks(envelope, coefficients, reflections, count, envelope, spacing);
	voicing_find(&encoder->voicing_state, envelope, &half->pitch, half->voicing, coefficients, reflections, count);
	envelope_interpolate(spacing, envelope, k_spectrum_size);
	if (encoder->uses_effect && CHANGES_VOICE(effect))
	{
		float scale = effect->envelope_scale;
		float *out;
		int i;

		if (scale < 0.0)
			scale = 1.0f;
		envelope_to_filter(envelope, k_chat_codec_order, &gain, coefficients, reflections);
		k = k_spectrum_size;
		i = 0;
		out = scaled;
		while (k--)
		{
			short from = (short)(i * scale);

			// As in the original each value is read and stored before the test of its index, so that with a scale above 1 values behind
			// the end of `envelope` are read; the next lines store the right ones over them. The index is `from`, written out only for
			// the compiler (docs/STEERED.md).
			*out = envelope[(short)(i * scale)];
			if (from < k_spectrum_size)
				*out = envelope[from];
			else
				*out = envelope[k_spectrum_size - 1];
			i++;
			out++;
		}
		memcpy(envelope, scaled, sizeof(scaled));
	}
	// gain and filter from the envelope
	envelope_to_filter(envelope, k_chat_codec_order, &params->gain, coefficients, reflections);
	if (encoder->uses_effect)
		effect->gain_change = params->gain / gain;
	reflections_to_angles(k_chat_codec_order, reflections, params->spectrum);
	// the voicing once more, from the samples; then whether the voice creaks
	samples_get_window(input, position, width, samples);
	pitch_refine_in_time(samples, width, half->pitch, peak, 0.0f);
	half->voicing[0] = voicing_correct(*peak, half->voicing[0], encoder->last_voicing, half->pitch, encoder->last_pitch);
	// the result goes through a short, which changes nothing: creak_detect returns only 0 or 1
	*creak = (short)creak_detect(params, encoder->creak, coefficients, k_chat_codec_order);
	if (*creak == 1)
		half->pitch *= 0.5f;
}

// Changes voicing or pitch of a half frame as the effect wants; the spectrum was changed before, in encoder_find_parameters. Whispering
// takes voicing away and leaves the pitch alone. A
// robot always has the same frequency (and a share of the real one, but that is 0 in all effects that chat_effect_settings.c makes),
// else the frequency is multiplied. A changed one lies between 50 and 1000 Hz. `pitch` is a period in samples, before and
// after; in between it holds the frequency.
// @retail 0x33c6e0
static void voice_effect_apply(s_voice_effect *effect, float *voicing, float *pitch)
{
	float frequency;

	if (effect->is_whisper)
	{
		*voicing = effect->whisper_voicing * *voicing;
		return;
	}
	if (effect->is_robot)
	{
		*pitch = (float)k_chat_codec_rate / *pitch;
		frequency = *pitch * effect->robot_factor + effect->robot_frequency;
	}
	else
	{
		*pitch = (float)k_chat_codec_rate / *pitch;
		frequency = *pitch * effect->pitch_factor;
	}
	*pitch = frequency;
	if (frequency < 50.0f)
		*pitch = 50.0f;
	else if (frequency > 1000.0f)
		*pitch = 1000.0f;
	*pitch = (float)k_chat_codec_rate / *pitch;
}

// Finds the parameters of the next frame. `input` has its 160 samples, or with `halve` 320, of which every second one is used;
// the result belongs to samples that came in about 18 ms before. Returns 1 if the encoder is not ready, which does not happen,
// else 0. As in the original an effect that changes anything changes the gain twice: params->gain is that of the changed envelope
// already, and is multiplied by gain_change, the new gain divided by the old one. Both are logarithms, so the voice comes out louder or
// softer than its envelope says.
// @retail 0x33c750
short encoder_analyze_frame(const void *input, s_encoder_state *encoder, s_frame_parameters *params, int halve)
{
	s_sample_ring *buffer = encoder->input;
	s_voice_effect *effect = encoder->effect;
	float real[k_spectrum_circle + 2];
	s_half_frame *half = &params->second;
	int creak = 0;
	int position = 0;
	int width;
	float peak;

	if ((encoder->frame_flags & encoder->encode_mask) == 0)
		return 1;
	{
		float samples[k_chat_codec_frame];

		input_high_pass(input, samples, k_chat_codec_frame, encoder->preprocess, halve);
		sample_ring_put(buffer, 0, k_chat_codec_frame, samples);
	}
	{
		float imaginary[k_spectrum_size];

		half->pitch = encoder_find_pitch(buffer, encoder->pitch_state, &encoder->energy);
		encoder_get_spectrum(buffer, real, half->pitch, encoder->onset, imaginary, &width, &position);
		encoder_find_parameters(encoder, buffer, real, imaginary, params, width, position, &creak, &peak);
	}
	encoder_find_first_half(encoder, params, k_chat_codec_delay + k_chat_codec_block, (short)encoder->frame_flags, peak, creak);
	creak_note_frame(params, encoder->creak);
	encoder->last_pitch = half->pitch;
	encoder->last_voicing = half->voicing[0];
	encoder->last_frame_flags = encoder->frame_flags;
	if (encoder->uses_effect && CHANGES_VOICE(effect))
	{
		float voicing = half->voicing[0];
		float pitch = half->pitch;

		voice_effect_apply(effect, &voicing, &pitch);
		half->pitch = pitch;
		half->voicing[0] = voicing;
		params->gain = effect->gain_change * params->gain;
	}
	return 0;
}
