// Codes a superframe of speech: begin with encoder_encode_speech, at the end. It prepares the filters where speech follows music, tries modes
// for each frame with search_code_frame (speech_code_frame.c) and writes the best result.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
#pragma intrinsic(memcpy, memset)

#define MIN(a, b) ((a) < (b) ? (a) : (b))

void search_hand_on(const s_wmav_search *from, s_wmav_search *to);
void search_save_memory(const s_wmav_search *from, s_wmav_memory *to);
void search_begin_frame(s_wmav_encoder *encoder, s_wmav_search *search, int superframe, int frame);
HRESULT search_begin_mode(const s_wmav_mode_choice *choice, const s_wmav_search *from, s_wmav_search **searches, short index);
void float_clear(float *values, word count);
void prediction_filter(float *to, const float *from, const float *filter, const float *history, word count, word order);
void packet_clear(byte *packet);
void packet_put_numbers(byte *packet, word *values, int low, dword high, int count);
void packet_join(byte *first, const byte *next, byte *out);
void encoder_list_modes(s_wmav_encoder *encoder, int superframe, short frame);
HRESULT search_make_residual(s_wmav_search *search);
void search_warp_residual(s_wmav_search *search);
void search_find_epoch(s_wmav_search *search);
HRESULT search_weight_target(s_wmav_search *search);
HRESULT search_code_frame(s_wmav_search *search);
int encoder_try_next_mode(s_wmav_encoder *encoder, short tried, s_wmav_search **searches, s_wmav_mode_choice *choice);
word encoder_pick_mode(s_wmav_encoder *encoder, s_wmav_search **searches, s_wmav_mode_choice *choice);
void noise_next_seed(word *seed);
void lsf_interpolate(float *out, const float *from, const float *to, float weight, word order);
void lsf_to_lpc(const float *lsf, float *filter, int order);
void post_filter_block(const float *input, float *out, const float *filter, float *state, word lag, word count, word mode, word order, word history, word min_lag,
	word max_lag, word shape, int take_tilt_out, byte high_pass, void *forward, void *inverse, word *overlap_left, int enabled,
	float unused);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);

// Writes the indices of the line spectral frequencies. k_wmav_fail if they do not have 48 bits (order 10) or 60 (order 16)
// together.
// @retail 0x34132a
HRESULT encoder_write_lsf(s_wmav_encoder *encoder)
{
	word bits;
	int i;

	switch (encoder->samples_per_second)
	{
	case 8000:
	case 11025:
		bits = 0;
		for (i = 0; i < 8; i++)
		{
			packet_put_numbers(encoder->coded, &encoder->lsf_indices[i], 0, (1 << encoder->lsf_widths[i]) - 1, 1);
			bits += encoder->lsf_widths[i];
		}
		if (bits != 48)
			return k_wmav_fail;
		break;
	case 16000:
	case 22050:
		bits = 0;
		for (i = 0; i < 9; i++)
		{
			packet_put_numbers(encoder->coded, &encoder->lsf_indices[i], 0, (1 << encoder->lsf_widths[i]) - 1, 1);
			bits += encoder->lsf_widths[i];
		}
		if (bits != 60)
			return k_wmav_fail;
		break;
	}
	return k_wmav_ok;
}

// The encoder's own decoder: speech from the excitation of a frame, with the post filter if the caller wants the samples.
// @retail 0x341f63
void encoder_synthesize_frame(int wants_output, s_wmav_memory *memory, void *real_fft, void *complex_fft, s_wmav_search *search, word *post_filter_overlap_left,
	int post_filter_by_part, short post_filter_steps, short post_filter_step_samples, float post_filter_step_share, word post_filter_shape,
			int post_filter_enabled, int post_filter_tilt, byte post_filter_high_pass,
	float unused)
{
	float filtered[16 + 0xa0];   // the filter puts its history in front
	float filter[16];
	float lsf[16];
	float *in, *out;
	const float *excitation;
	short count, i;
	word mode;

	if (search->order > 16 || search->order <= 1)
		return;
	if (post_filter_by_part)
	{
		if (wants_output)
		{
			excitation = search->excitation + search->history_samples;
			in = filtered + 16;
			out = search->output;
			for (i = 0; i < search->parts; i++)
			{
				switch (search->code_books[i])
				{
				case k_code_silence:
					search->post_filter_modes[i] = 0;
					break;
				case k_code_noise:
					search->post_filter_modes[i] = 1;
					break;
				default:
					search->post_filter_modes[i] = 2;
					break;
				}
				search->post_filter_mode = search->post_filter_modes[i];
				count = search->part_samples[i];
				synthesis_filter(in, excitation, search->quantized_filters[i], search->output_history, count, search->order, 1, 1);
				if (in + count <= filtered + 16 + 0xa0)
					post_filter_block(in, out, search->quantized_filters[i], memory->post_filter, search->last_and_part_pitches[i + 1], count,
							search->post_filter_modes[i], search->order,
						(word)search->history_samples, (word)search->min_lag, (word)search->max_lag, post_filter_shape, post_filter_tilt, post_filter_high_pass, real_fft,
						complex_fft, post_filter_overlap_left, post_filter_enabled, unused);
				excitation += count;
				out += count;
				in += count;
			}
		}
	}
	else if (wants_output)
	{
		const float *from = search->excitation + search->history_samples;
		float *to = filtered + 16;

		for (i = 0; i < search->parts; i++)
		{
			count = search->part_samples[i];
			synthesis_filter(to, from, search->quantized_filters[i], search->output_history, count, search->order, 1, 1);
			from += count;
			to += count;
		}
		excitation = filtered + 16;
		in = search->output;
		switch (search->post_filter_class)
		{
		case k_class_silence:
			mode = 0;
			break;
		case k_class_unvoiced:
			mode = 1;
			break;
		default:
			mode = 2;
			break;
		}
		search->post_filter_mode = mode;
		for (i = 0; i < post_filter_steps; i++)
		{
			lsf_interpolate(lsf, search->last_quantized_lsf, search->quantized_lsf, (i + 1) * post_filter_step_share, search->order);
			lsf_to_lpc(lsf, filter, search->order);
			post_filter_block(excitation, in, filter, memory->post_filter, search->part_pitch, post_filter_step_samples, mode, search->order,
					(word)search->history_samples,
				(word)search->min_lag, (word)search->max_lag, post_filter_shape, post_filter_tilt, post_filter_high_pass, real_fft, complex_fft,
						post_filter_overlap_left, post_filter_enabled,
				unused);
			in += post_filter_step_samples;
			excitation += post_filter_step_samples;
		}
	}
}

// Fades from the end of the music to the speech that follows.
// @retail 0x3413f2
void encoder_blend_music_into_speech(s_wmav_encoder *encoder, int superframe)
{
	short i, count;
	float *out;
	const float *music;
	float weight, step;

	if (encoder->wants_output)
	{
		count = encoder->superframe_frames * encoder->frame_samples;
		out = encoder->output + count * superframe;
		music = encoder->music_end;
		count = MIN(count, encoder->music_overlap);
		step = weight = 1.0f / (count + 1);
		for (i = 0; i < count; i++)
		{
			out[i] = ((float)(1.0 - weight)) * music[i] + weight * out[i];
			weight = (weight + step);
		}
	}
}

// Runs the post filter over the last samples in front of the speech, so that its state fits when speech begins.
// @retail 0x341471
HRESULT encoder_prime_post_filter(s_wmav_encoder *encoder, const s_wmav_search *search)
{
	int position = encoder->speech_position;
	float *state = &encoder->memory[0].post_filter[0x261];
	float filtered[80];
	const float *in;
	word history = 0;
	word order, gain;
	short i;
	int mode;

	if (encoder->wants_output)
	{
		order = encoder->order;
		while (history + 80 < encoder->history_samples)
			history += 80;
		in = encoder->output + (position - history);
		float_clear(encoder->memory[0].post_filter, 0x307);
		switch (search->code_book)
		{
		default:
			mode = 2;
			break;
		case k_code_noise:
			mode = 1;
			break;
		case k_code_silence:
			mode = 0;
			break;
		}
		gain = search->part_pitch;
		for (i = 0; i < history; i += 80)
			post_filter_block(in + i, filtered, encoder->quantized_filters[0], encoder->memory[0].post_filter, gain, 80, mode, order, (word)encoder->history_samples,
				(word)encoder->min_lag, (word)encoder->max_lag, encoder->post_filter_shape, encoder->post_filter_tilt, encoder->post_filter_high_pass,
				encoder->real_fft, encoder->complex_fft, &encoder->post_filter_overlap_left, encoder->post_filter_enabled, encoder->post_filter_unused);
		memset(state, 0, 6 * sizeof(float));
	}
	return k_wmav_ok;
}

// Fills the histories of the speech coder from the music in front, so that they fit when speech begins. k_wmav_fail for an order
// that is not possible.
// @retail 0x3415c4
HRESULT encoder_prime_speech(s_wmav_encoder *encoder)
{
	int position = encoder->speech_position;
	short order = encoder->order;
	s_wmav_memory *memory = encoder->memory;
	float *excitation;
	float history[16];
	const float *out;
	const short *in;
	short i;

	if (order <= 1 || order > 16)
		return k_wmav_fail;
	in = encoder->input + position;
	out = encoder->output + position;
	for (i = 1; i <= order; i++)
	{
		memory->weighting_histories[i - 1] = memory->output_history[i - 1] = out[-i];
		memory->input_history[i - 1] = in[-i];
	}
	float_clear(memory->zeros_history, order);
	float_clear(memory->poles_history, order);
	float_clear(&memory->weighting_histories[16], 32);
	memory->last_pitch = 0.0f;
	memory->last_type = k_class_silence;
	memory->shift_start = 0;
	memory->shift = 0.0f;
	memory->shift_direction = 0;
	memory->next_epoch = (word)k_no_epoch;
	memcpy(memory->last_lsf, encoder->lsfs[0], order * sizeof(float));
	memcpy(memory->last_quantized_lsf, encoder->quantized_lsfs[0], order * sizeof(float));
	out -= encoder->history_samples;
	excitation = memory->excitation;
	for (i = 1; i <= order; i++)
		history[i - 1] = out[-i];
	prediction_filter(excitation, out, encoder->quantized_filters[0], history, (word)encoder->history_samples, order);
}

// Codes a superframe of speech: for each frame it tries modes until one is good enough, and writes the bits of the best. Fails
// as the steps do.
// @retail 0x34193a
HRESULT encoder_encode_speech(s_wmav_encoder *encoder, int superframe)
{
	int started = encoder->speech_started;
	s_wmav_search *state = encoder->searches;
	s_wmav_search *searches[3];
	s_wmav_search *search;
	s_wmav_mode_choice *choice;
	int more;
	word count;
	short i, k;
	word winner;
	HRESULT result;

	if (encoder->samples_per_second == 8000)
		for (k = 0; k < 3; k++)
			searches[k] = &state[k + 1];
	else
		searches[0] = searches[1] = searches[2] = state;
	encoder->coded_bits = 0;
	packet_clear(encoder->coded);
	if (encoder_write_lsf(encoder))
		return k_wmav_fail;
	count = encoder->superframe_frames;
	for (i = 0; i < count; i++)
	{
		search_begin_frame(encoder, state, superframe, i);
		encoder_list_modes(encoder, superframe, i);
		choice = &encoder->mode_choices[i];
		k = 0;
		do
		{
			result = search_begin_mode(choice, state, searches, k);
			if (result)
				return result;
			result = search_make_residual(searches[k]);
			if (result)
				return result;
			search_warp_residual(searches[k]);
			search_find_epoch(searches[k]);
			result = search_weight_target(searches[k]);
			if (result)
				return result;
			result = search_code_frame(searches[k]);
			if (result)
				return result;
			more = encoder_try_next_mode(encoder, k, searches, choice);
			k++;
		} while (more == 1);
		winner = encoder_pick_mode(encoder, searches, choice);
		search = searches[winner];
		if (i < count - 1)
			for (k = i + 1; k < count; k++)
				encoder->frame_bit_limits[k] -= encoder->mode_bits[encoder->mode_choices[i].modes[winner]].bits;
		if (started == 0)
			encoder_prime_post_filter(encoder, search);
		encoder->last_frame_type = search->type;
		started = 1;
		if (search->pitch_coding == k_pitch_none)
			encoder->last_frame_pitch = 0.0f;
		else if (search->pitch_coding == k_pitch_part)
			encoder->last_frame_pitch = search->last_and_part_pitches[search->parts];
		else
			encoder->last_frame_pitch = search->pitch;
		encoder_synthesize_frame(encoder->wants_output, encoder->memory, encoder->real_fft, encoder->complex_fft, search, &encoder->post_filter_overlap_left,
			encoder->post_filter_by_part, encoder->post_filter_steps, encoder->post_filter_step_samples, encoder->post_filter_step_share,
					encoder->post_filter_shape, encoder->post_filter_enabled,
			encoder->post_filter_tilt, encoder->post_filter_high_pass, encoder->post_filter_unused);
		noise_next_seed(&search->seed);
		packet_join(encoder->coded, search->packet, encoder->coded);
		if (i != count - 1)
			search_hand_on(search, state);
	}
	if (encoder->speech_started == 0)
		encoder_blend_music_into_speech(encoder, superframe);
	bits_put(encoder->coded, encoder->coded_written, 0, encoder->end_bit_width);
	encoder->coded_written += encoder->end_bit_width;
	encoder->coded_bits = encoder->coded_written - encoder->coded_read;
	search_save_memory(search, encoder->memory);
	encoder->speech_started = 1;
	return k_wmav_ok;
}
