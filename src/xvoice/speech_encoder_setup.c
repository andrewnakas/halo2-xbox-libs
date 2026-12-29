// Makes and frees an encoder: begin with speech_encoder_create, then speech_encoder_set_up, which gives it its format, all
// buffers and the start values.
// @flags /O1 /Oi
// @symbol __CIexp 0x372ffc
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);
double cos(double);
double exp(double);

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define k_history_samples 0x400                           // samples kept in front of the encoder's input
#define k_first_pitch_seconds 0.005f                      // the pitch before the first part: 200 Hz
#define k_spare_output 0x600                              // samples of the output buffer after the packet; what for, is not known
#define FREE(p) if (p) speech_free(p)

// Allocates a buffer of the encoder; without memory the function ends.
#define ALLOCATE(buffer, size) \
	encoder->buffer = speech_allocate(size); \
	if (encoder->buffer == 0) \
		return k_wmav_no_memory;

HRESULT encoder_make_mode_codes(void *table, const s_wmav_mode_bits *modes, dword samples_per_second);
void lsf_to_lpc(float *lsf, float *filter, int order);
void search_memory_init(void *memory, word order);
HRESULT rate_control_init(s_wmav_encoder *encoder);
HRESULT pitch_analysis_init(s_wmav_pitch_analysis *analysis, dword samples_per_second, word samples, word parts, int mode, dword filtered_count, int step, word max_lag);
void part_analysis_init(s_wmav_part *part, s_wmav_pitch_analysis *analysis, dword samples_per_second, word min_lag, int step);
void fourier_transform_real();
void fourier_inverse_real();
void pitch_analysis_free(s_wmav_pitch_analysis *analysis);

extern const word g_encoder_mode_count;

// Allocates an encoder, clears it and gives it both Fourier transforms; speech_encoder_set_up must follow.
// k_wmav_bad_argument if `out` is null, k_wmav_no_memory if there is no room.
// @retail 0x337f15
HRESULT __stdcall speech_encoder_create(s_wmav_encoder **out)
{
	s_wmav_encoder *encoder;

	if (out == 0)
		return k_wmav_bad_argument;
	encoder = speech_allocate(sizeof(s_wmav_encoder));
	if (encoder == 0)
		return k_wmav_no_memory;
	memset(encoder, 0, sizeof(s_wmav_encoder));
	encoder->ready = 0;
	encoder->forward_fft = fourier_transform_real;
	encoder->inverse_fft = fourier_inverse_real;
	*out = encoder;
	return k_wmav_ok;
}

// Gives a new encoder its format, buffers and start values. k_wmav_bad_format for a format that speech_check_format does not
// accept; k_wmav_no_memory if a buffer cannot be allocated, but k_wmav_fail for the first three; k_wmav_fail for a null pointer,
// for an encoder that was set up before, or if the steps of the post filter, the mode codes or the rate control make no sense.
// As in the original `ready` is set at once, so after any error a second try fails too, and only speech_encoder_delete is left;
// but that frees the encoder safely only if `superframes` and `time_stamps` were allocated before the error, since it moves
// both back by one entry in any case.
// @retail 0x337f67
HRESULT __stdcall speech_encoder_set_up(void *handle, s_wmav_format *format)
{
	s_wmav_encoder *encoder = handle;
	int music_delay = 0;
	int superframe_blocks = 1;
	const s_wmav_rate *rate;
	const s_wmav_mode_tree *tree;
	int i, count, part;

	if (encoder == 0 || format == 0 || encoder->ready)
		return k_wmav_fail;
	// 1. No buffer yet, for speech_encoder_delete
	encoder->ready = 1;
	encoder->raw_input_buffer = 0;
	encoder->input_buffer = 0;
	encoder->filtered_buffer = 0;
	encoder->filters = 0;
	encoder->quantized_filters = 0;
	encoder->reflections = 0;
	encoder->quantized_lsfs = 0;
	encoder->lsfs = 0;
	encoder->frame_pitches = 0;
	encoder->frame_types = 0;
	encoder->frame_correlations = 0;
	encoder->unused_part_values = 0;
	encoder->buffer = 0;
	encoder->frame_bit_limits = 0;
	encoder->frame_bits = 0;
	encoder->most_frame_bits = 0;
	encoder->unused_frame_values = 0;
	encoder->left_buffer = 0;
	encoder->output_buffer = 0;
	encoder->searches = 0;
	encoder->unused_lookahead_values = 0;
	encoder->rate_control = 0;
	encoder->superframes = 0;
	encoder->part_analyses = 0;
	encoder->music_encoder = 0;
	encoder->unused_music_values = 0;
	encoder->mode_bits = 0;
	encoder->time_stamps = 0;
	// 2. The format, the settings of the post filter, and the widths of the numbers in a packet's head
	if (speech_check_format(format))
		return k_wmav_bad_format;
	rate = speech_find_rate(format->samples_per_second, format->channels, format->bytes_per_second);
	if (rate == 0)
		return k_wmav_bad_format;
	encoder_clear_music_functions(&encoder->music);
	encoder->channels = format->channels;
	encoder->samples_per_second = format->samples_per_second;
	encoder->bytes_per_second = format->bytes_per_second;
	encoder->packet_size = format->packet_size;
	encoder->sample_bytes = format->sample_bytes;
	encoder->frame_samples = format->frame_samples;
	encoder->superframe_frames = format->superframe_frames;
	encoder->packet_superframes = format->packet_superframes;
	encoder->frame_parts = format->frame_parts;
	encoder->buffer_packets = format->buffer_packets;
	encoder->lookahead_packets = format->lookahead_packets;
	encoder->lookahead_samples = format->lookahead_samples;
	encoder->mode = format->mode;
	if (format->flags & k_wmav_flag_order_16)
		encoder->filter_order = 16;
	else
		encoder->filter_order = 10;
	encoder->prediction_kind = (word)((format->flags >> k_wmav_prediction_bit) & 1);
	encoder->mean_kind = (word)((format->flags >> k_wmav_mean_bit) & 1);
	if (format->flags & k_wmav_flag_post_filter)
	{
		encoder->post_filter_enabled = 1;
		if (format->flags & k_wmav_flag_by_part)
			encoder->post_filter_by_part = 1;
		else
		{
			encoder->post_filter_by_part = 0;
			if (format->flags & k_wmav_flag_step_20)
			{
				encoder->post_filter_step_samples = 20;
				encoder->post_filter_steps = 8;
				encoder->post_filter_step_share = 0.125f;
			}
			else if (format->flags & k_wmav_flag_step_40)
			{
				encoder->post_filter_step_samples = 40;
				encoder->post_filter_steps = 4;
				encoder->post_filter_step_share = 0.25f;
			}
			else if (format->flags & k_wmav_flag_step_80)
			{
				encoder->post_filter_step_samples = 80;
				encoder->post_filter_steps = 2;
				encoder->post_filter_step_share = 0.5f;
			}
			else
				return k_wmav_fail;
		}
		encoder->post_filter_shape = (word)((format->flags >> k_wmav_shape_bit) & 0xf);
		encoder->post_filter_tilt = (format->flags & k_wmav_flag_tilt) == k_wmav_flag_tilt;
		encoder->post_filter_high_pass = (byte)((format->flags >> k_wmav_high_pass_bit) & 0xf);
	}
	else
		encoder->post_filter_enabled = 0;
	encoder->post_filter_unused = 127.0f / format->samples_per_second * 100.0f;
	encoder->post_filter_overlap_left = 0;
	encoder->packet_number_width = 4;
	encoder->joint_lsf_width = 1;
	encoder->end_bit_width = 1;
	encoder->superframe_count_width = rate->superframe_count_width;
	encoder->left_bits_width = rate->left_bits_width;
	encoder->header_bits = encoder->superframe_count_width + encoder->left_bits_width + encoder->packet_number_width + encoder->joint_lsf_width;
	encoder->wants_output = 1;
	encoder->state = k_encoder_new;
	// 3. The input, three times: as it came, faded where music and speech meet, and filtered. Each has a history in front
	encoder->packet_samples = encoder->frame_samples * encoder->packet_superframes * encoder->superframe_frames;
	encoder->history = k_history_samples;
	encoder->input_size = encoder->packet_samples + encoder->lookahead_samples + encoder->history;
	encoder->input_end = encoder->input_size;
	encoder->raw_input_buffer = speech_allocate(encoder->input_size * sizeof(short));
	if (encoder->raw_input_buffer == 0)
		return k_wmav_fail;
	for (i = 0; i < encoder->history; i++)
		encoder->raw_input_buffer[i] = 0;
	encoder->raw_input = encoder->raw_input_buffer + encoder->history;
	encoder->input_count = 0;
	encoder->input_buffer = speech_allocate(encoder->input_size * sizeof(short));
	if (encoder->input_buffer == 0)
		return k_wmav_fail;
	for (i = 0; i < encoder->history; i++)
		encoder->input_buffer[i] = 0;
	encoder->input = encoder->input_buffer + encoder->history;
	encoder->filtered_size = encoder->input_size;
	encoder->filtered_buffer = speech_allocate(encoder->filtered_size * sizeof(float));
	if (encoder->filtered_buffer == 0)
		return k_wmav_fail;
	for (i = 0; i < encoder->history; i++)
		encoder->filtered_buffer[i] = 0.0f;
	memset(encoder->high_pass_state, 0, sizeof(encoder->high_pass_state));
	encoder->filtered = encoder->filtered_buffer + encoder->history;
	// 4. The linear prediction: for each frame a filter, its reflection coefficients and its line spectral frequencies, and the filter and the
	// frequencies once more as the decoder will know them (quantized)
	encoder->lag_window_bandwidth = rate->analysis->lag_window_bandwidth;
	encoder->order = encoder->filter_order;
	encoder->window_size = rate->analysis->window_size;
	ALLOCATE(filters, encoder->superframe_frames * sizeof(float *))
	ALLOCATE(quantized_filters, encoder->superframe_frames * sizeof(float *))
	ALLOCATE(reflections, encoder->superframe_frames * sizeof(float *))
	ALLOCATE(quantized_lsfs, encoder->superframe_frames * sizeof(float *))
	ALLOCATE(lsfs, encoder->superframe_frames * sizeof(float *))
	for (i = 0; i < encoder->superframe_frames; i++)
	{
		encoder->filters[i] = 0;
		encoder->quantized_filters[i] = 0;
		encoder->reflections[i] = 0;
		encoder->quantized_lsfs[i] = 0;
		encoder->lsfs[i] = 0;
	}
	for (i = 0; i < encoder->superframe_frames; i++)
	{
		ALLOCATE(filters[i], encoder->filter_order * sizeof(float))
		ALLOCATE(quantized_filters[i], encoder->filter_order * sizeof(float))
		ALLOCATE(reflections[i], encoder->filter_order * sizeof(float))
		ALLOCATE(quantized_lsfs[i], encoder->filter_order * sizeof(float))
		ALLOCATE(lsfs[i], encoder->filter_order * sizeof(float))
	}
	// The window of the samples is a Hamming window; the one of the autocorrelation is a Gaussian that widens the peaks of the spectrum by
	// lag_window_bandwidth
	for (i = 0; i < (int)encoder->window_size; i++)
		encoder->window[i] = 0.54f - 0.46f * (float)cos(2 * i * 3.141592741f / encoder->window_size);
	for (i = 1; i < encoder->filter_order + 1; i++)
	{
		float x = i * encoder->lag_window_bandwidth * 6.283185482f / encoder->samples_per_second;

		encoder->lag_window[i] = (float)exp(x * x * -0.5);
	}
	// as if a little noise were added, so that the filter stays stable
	encoder->lag_window[0] = 1.00003f;
	for (i = 0; i < encoder->filter_order; i++)
		encoder->last_quantized_lsf[i] = encoder->last_lsf[i] = (float)(i + 1) / (float)(encoder->order * 2 + 2);
	lsf_to_lpc(encoder->last_lsf, encoder->last_filter, encoder->filter_order);
	// 5. Pitch and class
	encoder->max_lag = (int)((float)(encoder->samples_per_second * k_longest_lag_seconds) + 0.2f);
	encoder->history_samples = encoder->max_lag + k_lag_margin;
	encoder->min_lag = (int)((float)(encoder->samples_per_second * k_shortest_lag_seconds) + 0.2f);
	encoder->part_analysis_count = (encoder->input_size - encoder->history) * encoder->frame_parts / encoder->frame_samples - 1;
	encoder->last_part_type = encoder->pitched_count = encoder->silence_count = encoder->voiced_count = 0;
	encoder->last_part_pitch = encoder->samples_per_second * k_first_pitch_seconds;
	encoder->last_part_correlation = 0.1f;
	encoder->last_part_energy = 30.0f;
	encoder->average_pitches[0] = encoder->last_part_pitch;
	for (i = 1; i < 5; i++)
		encoder->average_pitches[i] = encoder->average_pitches[0];
	encoder->last_frame_pitch = encoder->average_pitches[0];
	encoder->last_frame_type = k_class_silence;
	ALLOCATE(frame_pitches, encoder->superframe_frames * sizeof(float))
	ALLOCATE(frame_types, encoder->superframe_frames * sizeof(int))
	ALLOCATE(frame_correlations, encoder->superframe_frames * sizeof(float))
	encoder->part_samples = encoder->frame_samples / encoder->frame_parts;
	ALLOCATE(unused_part_values, encoder->part_samples * sizeof(int))
	// 6. The codes of the modes, the buffer of coded bits for all packets that may be saved up, and the bits that the rate control gives out
	ALLOCATE(mode_bits, g_encoder_mode_count * sizeof(s_wmav_bits))
	tree = speech_find_mode_tree(encoder->samples_per_second, encoder->bytes_per_second, encoder->mode);
	if (tree == 0)
		return k_wmav_fail;
	if (encoder_make_mode_codes(encoder->mode_bits, tree->modes, encoder->samples_per_second))
		return k_wmav_fail;
	encoder->buffer_size = (encoder->lookahead_packets + encoder->buffer_packets + 1) * encoder->frame_samples * encoder->packet_superframes * encoder->superframe_frames
		* encoder->bytes_per_second / encoder->samples_per_second;
	encoder->buffer_bits = 0;
	encoder->packet_number = 0;
	ALLOCATE(buffer, encoder->buffer_size)
	ALLOCATE(frame_bit_limits, encoder->superframe_frames * sizeof(int))
	ALLOCATE(frame_bits, encoder->superframe_frames * sizeof(int))
	ALLOCATE(most_frame_bits, encoder->superframe_frames * sizeof(int))
	ALLOCATE(unused_frame_values, encoder->superframe_frames * sizeof(int))
	encoder->left_bits = 0;
	encoder->left_samples = 0;
	encoder->left_size = (1 << encoder->left_bits_width) / 8 + 1;
	ALLOCATE(left_buffer, encoder->left_size)
	for (i = 0; i < k_wmav_most_superframes; i++)
		encoder->superframe_bits[i] = -1;
	encoder->superframe_count = 0;
	encoder->packets = 0;
	// 7. The search for the excitation. At 8000 Hz there is a state for the frame and one for each of three modes that are tried, else only one
	search_memory_init(encoder->memory, encoder->order);
	ALLOCATE(searches, format->samples_per_second == 8000 ? 4 * sizeof(s_wmav_search) : sizeof(s_wmav_search))
	encoder->enough_signal_to_noise = 0.0f;
	if (encoder->samples_per_second == 8000)
	{
		if (encoder->bytes_per_second == 1000)
			encoder->enough_signal_to_noise = 8.0f;
		else if (encoder->bytes_per_second == 625)
			encoder->enough_signal_to_noise = 13.0f;
	}
	// 8. The music encoder, which this build does not have: speech_check_format only lets k_wmav_speech_only pass, so this never runs
	if (encoder->mode != k_wmav_speech_only)
	{
		int delay, value;

		if (encoder->music.create)
		{
			encoder->music_encoder = encoder->music.create();
			if (encoder->music_encoder == 0)
				return k_wmav_no_memory;
		}
		if (encoder->music.init)
		{
			HRESULT result = encoder->music.init(encoder->music_encoder, format->samples_per_second, format->channels, format->sample_bytes,
				format->bytes_per_second, &delay, &value, &encoder->music_buffer_size, &encoder->unused_music_value_count);

			if (result < 0)
			{
				if (encoder->music_encoder)
				{
					if (encoder->music.free == 0)
						return k_wmav_fail;
					encoder->music.free(encoder->music_encoder);
					encoder->music_encoder = 0;
				}
				return result;
			}
		}
		else
		{
			delay = 0;
			encoder->music_buffer_size = 0;
			value = 1;
			encoder->unused_music_value_count = 0;
		}
		if (encoder->unused_music_value_count > 0)
		{
			ALLOCATE(unused_music_values, encoder->unused_music_value_count * sizeof(int))
		}
		count = encoder->music_buffer_size;
		encoder->most_music_buffer_bytes = MAX((int)(encoder->frame_samples * encoder->superframe_frames * encoder->packet_superframes * encoder->bytes_per_second
			/ encoder->samples_per_second * (encoder->lookahead_packets + encoder->buffer_packets + 1)) - count, 0);
		encoder->music_buffer_bytes = 0;
		music_delay = delay;
		superframe_blocks = value;
	}
	encoder->field_71a8 = 0;
	encoder->unused_music_samples = (word)music_delay;
	for (i = 0; i < 32; i++)
		encoder->field_91b0[i] = 0;
	// 9. The output, with the past that the filters need in front
	encoder->superframe_length = encoder->frame_samples * encoder->superframe_frames;
	encoder->music_samples = music_delay;
	encoder->music_superframe_blocks = superframe_blocks;
	encoder->output_size = encoder->frame_samples * encoder->superframe_frames * encoder->packet_superframes + MAX(encoder->order + encoder->history_samples, music_delay) + k_spare_output;
	ALLOCATE(output_buffer, encoder->output_size * sizeof(float))
	encoder->output = encoder->output_buffer + MAX(encoder->order + encoder->history_samples, music_delay);
	encoder->first_type = k_superframe_speech;
	encoder->speech_started = 1;
	switch (encoder->samples_per_second)
	{
	case 22050:
		count = rate->most_lookahead_packets * 20 + 24;
		break;
	case 16000:
		count = rate->most_lookahead_packets * 10 + 14;
		break;
	case 11025:
		count = rate->most_lookahead_packets * 30 + 34;
		break;
	case 8000:
		count = rate->most_lookahead_packets * 15 + 19;
		break;
	default:
		return k_wmav_bad_format;
	}
	ALLOCATE(unused_lookahead_values, count * sizeof(int))
	encoder->input_position = 0;
	encoder->output_position = 0;
	// 10. The list of superframes for the packet and the lookahead, with one more in front and one after; the rate control; the analysis of
	// pitch and class for the parts of the whole input
	count = encoder->lookahead_samples / (encoder->superframe_frames * encoder->frame_samples) + encoder->packet_superframes;
	if (encoder->mode == k_wmav_music_mode_2 || encoder->mode == k_wmav_music_mode_0 || encoder->mode == k_wmav_music_mode_4)
		count = count * 3 / 2;
	ALLOCATE(superframes, (count + 2) * sizeof(s_wmav_superframe))
	encoder->superframes++;
	encoder->superframes[-1].is_transition = 0;
	encoder->superframes[-1].music_offset = -1;
	encoder->planned_superframes = count;
	if (encoder->mode == k_wmav_music_mode_2)
	{
		encoder->silence_at_music_level = 1;
		encoder->unvoiced_at_music_level = 1;
	}
	else
	{
		encoder->silence_at_music_level = 0;
		encoder->unvoiced_at_music_level = 0;
	}
	ALLOCATE(rate_control, sizeof(s_wmav_rate_control))
	if (rate_control_init(encoder))
		return k_wmav_fail;
	if (pitch_analysis_init(&encoder->pitch_analysis, encoder->samples_per_second, encoder->frame_samples, encoder->frame_parts, encoder->mode,
		rate->layout->pitch_window, rate->layout->pitch_decimation, (word)encoder->max_lag))
		return k_wmav_no_memory;
	ALLOCATE(part_analyses, encoder->part_analysis_count * sizeof(s_wmav_part))
	memset(encoder->part_analyses, 0, sizeof(encoder->part_analyses));     // as in the original: only the size of the pointer
	for (part = 0; part < encoder->part_analysis_count; part++)
		part_analysis_init(&encoder->part_analyses[part], &encoder->pitch_analysis, encoder->samples_per_second, (word)encoder->min_lag, rate->layout->pitch_decimation);
	// 11. The noted times of the input, and one more in front for a superframe before sample 0
	encoder->time_stamp_capacity = (word)(encoder->lookahead_samples / (encoder->superframe_frames * encoder->frame_samples) + encoder->packet_superframes);
	ALLOCATE(time_stamps, (encoder->time_stamp_capacity + 1) * sizeof(s_wmav_time_stamp))
	memset(encoder->time_stamps, 0, (encoder->time_stamp_capacity + 1) * sizeof(s_wmav_time_stamp));
	encoder->time_stamps++;
	encoder->time_stamps[-1].sample = -(encoder->superframe_frames * encoder->frame_samples);
	encoder->time_stamps[-1].time = encoder->time_stamps[-1].sample * k_time_units_per_second / encoder->samples_per_second;
	encoder->time_stamp_count = 0;
	return k_wmav_ok;
}

// Frees an encoder and its buffers; those that are missing are left out, but for `superframes` and `time_stamps`: both are moved
// back by one entry before the test, so a null pointer among them is no longer one. For `encoder` itself null is allowed.
// @retail 0x338e15
void __stdcall speech_encoder_delete(s_wmav_encoder *encoder)
{
	word i;

	if (encoder == 0)
		return;
	FREE(encoder->raw_input_buffer);
	FREE(encoder->input_buffer);
	FREE(encoder->filtered_buffer);
	for (i = 0; i < encoder->superframe_frames; i++)
	{
		if (encoder->filters && encoder->filters[i])
			speech_free(encoder->filters[i]);
		if (encoder->quantized_filters && encoder->quantized_filters[i])
			speech_free(encoder->quantized_filters[i]);
		if (encoder->reflections && encoder->reflections[i])
			speech_free(encoder->reflections[i]);
		if (encoder->quantized_lsfs && encoder->quantized_lsfs[i])
			speech_free(encoder->quantized_lsfs[i]);
		if (encoder->lsfs && encoder->lsfs[i])
			speech_free(encoder->lsfs[i]);
	}
	FREE(encoder->filters);
	FREE(encoder->quantized_filters);
	FREE(encoder->reflections);
	FREE(encoder->quantized_lsfs);
	FREE(encoder->lsfs);
	FREE(encoder->part_analyses);
	FREE(encoder->frame_pitches);
	FREE(encoder->frame_types);
	FREE(encoder->frame_correlations);
	FREE(encoder->unused_part_values);
	FREE(encoder->buffer);
	FREE(encoder->frame_bit_limits);
	FREE(encoder->frame_bits);
	FREE(encoder->most_frame_bits);
	FREE(encoder->unused_frame_values);
	FREE(encoder->left_buffer);
	FREE(encoder->output_buffer);
	FREE(encoder->unused_lookahead_values);
	if (encoder->mode != k_wmav_speech_only)
	{
		// these belong to modes with music; nothing in this build allocates them
		int count = encoder->part_analysis_count + 1;

		FREE(encoder->field_4664);
		FREE(encoder->field_4660);
		FREE(encoder->field_465c);
		FREE(encoder->field_463c);
		FREE(encoder->field_4640);
		FREE(encoder->field_4644);
		FREE(encoder->field_4648);
		FREE(encoder->field_464c);
		FREE(encoder->field_4658);
		FREE(encoder->field_4654);
		FREE(encoder->field_4668);
		encoder->part_energies -= count / 2;
		FREE(encoder->part_energies);
		encoder->part_types -= count / 2;
		FREE(encoder->part_types);
	}
	FREE(encoder->field_4634);
	FREE(encoder->searches);
	FREE(encoder->rate_control);
	FREE(encoder->mode_bits);
	// back to the start of the block, see speech_encoder_set_up
	encoder->superframes--;
	FREE(encoder->superframes);
	if (encoder->mode != k_wmav_speech_only)
	{
		if (encoder->music_encoder && encoder->music.free)
		{
			encoder->music.free(encoder->music_encoder);
			encoder->music_encoder = 0;
		}
		FREE(encoder->unused_music_values);
	}
	encoder->time_stamps--;
	FREE(encoder->time_stamps);
	pitch_analysis_free(&encoder->pitch_analysis);
	encoder->ready = 0;
	memset(encoder, 0, sizeof(s_wmav_encoder));
	speech_free(encoder);
}
