// Makes and frees an encoder: begin with speech_encoder_create, then speech_encoder_set_up, which gives it its format, all
// buffers and the start values.
// @flags /O1 /Oi
// @symbol __CIexp 0x372ffc
#include "wmav_functions.h"

// The superframes that a packet and the lookahead can hold.
#define PACKET_AND_LOOKAHEAD_SUPERFRAMES \
	(encoder->lookahead_samples / (encoder->superframe_frames * encoder->frame_samples) + encoder->packet_superframes)

void *memset(void *, int, unsigned int);
double cos(double);
double exp(double);

#define k_history_samples 0x400                           // samples kept in front of the encoder's input
#define k_first_pitch_seconds 0.005f                      // the pitch before the first part: 200 Hz
#define k_spare_output 0x600                              // samples of the output buffer after the packet; what for, is not known
#define FREE(p) if (p) speech_free(p)

// Allocates a buffer of the encoder; without memory the function ends.
#define ALLOCATE(buffer, size) \
	encoder->buffer = speech_allocate(size); \
	if (encoder->buffer == 0) \
		return k_wmav_no_memory;

// Allocates one of the three inputs for speech_encoder_set_up, `size` numbers, and sets its history to 0. Without memory the function ends, with
// another error than ALLOCATE.
#define ALLOCATE_INPUT(buffer, size, type) \
	encoder->buffer = speech_allocate(size * sizeof(type)); \
	if (encoder->buffer == 0) \
		return k_wmav_fail; \
	for (i = 0; i < encoder->history; i++) \
		encoder->buffer[i] = 0;

extern const word g_encoder_mode_count;

// Allocates an encoder, clears it and gives it both Fourier transforms; speech_encoder_set_up must follow.
// Returns k_wmav_bad_argument if `out` is null, k_wmav_no_memory if there is no room.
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

// The length of unused_lookahead_values: `n` for each packet that the lookahead can have, `n` more for the packet itself, and four.
#define LOOKAHEAD_VALUES(n) (rate->most_lookahead_packets * (n) + (n) + 4)

// Sets all buffers to null, for speech_encoder_delete, which must know what there is to free if the set-up fails.
static __forceinline void forget_buffers(s_wmav_encoder *encoder)
{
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
}

// Copies the format into the encoder.
static __forceinline void take_format(s_wmav_encoder *encoder, const s_wmav_format *format)
{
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
}

// Takes the settings of the post filter out of the format's flags. Returns k_wmav_fail if they name no length for its steps.
static __forceinline HRESULT take_post_filter(s_wmav_encoder *encoder, const s_wmav_format *format)
{
	if (format->flags & k_wmav_flag_post_filter)
	{
		encoder->post_filter_enabled = 1;
		if (format->flags & k_wmav_flag_by_part)
			encoder->post_filter_by_part = 1;
		else
		{
			encoder->post_filter_by_part = 0;
			CHOOSE_POST_FILTER_STEPS(encoder)
			else
				return k_wmav_fail;
		}
		encoder->post_filter_shape = (word)((format->flags >> k_wmav_shape_bit) & 0xf);
		encoder->post_filter_tilt = (format->flags & k_wmav_flag_tilt) == k_wmav_flag_tilt;
		encoder->post_filter_high_pass = (byte)((format->flags >> k_wmav_high_pass_bit) & 0xf);
	}
	else
		encoder->post_filter_enabled = 0;
	return k_wmav_ok;
}

// Sets the range of the pitch lags, and what counts as the pitch and the class before the first part; allocates what the frames and parts note of
// both.
static __forceinline HRESULT set_up_pitch(s_wmav_encoder *encoder)
{
	int i;

	encoder->max_lag = (int)((float)(encoder->samples_per_second * k_longest_lag_seconds) + 0.2f);
	encoder->history_samples = encoder->max_lag + k_lag_margin;
	encoder->min_lag = (int)((float)(encoder->samples_per_second * k_shortest_lag_seconds) + 0.2f);
	encoder->part_analysis_count = (encoder->input_size - encoder->history) * encoder->frame_parts / encoder->frame_samples - 1;
	encoder->pitched_count = encoder->silence_count = encoder->voiced_count = 0;
	encoder->last_part_type = k_class_silence;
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
	return k_wmav_ok;
}

// Allocates the states of the search for the excitation: at 8000 Hz one for the frame and one for each of up to three modes that are tried, else only
// one. At 8000 Hz with 625 or 1000 bytes a second there is also a signal to noise ratio that is good enough.
static __forceinline HRESULT set_up_searches(s_wmav_encoder *encoder, const s_wmav_format *format)
{
	search_memory_init(encoder->memory, encoder->order);
	ALLOCATE(searches, format->samples_per_second == 8000 ? (1 + k_most_mode_choices) * sizeof(s_wmav_search) : sizeof(s_wmav_search))
	encoder->enough_signal_to_noise = 0.0f;
	if (encoder->samples_per_second == 8000)
	{
		if (encoder->bytes_per_second == 1000)
			encoder->enough_signal_to_noise = 8.0f;
		else if (encoder->bytes_per_second == 625)
			encoder->enough_signal_to_noise = 13.0f;
	}
	return k_wmav_ok;
}

// Sets how many bits the numbers in the head of a packet have, and how long the head is.
static __forceinline void choose_widths(s_wmav_encoder *encoder, const s_wmav_rate *rate)
{
	encoder->packet_number_width = 4;
	encoder->joint_lsf_width = 1;
	encoder->end_bit_width = 1;
	encoder->superframe_count_width = rate->superframe_count_width;
	encoder->left_bits_width = rate->left_bits_width;
	encoder->header_bits = encoder->superframe_count_width + encoder->left_bits_width + encoder->packet_number_width + encoder->joint_lsf_width;
}

// Allocates for each frame a filter, its reflection coefficients and its line spectral frequencies, and the filter and the frequencies once more
// as the decoder will know them (quantized); makes the two windows of the analysis, and the filter and frequencies that count as the last ones
// before the first frame.
static __forceinline HRESULT set_up_prediction(s_wmav_encoder *encoder, const s_wmav_rate *rate)
{
	int i, n;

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
	for (n = 0; n < (int)encoder->window_size; n++)
		encoder->window[n] = 0.54f - 0.46f * (float)cos(2 * n * 3.141592741f / encoder->window_size);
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
	return k_wmav_ok;
}

// Sets whether speech without voice and silence count as loud as music for the rate control: only in one of the music modes.
static __forceinline void choose_levels(s_wmav_encoder *encoder)
{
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
}

// Clears the noted times and puts one more in front of them, for a superframe before sample 0.
static __forceinline void start_times(s_wmav_encoder *encoder)
{
	memset(encoder->time_stamps, 0, (encoder->time_stamp_capacity + 1) * sizeof(s_wmav_time_stamp));
	encoder->time_stamps++;
	encoder->time_stamps[-1].sample = -(encoder->superframe_frames * encoder->frame_samples);
	encoder->time_stamps[-1].time = encoder->time_stamps[-1].sample * k_time_units_per_second / encoder->samples_per_second;
	encoder->time_stamp_count = 0;
}

// Allocates the lists with a number of bits for each frame of a superframe.
static __forceinline HRESULT allocate_frame_bits(s_wmav_encoder *encoder)
{
	ALLOCATE(frame_bit_limits, encoder->superframe_frames * sizeof(int))
	ALLOCATE(frame_bits, encoder->superframe_frames * sizeof(int))
	ALLOCATE(most_frame_bits, encoder->superframe_frames * sizeof(int))
	ALLOCATE(unused_frame_values, encoder->superframe_frames * sizeof(int))
	return k_wmav_ok;
}

// Allocates the bits that stay over from one packet to the next one; there are none yet.
static __forceinline HRESULT allocate_left(s_wmav_encoder *encoder)
{
	encoder->left_bits = 0;
	encoder->left_samples = 0;
	encoder->left_size = (1 << encoder->left_bits_width) / 8 + 1;
	ALLOCATE(left_buffer, encoder->left_size)
	return k_wmav_ok;
}

// Prepares the analysis of each part of the input.
static __forceinline void start_parts(s_wmav_encoder *encoder, const s_wmav_rate *rate)
{
	int part;

	memset(encoder->part_analyses, 0, sizeof(encoder->part_analyses));     // as in the original: only the size of a pointer; all of it was cleared before
	for (part = 0; part < encoder->part_analysis_count; part++)
		part_analysis_init(&encoder->part_analyses[part], &encoder->pitch_analysis, encoder->samples_per_second, (word)encoder->min_lag,
			rate->layout->pitch_decimation);
}

// Gives a new encoder its format, buffers and start values. Returns k_wmav_fail for a null pointer or an encoder that was set up before,
// which stays as it is; k_wmav_bad_format for a format that speech_check_format does not accept; k_wmav_no_memory if a buffer cannot be
// allocated, but k_wmav_fail for the first three; k_wmav_fail also if the steps of the post filter, the mode codes or the rate control
// make no sense. As in the original `ready` is set before the format is tested and the buffers are allocated: after an error in these steps
// a second try fails too, and speech_encoder_delete, which is all that is left then, frees a wrong address (see there).
// @retail 0x337f67
HRESULT __stdcall speech_encoder_set_up(void *handle, s_wmav_format *format)
{
	s_wmav_encoder *encoder = handle;
	int music_delay = 0;
	int superframe_blocks = 1;
	const s_wmav_rate *rate;
	const s_wmav_mode_tree *tree;
	HRESULT result;
	int i, music_buffer_bytes, lookahead_values, planned;

	if (encoder == 0 || format == 0 || encoder->ready)
		return k_wmav_fail;
	// 1. No buffer yet, for speech_encoder_delete
	encoder->ready = 1;
	forget_buffers(encoder);
	// 2. The format, the settings of the post filter, and the widths of the numbers in a packet's head
	if (speech_check_format(format))
		return k_wmav_bad_format;
	rate = speech_find_rate(format->samples_per_second, format->channels, format->bytes_per_second);
	if (rate == 0)
		return k_wmav_bad_format;
	encoder_clear_music_functions(&encoder->music);
	take_format(encoder, format);
	result = take_post_filter(encoder, format);
	if (result)
		return result;
	encoder->post_filter_unused = 127.0f / format->samples_per_second * 100.0f;
	encoder->post_filter_overlap_left = 0;
	choose_widths(encoder, rate);
	encoder->wants_output = 1;
	encoder->state = k_encoder_new;
	// 3. The input, three times: as it came, faded where music and speech meet, and filtered. Each has a history in front
	encoder->packet_samples = encoder->frame_samples * encoder->packet_superframes * encoder->superframe_frames;
	encoder->history = k_history_samples;
	encoder->input_size = encoder->packet_samples + encoder->lookahead_samples + encoder->history;
	encoder->input_end = encoder->input_size;
	ALLOCATE_INPUT(raw_input_buffer, encoder->input_size, short)
	encoder->raw_input = encoder->raw_input_buffer + encoder->history;
	encoder->input_count = 0;
	ALLOCATE_INPUT(input_buffer, encoder->input_size, short)
	encoder->input = encoder->input_buffer + encoder->history;
	encoder->filtered_size = encoder->input_size;
	ALLOCATE_INPUT(filtered_buffer, encoder->filtered_size, float)
	memset(encoder->high_pass_state, 0, sizeof(encoder->high_pass_state));
	encoder->filtered = encoder->filtered_buffer + encoder->history;
	// 4. The linear prediction
	result = set_up_prediction(encoder, rate);
	if (result)
		return result;
	// 5. Pitch and class
	result = set_up_pitch(encoder);
	if (result)
		return result;
	// 6. The codes of the modes, the buffer of coded bits for all packets that may be saved up, and the bits that the rate control gives out
	ALLOCATE(mode_bits, g_encoder_mode_count * sizeof(s_wmav_bits))
	tree = speech_find_mode_tree(encoder->samples_per_second, encoder->bytes_per_second, encoder->mode);
	if (tree == 0)
		return k_wmav_fail;
	if (encoder_make_mode_codes(encoder->mode_bits, tree->modes, encoder->samples_per_second))
		return k_wmav_fail;
	encoder->buffer_size = (encoder->lookahead_packets + encoder->buffer_packets + 1) * encoder->frame_samples
		* encoder->packet_superframes * encoder->superframe_frames
		* encoder->bytes_per_second / encoder->samples_per_second;
	encoder->buffer_bits = 0;
	encoder->packet_number = 0;
	ALLOCATE(buffer, encoder->buffer_size)
	result = allocate_frame_bits(encoder);
	if (result)
		return result;
	result = allocate_left(encoder);
	if (result)
		return result;
	for (i = 0; i < k_wmav_most_superframes; i++)
		encoder->superframe_bits[i] = -1;
	encoder->superframe_count = 0;
	encoder->packets = 0;
	// 7. The search for the excitation
	result = set_up_searches(encoder, format);
	if (result)
		return result;
	// 8. The music encoder, which this build does not have: speech_check_format only lets k_wmav_speech_only pass, so this never runs
	if (encoder->mode != k_wmav_speech_only)
	{
		int delay, blocks;

		if (encoder->music.create)
		{
			encoder->music_encoder = encoder->music.create();
			if (encoder->music_encoder == 0)
				return k_wmav_no_memory;
		}
		if (encoder->music.init)
		{
			result = encoder->music.init(encoder->music_encoder, format->samples_per_second, format->channels, format->sample_bytes,
				format->bytes_per_second, &delay, &blocks, &encoder->music_buffer_size, &encoder->unused_music_value_count);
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
			blocks = 1;
			encoder->unused_music_value_count = 0;
		}
		if (encoder->unused_music_value_count > 0)
		{
			ALLOCATE(unused_music_values, encoder->unused_music_value_count * sizeof(int))
		}
		music_buffer_bytes = encoder->music_buffer_size;
		encoder->most_music_buffer_bytes = MAX((int)(encoder->frame_samples * encoder->superframe_frames * encoder->packet_superframes * encoder->bytes_per_second
			/ encoder->samples_per_second * (encoder->lookahead_packets + encoder->buffer_packets + 1)) - music_buffer_bytes, 0);
		encoder->music_buffer_bytes = 0;
		music_delay = delay;
		superframe_blocks = blocks;
	}
	encoder->field_71a8 = 0;
	encoder->unused_music_samples = (word)music_delay;
	for (i = 0; i < 32; i++)
		encoder->field_91b0[i] = 0;
	// 9. The output, with the past that the filters need in front
	encoder->superframe_length = encoder->frame_samples * encoder->superframe_frames;
	encoder->music_samples = music_delay;
	encoder->music_superframe_blocks = superframe_blocks;
	encoder->output_size = encoder->frame_samples * encoder->superframe_frames * encoder->packet_superframes
		+ MAX(encoder->order + encoder->history_samples, music_delay) + k_spare_output;
	ALLOCATE(output_buffer, encoder->output_size * sizeof(float))
	encoder->output = encoder->output_buffer + MAX(encoder->order + encoder->history_samples, music_delay);
	encoder->first_type = k_superframe_speech;
	encoder->speech_started = 1;
	switch (encoder->samples_per_second)
	{
	case 22050:
		lookahead_values = LOOKAHEAD_VALUES(20);
		break;
	case 16000:
		lookahead_values = LOOKAHEAD_VALUES(10);
		break;
	case 11025:
		lookahead_values = LOOKAHEAD_VALUES(30);
		break;
	case 8000:
		lookahead_values = LOOKAHEAD_VALUES(15);
		break;
	default:
		return k_wmav_bad_format;
	}
	ALLOCATE(unused_lookahead_values, lookahead_values * sizeof(int))
	encoder->input_position = 0;
	encoder->output_position = 0;
	// 10. The list of superframes for the packet and the lookahead, with one more in front and one after; the rate control; the analysis of
	// pitch and class for the parts of the whole input
	planned = PACKET_AND_LOOKAHEAD_SUPERFRAMES;
	if (encoder->mode == k_wmav_music_mode_2 || encoder->mode == k_wmav_music_mode_0 || encoder->mode == k_wmav_music_mode_4)
		planned = planned * 3 / 2;
	ALLOCATE(superframes, (planned + 2) * sizeof(s_wmav_superframe))
	encoder->superframes++;
	encoder->superframes[-1].is_transition = 0;
	encoder->superframes[-1].music_offset = k_no_music_offset;
	encoder->planned_superframes = planned;
	choose_levels(encoder);
	ALLOCATE(rate_control, sizeof(s_wmav_rate_control))
	if (rate_control_init(encoder))
		return k_wmav_fail;
	if (pitch_analysis_init(&encoder->pitch_analysis, encoder->samples_per_second, encoder->frame_samples, encoder->frame_parts, encoder->mode,
		rate->layout->pitch_window, rate->layout->pitch_decimation, (word)encoder->max_lag))
		return k_wmav_no_memory;
	ALLOCATE(part_analyses, encoder->part_analysis_count * sizeof(s_wmav_part))
	start_parts(encoder, rate);
	// 11. The noted times of the input, and one more in front for a superframe before sample 0
	encoder->time_stamp_capacity = (word)(PACKET_AND_LOOKAHEAD_SUPERFRAMES);
	ALLOCATE(time_stamps, (encoder->time_stamp_capacity + 1) * sizeof(s_wmav_time_stamp))
	start_times(encoder);
	return k_wmav_ok;
}

// Frees an encoder and its buffers. For `encoder` itself null is allowed, and buffers that are missing are left out, but for two,
// and in modes with music for two more. As in the original `superframes` and `time_stamps`, and with music part_energies and
// part_types, are moved back to the start of their blocks before the test for null, so if they were never allocated a wrong
// address near the end of the address space is freed. time_stamps is the last buffer that speech_encoder_set_up allocates, so
// this happens to every encoder whose set-up has not come to its end, for example because memory ran out.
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
