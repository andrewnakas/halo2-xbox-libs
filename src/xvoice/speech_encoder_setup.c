// Makes and frees an encoder: begin with speech_encoder_create, then speech_encoder_set_up, which gives it its format and all buffers.
// @flags /O1 /Oi
// @symbol __CIexp 0x372ffc
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);
double cos(double);
double exp(double);

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define k_history_samples 0x400                           // samples kept in front of the encoder's input
#define FREE(p) if (p) speech_free(p)

int encoder_make_mode_codes(void *table, const s_wmav_mode_bits *modes, dword samples_per_second);
void lsf_to_lpc(float *lsf, float *filter, int order);
void search_memory_init(void *memory, word order);
HRESULT rate_control_init(s_wmav_encoder *encoder);
int pitch_analysis_init(s_wmav_pitch_analysis *pitch, dword samples_per_second, word samples, word parts, int mode, dword filtered_count, int step, word max_lag);
void part_analysis_init(s_wmav_part *part, s_wmav_pitch_analysis *pitch, dword samples_per_second, word min_lag, int step);
void fourier_transform_real();
void fourier_inverse_real();
void pitch_analysis_free(s_wmav_pitch_analysis *pitch);

extern const word g_encoder_mode_count;

// Allocates an encoder, all zero. k_wmav_bad_argument without a place for the pointer, k_wmav_no_memory; speech_encoder_set_up must
// follow.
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

// Gives a new encoder its format, buffers and start values. k_wmav_bad_format for a format that the tables do not have, k_wmav_no_memory
// (k_wmav_fail for the first three buffers), k_wmav_fail for an encoder that is set up already. After a failure what is allocated stays
// with the encoder, and speech_encoder_delete frees it.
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
	// no buffer yet, for speech_encoder_delete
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
	// the format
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
	encoder->prediction_kind = (word)((format->flags >> 13) & 1);
	encoder->mean_kind = (word)((format->flags >> 14) & 1);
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
		encoder->post_filter_shape = (word)((format->flags >> 2) & 0xf);
		encoder->post_filter_tilt = (format->flags & k_wmav_flag_tilt) == k_wmav_flag_tilt;
		encoder->post_filter_high_pass = (byte)((format->flags >> 7) & 0xf);
	}
	else
		encoder->post_filter_enabled = 0;
	encoder->post_filter_unused = 127.0f / format->samples_per_second * 100.0f;
	encoder->post_filter_overlap_left = 0;
	// widths of the numbers in a packet's head
	encoder->packet_number_width = 4;
	encoder->joint_lsf_width = 1;
	encoder->end_bit_width = 1;
	encoder->superframe_count_width = rate->superframe_count_width;
	encoder->left_bits_width = rate->left_bits_width;
	encoder->header_bits = encoder->superframe_count_width + encoder->left_bits_width + encoder->packet_number_width + encoder->joint_lsf_width;
	encoder->wants_output = 1;
	encoder->state = k_encoder_new;
	// the input, three times: as it came, faded at music, and filtered; each with a history in front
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
	// the linear prediction: a filter, its line spectral frequencies and so on for each frame
	encoder->lag_window_bandwidth = rate->analysis->lag_window_bandwidth;
	encoder->order = encoder->filter_order;
	encoder->window_size = rate->analysis->window_size;
	encoder->filters = speech_allocate(encoder->superframe_frames * sizeof(float *));
	if (encoder->filters == 0)
		return k_wmav_no_memory;
	encoder->quantized_filters = speech_allocate(encoder->superframe_frames * sizeof(float *));
	if (encoder->quantized_filters == 0)
		return k_wmav_no_memory;
	encoder->reflections = speech_allocate(encoder->superframe_frames * sizeof(float *));
	if (encoder->reflections == 0)
		return k_wmav_no_memory;
	encoder->quantized_lsfs = speech_allocate(encoder->superframe_frames * sizeof(float *));
	if (encoder->quantized_lsfs == 0)
		return k_wmav_no_memory;
	encoder->lsfs = speech_allocate(encoder->superframe_frames * sizeof(float *));
	if (encoder->lsfs == 0)
		return k_wmav_no_memory;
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
		encoder->filters[i] = speech_allocate(encoder->filter_order * sizeof(float));
		if (encoder->filters[i] == 0)
			return k_wmav_no_memory;
		encoder->quantized_filters[i] = speech_allocate(encoder->filter_order * sizeof(float));
		if (encoder->quantized_filters[i] == 0)
			return k_wmav_no_memory;
		encoder->reflections[i] = speech_allocate(encoder->filter_order * sizeof(float));
		if (encoder->reflections[i] == 0)
			return k_wmav_no_memory;
		encoder->quantized_lsfs[i] = speech_allocate(encoder->filter_order * sizeof(float));
		if (encoder->quantized_lsfs[i] == 0)
			return k_wmav_no_memory;
		encoder->lsfs[i] = speech_allocate(encoder->filter_order * sizeof(float));
		if (encoder->lsfs[i] == 0)
			return k_wmav_no_memory;
	}
	// a Hamming window; the lag window is a Gaussian that widens the peaks of the spectrum by lag_window_bandwidth
	for (i = 0; i < (int)encoder->window_size; i++)
		encoder->window[i] = 0.54f - 0.46f * (float)cos(2 * i * 3.141592741f / encoder->window_size);
	for (i = 1; i < encoder->filter_order + 1; i++)
	{
		float x = i * encoder->lag_window_bandwidth * 6.283185482f / encoder->samples_per_second;

		encoder->lag_window[i] = (float)exp(x * x * -0.5);
	}
	// a little noise, so that the filter stays stable
	encoder->lag_window[0] = 1.00003f;
	for (i = 0; i < encoder->filter_order; i++)
		encoder->last_quantized_lsf[i] = encoder->last_lsf[i] = (float)(i + 1) / (float)(encoder->order * 2 + 2);
	lsf_to_lpc(encoder->last_lsf, encoder->last_filter, encoder->filter_order);
	// pitch and class
	encoder->max_lag = (int)((float)(encoder->samples_per_second * k_longest_lag_seconds) + 0.2f);
	encoder->history_samples = encoder->max_lag + k_lag_margin;
	encoder->min_lag = (int)((float)(encoder->samples_per_second * k_shortest_lag_seconds) + 0.2f);
	encoder->part_analysis_count = (encoder->input_size - encoder->history) * encoder->frame_parts / encoder->frame_samples - 1;
	encoder->last_part_type = encoder->pitched_count = encoder->silence_count = encoder->voiced_count = 0;
	encoder->last_part_pitch = encoder->samples_per_second * 0.005f;
	encoder->last_part_correlation = 0.1f;
	encoder->last_part_energy = 30.0f;
	encoder->average_pitches[0] = encoder->last_part_pitch;
	for (i = 1; i < 5; i++)
		encoder->average_pitches[i] = encoder->average_pitches[0];
	encoder->last_frame_pitch = encoder->average_pitches[0];
	encoder->last_frame_type = k_class_silence;
	encoder->frame_pitches = speech_allocate(encoder->superframe_frames * sizeof(int));
	if (encoder->frame_pitches == 0)
		return k_wmav_no_memory;
	encoder->frame_types = speech_allocate(encoder->superframe_frames * sizeof(int));
	if (encoder->frame_types == 0)
		return k_wmav_no_memory;
	encoder->frame_correlations = speech_allocate(encoder->superframe_frames * sizeof(int));
	if (encoder->frame_correlations == 0)
		return k_wmav_no_memory;
	encoder->part_samples = encoder->frame_samples / encoder->frame_parts;
	encoder->unused_part_values = speech_allocate(encoder->part_samples * sizeof(int));
	if (encoder->unused_part_values == 0)
		return k_wmav_no_memory;
	// the codes of the modes
	encoder->mode_bits = speech_allocate(g_encoder_mode_count * sizeof(s_wmav_bits));
	if (encoder->mode_bits == 0)
		return k_wmav_no_memory;
	tree = speech_find_mode_tree(encoder->samples_per_second, encoder->bytes_per_second, encoder->mode);
	if (tree == 0)
		return k_wmav_fail;
	if (encoder_make_mode_codes(encoder->mode_bits, tree->modes, encoder->samples_per_second))
		return k_wmav_fail;
	// the buffer of coded bits, bytes for all packets that may be saved up
	encoder->buffer_size = (encoder->lookahead_packets + encoder->buffer_packets + 1) * encoder->frame_samples * encoder->packet_superframes * encoder->superframe_frames
		* encoder->bytes_per_second / encoder->samples_per_second;
	encoder->buffer_bits = 0;
	encoder->packet_number = 0;
	encoder->buffer = speech_allocate(encoder->buffer_size);
	if (encoder->buffer == 0)
		return k_wmav_no_memory;
	encoder->frame_bit_limits = speech_allocate(encoder->superframe_frames * sizeof(int));
	if (encoder->frame_bit_limits == 0)
		return k_wmav_no_memory;
	encoder->frame_bits = speech_allocate(encoder->superframe_frames * sizeof(int));
	if (encoder->frame_bits == 0)
		return k_wmav_no_memory;
	encoder->most_frame_bits = speech_allocate(encoder->superframe_frames * sizeof(int));
	if (encoder->most_frame_bits == 0)
		return k_wmav_no_memory;
	encoder->unused_frame_values = speech_allocate(encoder->superframe_frames * sizeof(int));
	if (encoder->unused_frame_values == 0)
		return k_wmav_no_memory;
	encoder->left_bits = 0;
	encoder->left_samples = 0;
	encoder->left_size = (1 << encoder->left_bits_width) / 8 + 1;
	encoder->left_buffer = speech_allocate(encoder->left_size);
	if (encoder->left_buffer == 0)
		return k_wmav_no_memory;
	for (i = 0; i < k_wmav_most_superframes; i++)
		encoder->superframe_bits[i] = -1;
	encoder->superframe_count = 0;
	encoder->packets = 0;
	// the search for the excitation: at 8000 Hz one state for the frame and three for the modes that are tried, else one
	search_memory_init(encoder->memory, encoder->order);
	encoder->searches = speech_allocate(format->samples_per_second == 8000 ? 4 * sizeof(s_wmav_search) : sizeof(s_wmav_search));
	if (encoder->searches == 0)
		return k_wmav_no_memory;
	encoder->enough_signal_to_noise = 0.0f;
	if (encoder->samples_per_second == 8000)
	{
		if (encoder->bytes_per_second == 1000)
			encoder->enough_signal_to_noise = 8.0f;
		else if (encoder->bytes_per_second == 625)
			encoder->enough_signal_to_noise = 13.0f;
	}
	// the music encoder, which this build does not have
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
			encoder->unused_music_values = speech_allocate(encoder->unused_music_value_count * sizeof(int));
			if (encoder->unused_music_values == 0)
				return k_wmav_no_memory;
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
	// the output, with what the filters need in front
	encoder->superframe_length = encoder->frame_samples * encoder->superframe_frames;
	encoder->music_samples = music_delay;
	encoder->music_superframe_blocks = superframe_blocks;
	encoder->output_size = encoder->frame_samples * encoder->superframe_frames * encoder->packet_superframes + MAX(encoder->order + encoder->history_samples, music_delay) + 0x600;
	encoder->output_buffer = speech_allocate(encoder->output_size * sizeof(float));
	if (encoder->output_buffer == 0)
		return k_wmav_no_memory;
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
	encoder->unused_lookahead_values = speech_allocate(count * sizeof(int));
	if (encoder->unused_lookahead_values == 0)
		return k_wmav_no_memory;
	encoder->input_position = 0;
	encoder->output_position = 0;
	// the list of superframes, one more in front and one behind
	count = encoder->lookahead_samples / (encoder->superframe_frames * encoder->frame_samples) + encoder->packet_superframes;
	if (encoder->mode == k_wmav_music_mode_2 || encoder->mode == 0 || encoder->mode == 4)
		count = count * 3 / 2;
	encoder->superframes = speech_allocate((count + 2) * sizeof(s_wmav_superframe));
	if (encoder->superframes == 0)
		return k_wmav_no_memory;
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
	encoder->rate_control = speech_allocate(sizeof(s_wmav_rate_control));
	if (encoder->rate_control == 0)
		return k_wmav_no_memory;
	if (rate_control_init(encoder))
		return k_wmav_fail;
	if (pitch_analysis_init(&encoder->pitch_analysis, encoder->samples_per_second, encoder->frame_samples, encoder->frame_parts, encoder->mode,
		rate->layout->pitch_window, rate->layout->pitch_decimation, (word)encoder->max_lag))
		return k_wmav_no_memory;
	encoder->part_analyses = speech_allocate(encoder->part_analysis_count * sizeof(s_wmav_part));
	if (encoder->part_analyses == 0)
		return k_wmav_no_memory;
	memset(encoder->part_analyses, 0, sizeof(encoder->part_analyses));     // as in the original: only the size of the pointer
	for (part = 0; part < encoder->part_analysis_count; part++)
		part_analysis_init(&encoder->part_analyses[part], &encoder->pitch_analysis, encoder->samples_per_second, (word)encoder->min_lag, rate->layout->pitch_decimation);
	// times of the input, one more in front: as if the input had begun a superframe earlier at time 0
	encoder->time_stamp_capacity = (word)(encoder->lookahead_samples / (encoder->superframe_frames * encoder->frame_samples) + encoder->packet_superframes);
	encoder->time_stamps = speech_allocate((encoder->time_stamp_capacity + 1) * sizeof(s_wmav_time_stamp));
	if (encoder->time_stamps == 0)
		return k_wmav_no_memory;
	memset(encoder->time_stamps, 0, (encoder->time_stamp_capacity + 1) * sizeof(s_wmav_time_stamp));
	encoder->time_stamps++;
	encoder->time_stamps[-1].sample = -(encoder->superframe_frames * encoder->frame_samples);
	encoder->time_stamps[-1].time = encoder->time_stamps[-1].sample * k_time_units_per_second / encoder->samples_per_second;
	encoder->time_stamp_count = 0;
	return k_wmav_ok;
}

// Frees an encoder and all of its buffers, as many as there are. Does nothing for a null pointer.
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
		// these belong to the search for music; nothing in this build allocates them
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
