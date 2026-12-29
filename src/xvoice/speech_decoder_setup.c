// Makes, resets and frees a decoder: begin with speech_decoder_create, then speech_decoder_init, which calls
// speech_decoder_set_up for the format, the buffers and the start values.
// @flags /O1 /Oi
#include "wmav_lib.h"

#define k_first_pitch 40                                  // samples; the pitch before the first frame
#define k_most_mode_code_bits 16                          // the longest code of a frame's mode
#define k_superframe_extra_bits (1 + k_short_samples_width + 1 + 4) // the two flags of a superframe, its count of samples, the length of its padding

#define CLEAR_MUSIC_FUNCTIONS(decoder) \
	decoder->functions.create = 0; \
	decoder->functions.init = 0; \
	decoder->functions.decode = 0; \
	decoder->functions.get_pcm = 0; \
	decoder->functions.reset = 0; \
	decoder->functions.restart = 0; \
	decoder->functions.start_superframe = 0; \
	decoder->functions.free = 0;

// Fills in line spectral frequencies that are evenly spaced, those of a flat spectrum. The unit is the sample rate, so they lie below 0.5.
#define FILL_EVEN_LSF(to) \
	for (i = 0; i < decoder->order; i++) \
		to[i] = (float)(i + 1) / (float)(decoder->order * 2 + 2);

// Allocates a buffer of the decoder; without memory the function ends.
#define ALLOCATE(buffer, size) \
	decoder->buffer = speech_allocate(size); \
	if (decoder->buffer == 0) \
		return k_wmav_no_memory;

// Frees a buffer for each frame of a superframe, and the list of them.
#define FREE_FRAME_BUFFERS(list) \
	if (decoder->list) \
	{ \
		for (i = 0; i < decoder->superframe_frames; i++) \
		{ \
			if (decoder->list[i]) \
			{ \
				speech_free(decoder->list[i]); \
				decoder->list[i] = 0; \
			} \
		} \
		speech_free(decoder->list); \
		decoder->list = 0; \
	}

void *memset(void *, int, unsigned int);

HRESULT decoder_read_mode_tree(s_wmav_decoder *decoder, s_wmav_format *format);
void float_clear(float *values, word count);
word bits_for_count(dword value);
short decoder_mode_bits(s_wmav_decoder *decoder, int mode);
HRESULT speech_decoder_set_up(s_wmav_decoder *decoder, s_wmav_format *format);
void __stdcall speech_decoder_delete(s_wmav_decoder *decoder);
void fourier_transform_real();
void fourier_inverse_real();

// Clears the table of the music decoder's functions: this build has no music decoder.
// @retail 0x33aaa4
void decoder_clear_music_functions(s_wmav_decoder *decoder)
{
	CLEAR_MUSIC_FUNCTIONS(decoder)
}

// Allocates a decoder, clears it and gives it both Fourier transforms; speech_decoder_init must follow. A decoder that `out`
// points to already is deleted first, so the caller sets the pointer to 0 before the first call. k_wmav_fail if `out` is
// null, k_wmav_no_memory if there is no room.
// @retail 0x33b912
HRESULT __stdcall speech_decoder_create(s_wmav_decoder **out)
{
	s_wmav_decoder *decoder;

	if (out == 0)
		return k_wmav_fail;
	if (*out)
	{
		speech_decoder_delete(*out);
		*out = 0;
	}
	decoder = speech_allocate(sizeof(s_wmav_decoder));
	if (decoder != 0)
	{
		memset(decoder, 0, sizeof(s_wmav_decoder));
		decoder->superframe_data = 0;
		decoder->output_buffer = 0;
		decoder->unused_filters = 0;
		decoder->lsfs = 0;
		decoder->excitation_history = 0;
		decoder->samples = 0;
		decoder->ready = 0;
		decoder->forward_fft = fourier_transform_real;
		decoder->inverse_fft = fourier_inverse_real;
		CLEAR_MUSIC_FUNCTIONS(decoder)
		*out = decoder;
		return k_wmav_ok;
	}
	return k_wmav_no_memory;
}

// Sets a decoder up for a format. Some fields of the format are not taken from the caller but written: samples of a frame,
// frames of a superframe, buffer_packets, and field_30 if its flag is not set. k_wmav_bad_argument without a decoder,
// k_wmav_fail if the tag is not k_wmav_tag, k_wmav_no_memory if a music decoder cannot be made; else the result of
// speech_decoder_set_up.
// @retail 0x33b9cd
HRESULT __stdcall speech_decoder_init(s_wmav_decoder *decoder, s_wmav_format *format)
{
	HRESULT result;
	int flag_20;

	if (decoder == 0)
		return k_wmav_bad_argument;
	if (format->tag == k_wmav_tag)
	{
		format->frame_samples = k_most_frame_samples;                 // as in all formats
		format->superframe_frames = k_most_superframe_frames;
		if ((format->flags & k_wmav_flag_field_30) == 0)
			format->field_30 = 16;
		flag_20 = (format->flags >> k_wmav_20_bit) & 1;
		decoder_clear_music_functions(decoder);
		if (decoder->functions.create)
		{
			decoder->music_decoder = decoder->functions.create();
			if (decoder->music_decoder == 0)
				return k_wmav_no_memory;
		}
		if (decoder->functions.init)
		{
			result = decoder->functions.init(decoder->music_decoder, 3, format->samples_per_second, format->channels, format->bytes_per_second,
				format->packet_size, 16, 4, format->field_30, flag_20, 1, &decoder->music_frame_samples);
			if (result < 0)
			{
				if (decoder->music_decoder && decoder->functions.free)
				{
					decoder->functions.free(decoder->music_decoder);
					decoder->music_decoder = 0;
				}
				return result;
			}
		}
		else
			decoder->music_frame_samples = 0;
		return speech_decoder_set_up(decoder, format);
	}
	return k_wmav_fail;
}

// Gives a decoder its format, buffers and start values. k_wmav_fail for a null pointer or if it was done before (`ready`),
// k_wmav_bad_format if the lengths of the mode codes make no sense, k_wmav_no_memory if a buffer cannot be allocated. After
// an error speech_decoder_delete frees what was allocated. As in the original `ready` is set before the last buffer is
// allocated; if that one fails, a second try fails too.
// @retail 0x33ac36
HRESULT speech_decoder_set_up(s_wmav_decoder *decoder, s_wmav_format *format)
{
	HRESULT result;
	short i;
	int bits, count;
	word frames;
	float lag_range_128th;

	if (decoder == 0 || format == 0 || decoder->ready)
		return k_wmav_fail;
	// 1. What the flags say: the post filter, the order of the linear prediction, the choice of tables
	if (format->flags & k_wmav_flag_post_filter)
	{
		decoder->post_filter_enabled = 1;
		if (format->flags & k_wmav_flag_by_part)
			decoder->post_filter_by_part = 1;
		else
		{
			decoder->post_filter_by_part = 0;
			decoder->post_filter_step_share = 0.25f;
			decoder->post_filter_step_samples = 40;
			decoder->post_filter_steps = 4;
			if (format->flags & k_wmav_flag_step_20)
			{
				decoder->post_filter_step_samples = 20;
				decoder->post_filter_steps = 8;
				decoder->post_filter_step_share = 0.125f;
			}
			else if (format->flags & k_wmav_flag_step_40)
			{
				decoder->post_filter_step_samples = 40;
				decoder->post_filter_steps = 4;
				decoder->post_filter_step_share = 0.25f;
			}
			else if (format->flags & k_wmav_flag_step_80)
			{
				decoder->post_filter_step_samples = 80;
				decoder->post_filter_steps = 2;
				decoder->post_filter_step_share = 0.5f;
			}
		}
		decoder->post_filter_shape = (word)((format->flags >> k_wmav_shape_bit) & 0xf);
		decoder->post_filter_tilt = (format->flags & k_wmav_flag_tilt) == k_wmav_flag_tilt;
		decoder->post_filter_high_pass = (byte)((format->flags >> k_wmav_high_pass_bit) & 0xf);
	}
	else
	{
		decoder->post_filter_enabled = 0;
		decoder->post_filter_by_part = 1;
	}
	decoder->with_music = (format->flags >> k_wmav_music_bit) & 1;
	if (format->flags & k_wmav_flag_order_16)
		decoder->order = 16;
	else
		decoder->order = 10;
	decoder->prediction_kind = (word)((format->flags >> k_wmav_prediction_bit) & 1);
	decoder->mean_kind = (word)((format->flags >> k_wmav_mean_bit) & 1);
	format->buffer_packets = (word)((format->flags >> k_wmav_buffer_bit) & 0xf);
	result = decoder_read_mode_tree(decoder, format);
	if (result != 0)
		return result;
	// 2. The numbers of the format, and the widths in bits of the numbers in the stream
	decoder->field_10 = format->field_24;
	decoder->channels = format->channels;
	decoder->samples_per_second = format->samples_per_second;
	decoder->packet_size = format->packet_size;
	decoder->sample_bytes = format->sample_bytes;
	decoder->frame_samples = format->frame_samples;
	frames = format->superframe_frames;
	decoder->superframe_frames = frames;
	decoder->buffer_packets = format->buffer_packets;
	decoder->joint_lsf = 1;
	if (decoder->order == 10)
	{
		decoder->single_lsf_bits = k_single_lsf_bits_10;
		decoder->joint_lsf_bits = k_joint_lsf_bits_10;
	}
	else if (decoder->order == 16)
	{
		decoder->single_lsf_bits = k_single_lsf_bits_16;
		decoder->joint_lsf_bits = k_joint_lsf_bits_16;
	}
	decoder->superframe_count_width = 6;
	decoder->left_bits_width = (word)bits_for_count(decoder->packet_size * 8);
	decoder->unused_packet_size = decoder->packet_size;
	decoder->packet_number_width = 4;
	decoder->joint_lsf_width = 1;
	decoder->music_length_width = (word)bits_for_count(decoder->music_frame_samples * 2 / k_music_length_unit);
	decoder->field_1c = 0;
	decoder->field_20 = 0;
	decoder->field_24 = 0;
	decoder->packet_number = 0;
	decoder->state = k_decoder_new;
	decoder->skip_bits = 0;
	// 3. A list of line spectral frequencies for each frame, and the ones in front of the first frame
	ALLOCATE(unused_filters, decoder->superframe_frames * sizeof(float *))
	for (i = 0; i < decoder->superframe_frames; i++)
		decoder->unused_filters[i] = 0;
	ALLOCATE(lsfs, decoder->superframe_frames * sizeof(float *))
	for (i = 0; i < decoder->superframe_frames; i++)
		decoder->lsfs[i] = 0;
	for (i = 0; i < decoder->superframe_frames; i++)
	{
		ALLOCATE(unused_filters[i], decoder->order * sizeof(float))
	}
	for (i = 0; i < decoder->superframe_frames; i++)
	{
		ALLOCATE(lsfs[i], decoder->order * sizeof(float))
	}
	FILL_EVEN_LSF(decoder->last_superframe_lsf)
	// 4. The old excitation and the other memories. Then the lags: their limits and how their codes are spread, as in search_code_frame
	decoder->max_lag = (int)((float)(decoder->samples_per_second * k_longest_lag_seconds) + 0.2f);
	decoder->min_lag = (int)((float)(decoder->samples_per_second * k_shortest_lag_seconds) + 0.2f);
	decoder->history_samples = decoder->max_lag + k_lag_margin;
	ALLOCATE(excitation_history, decoder->history_samples * sizeof(float))
	decoder->seed = 0;
	float_clear(decoder->excitation_history, (word)decoder->history_samples);
	decoder->last_type = k_class_unvoiced;
	decoder->last_pitch = k_first_pitch;
	float_clear(decoder->output_history, decoder->order);
	for (count = 0; count < k_post_filter_state; count++)
		decoder->post_filter[count] = 0;
	FILL_EVEN_LSF(decoder->last_lsf)
	for (i = 0; i < k_gain_factors; i++)
		decoder->gain_factors[i] = 1.0f;
	lag_range_128th = (float)((decoder->max_lag - decoder->min_lag) * (1.0 / 128.0));
	decoder->first_lag = (short)decoder->min_lag;
	decoder->quarter_lags_end = (short)(lag_range_128th * k_quarter_lags_end);
	decoder->half_lags_end = (short)(lag_range_128th * k_half_lags_end);
	decoder->last_lag = (short)(decoder->max_lag - 1);
	decoder->lag_difference_range = (word)((int)lag_range_128th << 5);
	decoder->lag_codes = (short)(decoder->last_lag + (decoder->quarter_lags_end - (word)decoder->min_lag * 2) * 2 + decoder->half_lags_end + 1);
	decoder->lowest_lag = -(decoder->lag_difference_range >> 1);
	decoder->highest_lag = (decoder->lag_difference_range >> 1) - 1;
	decoder->lag_width = (word)bits_for_count(decoder->lag_codes);
	decoder->lag_difference_width = (word)bits_for_count(decoder->lag_difference_range);
	decoder->pitch_width = (word)bits_for_count(decoder->max_lag - decoder->min_lag);
	decoder->after_speech = 1;
	decoder->first_kind_pending = 1;
	// 5. Room for the bits of a superframe in the richest mode, rounded up to bytes
	if (decoder->joint_lsf)
		bits = decoder->joint_lsf_bits;
	else
		bits = decoder->single_lsf_bits * decoder->superframe_frames;
	decoder->superframe_size = (dword)((decoder_mode_bits(decoder, _mode_8k_lags_8x7) + k_most_mode_code_bits) * decoder->superframe_frames + bits
		+ k_superframe_extra_bits + 7) / 8;
	ALLOCATE(superframe_data, decoder->superframe_size)
	decoder->superframe_bits = 0;
	// 6. The output: a superframe, and in front of it the end of the one before, for the filters
	decoder->output_size = decoder->frame_samples * decoder->superframe_frames + decoder->order + decoder->history_samples;
	ALLOCATE(output_buffer, decoder->output_size * sizeof(float))
	decoder->output = decoder->output_buffer + decoder->order + decoder->history_samples;
	decoder->next_packet_lost = 0;
	decoder->ready = 1;
	decoder->speech_read = 0;
	decoder->speech_count = 0;
	decoder->superframe_ready = 0;
	decoder->superframes = 0;
	decoder->music_begins = 0;
	decoder->music = 0;
	// 7. Music, times and the stream
	if (decoder->samples)
		speech_free(decoder->samples);
	decoder->sample_capacity = decoder->music_frame_samples + decoder->music_frame_samples / 2;
	ALLOCATE(samples, decoder->sample_capacity * sizeof(short))
	memset(decoder->samples, 0, decoder->sample_capacity * sizeof(short));
	decoder->music_tail = decoder->samples;
	memset(decoder->blend_histories, 0, decoder->order * sizeof(float));
	decoder->blend_weight = 0.0f;
	decoder->music_begin_pending = 0;
	decoder->blend_blocks = 0;
	decoder->is_blending = 0;
	decoder->music_tail_count = 0;
	decoder->post_filter_overlap_left = 0;
	decoder->music_flush = 0;
	decoder->packet_superframes = 0;
	decoder->stream.read = 0;
	decoder->stream.data = 0;
	decoder->stream.left = 0;
	decoder->stream.size = 0;
	decoder->stream.field_1c = 0;
	decoder->stream.bit_count = 0;
	decoder->stream.bits = 0;
	decoder->stream.field_18 = 0;
	decoder->stream.is_last = 0;
	decoder->field_f60 = 0;
	decoder->field_f64 = 0;
	decoder->sample_read = 0;
	decoder->sample_count = 0;
	decoder->time = 0;
	decoder->packet_time = 0;
	decoder->samples_since_time = 0;
	decoder->begins_inside = 0;
	decoder->time_pending = 0;
	decoder->has_packet_time = 0;
	return k_wmav_ok;
}

// Frees the buffers of a decoder and clears all of its fields; the decoder itself stays allocated. Always 0.
// @retail 0x33a4da
int speech_decoder_free_buffers(s_wmav_decoder *decoder)
{
	word i;

	if (decoder)
	{
		if (decoder->superframe_data)
		{
			speech_free(decoder->superframe_data);
			decoder->superframe_data = 0;
		}
		if (decoder->output_buffer)
		{
			speech_free(decoder->output_buffer);
			decoder->output_buffer = 0;
		}
		FREE_FRAME_BUFFERS(unused_filters)
		FREE_FRAME_BUFFERS(lsfs)
		if (decoder->excitation_history)
		{
			speech_free(decoder->excitation_history);
			decoder->excitation_history = 0;
		}
		if (decoder->samples)
		{
			speech_free(decoder->samples);
			decoder->samples = 0;
		}
		decoder->ready = 0;
		memset(decoder, 0, sizeof(s_wmav_decoder));
	}
	return 0;
}

// Forgets all earlier packets, for a new place in the stream; the format and the buffers stay. As in the original, last_lsf,
// the frequencies of the last frame, are not reset like last_superframe_lsf, so the filter of the first new frame still
// starts from them.
// @retail 0x33a5eb
void speech_decoder_reset_state(s_wmav_decoder *decoder)
{
	word i;

	decoder->state = k_decoder_new;
	decoder->next_step = k_step_kind;
	decoder->packet_number = 0;
	decoder->skip_bits = 0;
	decoder->superframes = 0;
	decoder->old_superframes = 0;
	decoder->superframe_bits = 0;
	FILL_EVEN_LSF(decoder->last_superframe_lsf)
	decoder->seed = 0;
	float_clear(decoder->excitation_history, (word)decoder->history_samples);
	decoder->last_type = k_class_unvoiced;
	decoder->last_pitch = k_first_pitch;
	float_clear(decoder->output_history, decoder->order);
	memset(decoder->post_filter, 0, sizeof(decoder->post_filter));
	decoder->post_filter_overlap_left = 0;
	for (i = 0; i < k_gain_factors; i++)
		decoder->gain_factors[i] = 1.0f;
	decoder->stream.bits = 0;
	decoder->stream.bit_count = 0;
	decoder->stream.field_18 = 0;
	decoder->stream.field_1c = 0;
	decoder->stream.left = 0;
	decoder->stream.is_last = 0;
	decoder->time = 0;
	decoder->packet_time = 0;
	decoder->samples_since_time = 0;
	decoder->begins_inside = 0;
	decoder->time_pending = 0;
	decoder->has_packet_time = 0;
	decoder->field_f60 = 0;
	decoder->field_f64 = 0;
	decoder->sample_read = 0;
	decoder->sample_count = 0;
	decoder->speech_count = 0;
	decoder->speech_read = 0;
	decoder->superframe_ready = 0;
	decoder->music = 0;
	decoder->music_begins = 0;
	decoder->music_begin_pending = 0;
	decoder->music_flush = 0;
	decoder->after_speech = 1;
	decoder->first_kind_pending = 1;
}

// Resets a decoder for a jump to another place in the stream. k_wmav_bad_argument without a decoder. An error of the music
// decoder's reset leaves the speech part as it was; an error of its restart comes after everything else is reset.
// @retail 0x33abe7
HRESULT __stdcall speech_decoder_reset(s_wmav_decoder *decoder)
{
	HRESULT result = k_wmav_ok;

	if (decoder == 0)
		return k_wmav_bad_argument;
	if (decoder->functions.reset)
	{
		result = decoder->functions.reset(decoder->music_decoder);
		if (result < 0)
			return result;
	}
	speech_decoder_reset_state(decoder);
	if (decoder->functions.restart)
		result = decoder->functions.restart(decoder->music_decoder);
	return result;
}

// Frees a decoder and its buffers. A null pointer is allowed.
// @retail 0x33aadb
void __stdcall speech_decoder_delete(s_wmav_decoder *decoder)
{
	if (decoder)
	{
		if (decoder->music_decoder && decoder->functions.free)
		{
			decoder->functions.free(decoder->music_decoder);
			decoder->music_decoder = 0;
		}
		speech_decoder_free_buffers(decoder);
		speech_free(decoder);
	}
}
