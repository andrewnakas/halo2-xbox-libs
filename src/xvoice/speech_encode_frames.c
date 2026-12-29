// Codes a superframe of speech, frame by frame: begin with encoder_encode_speech, at the end. The other functions are the
// encoder's own decoder, which makes the samples that the caller may want, and what must be prepared when speech follows
// music, which does not happen in this build.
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
int prediction_filter(float *to, const float *from, const float *filter, const float *history, word count, word order);
void packet_clear(byte *packet);
void packet_put_numbers(byte *packet, word *values, int low, dword high, int count);
int packet_join(byte *first, const byte *next, byte *out);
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
// the definition has one parameter less: nothing reads `unused`
HRESULT post_filter_block(const float *input, float *out, const float *filter, float *state, word lag, word count, word mode, word order, word history, word min_lag,
	word max_lag, word shape, int take_tilt_out, byte high_pass, void *forward, void *inverse, word *overlap_left, int enabled,
	float unused);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);

// Writes the first `count` of the indices, which must have `expected` bits together.
#define PUT_LSF(count, expected) \
	bits = 0; \
	for (i = 0; i < count; i++) \
	{ \
		packet_put_numbers(encoder->coded, &encoder->lsf_indices[i], 0, (1 << encoder->lsf_widths[i]) - 1, 1); \
		bits += encoder->lsf_widths[i]; \
	} \
	if (bits != expected) \
		return k_wmav_fail;

// Writes the indices of the line spectral frequencies of a superframe: eight for order 10, nine for order 16. k_wmav_fail if
// they do not have the bits together that the decoder expects.
// @retail 0x34132a
HRESULT encoder_write_lsf(s_wmav_encoder *encoder)
{
	word bits;
	int i;

	switch (encoder->samples_per_second)
	{
	case 8000:
	case 11025:
		PUT_LSF(8, k_joint_lsf_bits_10)
		break;
	case 16000:
	case 22050:
		PUT_LSF(9, k_joint_lsf_bits_16)
		break;
	}
	return k_wmav_ok;
}

// Makes the samples of a frame from its excitation, as the decoder will: through the synthesis filter and the post filter.
// Without `wants_output`, or for an order that is not 2 to 16, it does nothing. Errors of the post filter are not passed on.
// @retail 0x341f63
void encoder_synthesize_frame(int wants_output, s_wmav_memory *memory, void *forward_fft, void *inverse_fft, s_wmav_search *search, word *post_filter_overlap_left,
	int post_filter_by_part, short post_filter_steps, short post_filter_step_samples, float post_filter_step_share, word post_filter_shape,
			int post_filter_enabled, int post_filter_tilt, byte post_filter_high_pass,
	float unused)
{
	float filtered[k_most_order + k_most_frame_samples];   // speech in front of the post filter; the synthesis filter puts its history in front
	float filter[k_most_order];
	float lsf[k_most_order];
	// source: what the next filter reads; place: where the speech goes (with a post filter by parts its input, else its output)
	float *place, *out;
	const float *source;
	short count, i;
	word mode;

	if (search->order > k_most_order || search->order <= 1)
		return;
	// Either each part goes through both filters
	if (post_filter_by_part)
	{
		if (wants_output)
		{
			source = search->excitation + search->history_samples;
			place = filtered + k_most_order;
			out = search->output;
			for (i = 0; i < search->parts; i++)
			{
				switch (search->code_books[i])
				{
				case k_code_silence:
					search->post_filter_modes[i] = k_post_filter_silence;
					break;
				case k_code_noise:
					search->post_filter_modes[i] = k_post_filter_noise;
					break;
				default:
					search->post_filter_modes[i] = k_post_filter_pitch;
					break;
				}
				search->post_filter_mode = search->post_filter_modes[i];
				count = search->part_samples[i];
				synthesis_filter(place, source, search->quantized_filters[i], search->output_history, count, search->order, 1, 1);
				if (place + count <= filtered + k_most_order + k_most_frame_samples)
					post_filter_block(place, out, search->quantized_filters[i], memory->post_filter, search->last_and_part_pitches[i + 1], count,
							search->post_filter_modes[i], search->order,
						(word)search->history_samples, (word)search->min_lag, (word)search->max_lag, post_filter_shape, post_filter_tilt, post_filter_high_pass, forward_fft,
						inverse_fft, post_filter_overlap_left, post_filter_enabled, unused);
				source += count;
				out += count;
				place += count;
			}
		}
	}
	// Or the whole frame goes through the synthesis filter first, and then in steps of equal length through the post filter
	else if (wants_output)
	{
		const float *excitation = search->excitation + search->history_samples;
		float *speech = filtered + k_most_order;

		for (i = 0; i < search->parts; i++)
		{
			count = search->part_samples[i];
			synthesis_filter(speech, excitation, search->quantized_filters[i], search->output_history, count, search->order, 1, 1);
			excitation += count;
			speech += count;
		}
		source = filtered + k_most_order;
		place = search->output;
		switch (search->post_filter_class)
		{
		case k_class_silence:
			mode = k_post_filter_silence;
			break;
		case k_class_unvoiced:
			mode = k_post_filter_noise;
			break;
		default:
			mode = k_post_filter_pitch;
			break;
		}
		search->post_filter_mode = mode;
		for (i = 0; i < post_filter_steps; i++)
		{
			lsf_interpolate(lsf, search->last_quantized_lsf, search->quantized_lsf, (i + 1) * post_filter_step_share, search->order);
			lsf_to_lpc(lsf, filter, search->order);
			post_filter_block(source, place, filter, memory->post_filter, search->part_pitch, post_filter_step_samples, mode, search->order,
					(word)search->history_samples,
				(word)search->min_lag, (word)search->max_lag, post_filter_shape, post_filter_tilt, post_filter_high_pass, forward_fft, inverse_fft,
						post_filter_overlap_left, post_filter_enabled,
				unused);
			place += post_filter_step_samples;
			source += post_filter_step_samples;
		}
	}
}

// Fades in a straight line from the end of the music to the superframe of speech that follows, over music_overlap samples or
// the whole superframe, whichever is less. Does nothing if the caller does not want the samples.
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

// Prepares the memory of the post filter for speech after music by running the filter over the last samples in front of it,
// 80 at a time; its output is dropped. Always k_wmav_ok.
// @retail 0x341471
HRESULT encoder_prime_post_filter(s_wmav_encoder *encoder, const s_wmav_search *search)
{
	int position = encoder->speech_position;
	float *high_pass_state = &encoder->memory[0].post_filter[k_post_filter_high_pass];
	float filtered[k_prime_block];
	const float *in;
	word history = 0;
	word order, lag;
	short i;
	int mode;

	if (encoder->wants_output)
	{
		order = encoder->order;
		while (history + k_prime_block < encoder->history_samples)
			history += k_prime_block;
		in = encoder->output + (position - history);
		float_clear(encoder->memory[0].post_filter, k_post_filter_state);
		switch (search->code_book)
		{
		default:
			mode = k_post_filter_pitch;
			break;
		case k_code_noise:
			mode = k_post_filter_noise;
			break;
		case k_code_silence:
			mode = k_post_filter_silence;
			break;
		}
		lag = search->part_pitch;
		for (i = 0; i < history; i += k_prime_block)
			post_filter_block(in + i, filtered, encoder->quantized_filters[0], encoder->memory[0].post_filter, lag, k_prime_block, mode, order, (word)encoder->history_samples,
				(word)encoder->min_lag, (word)encoder->max_lag, encoder->post_filter_shape, encoder->post_filter_tilt, encoder->post_filter_high_pass,
				encoder->forward_fft, encoder->inverse_fft, &encoder->post_filter_overlap_left, encoder->post_filter_enabled, encoder->post_filter_unused);
		memset(high_pass_state, 0, k_post_filter_high_pass_size * sizeof(float));
	}
	return k_wmav_ok;
}

// Prepares the histories of the speech coder for speech after music, from the samples in front of it. k_wmav_fail for an
// order that is not 2 to 16. As in the original nothing is returned at the end, so the result is what prediction_filter left
// after: 0.
// @retail 0x3415c4
HRESULT encoder_prime_speech(s_wmav_encoder *encoder)
{
	int position = encoder->speech_position;
	short order = encoder->order;
	s_wmav_memory *memory = encoder->memory;
	float *old_excitation;
	float history[k_most_order];
	const float *out;
	const short *in;
	short i;

	if (order <= 1 || order > k_most_order)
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
	float_clear(&memory->weighting_histories[k_most_order], 2 * k_most_order);
	memory->last_pitch = 0.0f;
	memory->last_type = k_class_silence;
	memory->shift_start = 0;
	memory->shift = 0.0f;
	memory->shift_direction = 0;
	memory->next_epoch = (word)k_no_epoch;
	memcpy(memory->last_lsf, encoder->lsfs[0], order * sizeof(float));
	memcpy(memory->last_quantized_lsf, encoder->quantized_lsfs[0], order * sizeof(float));
	// The old excitation is what the prediction leaves of the music
	out -= encoder->history_samples;
	old_excitation = memory->excitation;
	for (i = 1; i <= order; i++)
		history[i - 1] = out[-i];
	prediction_filter(old_excitation, out, encoder->quantized_filters[0], history, (word)encoder->history_samples, order);
}

// Codes a superframe of speech: tries the modes that encoder_list_modes gives for each frame, and writes the bits of the best
// one. The bits stand in encoder->coded, their count in coded_bits. k_wmav_fail if the line spectral frequencies do not have
// the expected bits; else the first error of the search. The two steps for speech after music never run in this build, since
// speech_started is always 1.
// @retail 0x34193a
HRESULT encoder_encode_speech(s_wmav_encoder *encoder, int superframe)
{
	int primed = encoder->speech_started;
	s_wmav_search *frame_search = encoder->searches;
	s_wmav_search *searches[3];
	s_wmav_search *search;
	s_wmav_mode_choice *choice;
	int more;
	word frames;
	short frame, choice_index;
	word winner;
	HRESULT result;

	// At 8000 Hz three tries can be kept side by side; the other sample rates try one mode only
	if (encoder->samples_per_second == 8000)
		for (choice_index = 0; choice_index < 3; choice_index++)
			searches[choice_index] = &frame_search[choice_index + 1];
	else
		searches[0] = searches[1] = searches[2] = frame_search;
	encoder->coded_bits = 0;
	packet_clear(encoder->coded);
	if (encoder_write_lsf(encoder))
		return k_wmav_fail;
	frames = encoder->superframe_frames;
	for (frame = 0; frame < frames; frame++)
	{
		// 1. Try the modes
		search_begin_frame(encoder, frame_search, superframe, frame);
		encoder_list_modes(encoder, superframe, frame);
		choice = &encoder->mode_choices[frame];
		choice_index = 0;
		do
		{
			result = search_begin_mode(choice, frame_search, searches, choice_index);
			if (result)
				return result;
			result = search_make_residual(searches[choice_index]);
			if (result)
				return result;
			search_warp_residual(searches[choice_index]);
			search_find_epoch(searches[choice_index]);
			result = search_weight_target(searches[choice_index]);
			if (result)
				return result;
			result = search_code_frame(searches[choice_index]);
			if (result)
				return result;
			more = encoder_try_next_mode(encoder, choice_index, searches, choice);
			choice_index++;
		} while (more == 1);
		// 2. The best one; the frames after it may take as many bits less as it costs
		winner = encoder_pick_mode(encoder, searches, choice);
		search = searches[winner];
		if (frame < frames - 1)
			for (choice_index = frame + 1; choice_index < frames; choice_index++)
				encoder->frame_bit_limits[choice_index] -= encoder->mode_bits[encoder->mode_choices[frame].modes[winner]].bits;
		if (primed == 0)
			encoder_prime_post_filter(encoder, search);
		// Class and pitch for the next frame
		encoder->last_frame_type = search->type;
		primed = 1;
		if (search->pitch_coding == k_pitch_none)
			encoder->last_frame_pitch = 0.0f;
		else if (search->pitch_coding == k_pitch_part)
			encoder->last_frame_pitch = search->last_and_part_pitches[search->parts];
		else
			encoder->last_frame_pitch = search->pitch;
		encoder_synthesize_frame(encoder->wants_output, encoder->memory, encoder->forward_fft, encoder->inverse_fft, search, &encoder->post_filter_overlap_left,
			encoder->post_filter_by_part, encoder->post_filter_steps, encoder->post_filter_step_samples, encoder->post_filter_step_share,
					encoder->post_filter_shape, encoder->post_filter_enabled,
			encoder->post_filter_tilt, encoder->post_filter_high_pass, encoder->post_filter_unused);
		noise_next_seed(&search->seed);
		// 3. Its bits, and what the next frame needs of its state
		packet_join(encoder->coded, search->packet, encoder->coded);
		if (frame != frames - 1)
			search_hand_on(search, frame_search);
	}
	if (encoder->speech_started == 0)
		encoder_blend_music_into_speech(encoder, superframe);
	// A bit with 0: no padding after the superframe
	bits_put(encoder->coded, encoder->coded_written, 0, encoder->end_bit_width);
	encoder->coded_written += encoder->end_bit_width;
	encoder->coded_bits = encoder->coded_written - encoder->coded_read;
	search_save_memory(search, encoder->memory);
	encoder->speech_started = 1;
	return k_wmav_ok;
}
