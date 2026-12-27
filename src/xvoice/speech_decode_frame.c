// Decodes one frame of speech: begin with decoder_decode_frame, at the end.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
#pragma intrinsic(memcpy)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

double absolute(double value);
void lsf_stabilize(float *lsf, dword samples_per_second, word count);
void lsf_interpolate(float *out, const float *from, const float *to, float weight, word order);
void lsf_to_lpc(const float *lsf, float *filter, int order);
HRESULT lsf_read_16(void *data, int *position, float *lsf);
HRESULT lsf_read_pair_16(void *data, int *position, float *lsf, const float *previous, float *out, float *residual, word rate_index);
HRESULT lsf_read_10(void *data, int *position, float *lsf);
HRESULT lsf_read_pair_10(void *data, int *position, float *lsf, const float *previous, float *out, float *residual, word rate_index);
HRESULT bits_get_tree_code(const void *tree, int depth, short *out, void *data, int *position, int size);
void decoder_prime_post_filter(s_wmav_decoder *decoder);
double square_root(double value);
double power(double value, double exponent);
float float_dot_product(const float *a, const float *b, word count);
void float_add(const float *a, const float *b, float *out, word count);
void float_fill(float *to, float value, word count);
void float_mul(const float *a, float factor, float *out, word count);
void float_clear(float *values, word count);
void float_copy(const float *from, float *to, word count);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);
void adaptive_code_along_lags(float *excitation, short count, const float *lags);
HRESULT post_filter_block(const float *input, float *out, const float *filter, float *state, word lag, word count, word mode, word order, word history, word min_lag,
	word max_lag, word shape, int take_tilt_out, byte high_pass, void *forward, void *inverse, word *overlap_left, int enabled,
	float unused);
HRESULT bits_get_numbers(const byte *data, int *position, int size, short *out, word low, word high, short count);
void lag_from_code(short code, const short *ranges, float *lag);
void adaptive_code_decode(float *excitation, word count, float *output, float lag);
void pulses_decode(word pulses, word count, float *out, const short *codes);
void window_decode(word part, int has_window, word width, float *out, const short *codes, short has_extra, word start, word size, word pitch, short *next,
	word no_first_window);
short noise_position(word seed, word part, word count);

#define k_decoder_predictions 6

extern const float g_lsf_means[4][16];
extern const word g_epochs[];        // places of the first window
extern const byte g_mode_code_tree[];
extern const s_wmav_decoder_mode g_decoder_modes[k_tree_modes];
extern const float g_noise[];
extern const float g_unvoiced_gains[], g_silence_gains[];    // gains of the noise
extern const float g_code_gain_factors[], g_pitch_gains[];    // gains of the pulses and of the old excitation
extern const float g_mean_code_level;
extern const float g_gain_prediction[k_decoder_predictions];      // weights of the last gain factors, see search_code_frame

// The next seed of the noise, as noise_next_seed makes it.
__inline void update_seed(word *seed)
{
	*seed = (*seed + 1) % 0xffff;
}

// How many bits the excitation of a frame has in a mode of the stream, without the code of the mode; -1 if there is no such mode.
// @retail 0x34559a
short decoder_mode_bits(s_wmav_decoder *decoder, word mode)
{
	const s_wmav_decoder_mode *entry;
	short i;
	word bits;

	for (i = 0; i < k_tree_modes; i++)
	{
		if (g_decoder_modes[i].number == mode)
			break;
	}
	if (i >= k_tree_modes)
		return -1;
	entry = &g_decoder_modes[i];
	bits = (word)(entry->gain_bits + entry->code_bits) * entry->parts;
	if (entry->pitch_coding == k_pitch_frame)
		bits += decoder->pitch_width;
	else if (entry->pitch_coding == k_pitch_part)
		bits += (entry->parts - 1) * decoder->lag_difference_width + decoder->lag_width;
	return bits;
}

// Reads the line spectral frequencies of a superframe (joint_lsf) or of one frame and keeps them in order. The last frame is coded alone;
// the first two are a mixture of it and of the superframe before (`prediction`, pairs for both frames) and what that misses (`residual`,
// one frame after the other). k_wmav_need_data if bits are missing, k_wmav_fail for an order that is neither 10 nor 16 or tables that do
// not fit.
// @retail 0x345625
HRESULT decoder_read_lsf(s_wmav_decoder *decoder)
{
	float last_difference[16];
	float residual[2 * 16];
	float prediction[2 * 16];
	void *stream = decoder->superframe_data;
	float *first, *second, *last;
	int bits;
	short mean_row, i;

	if (decoder->joint_lsf)
	{
		bits = decoder->joint_lsf_bits;
		first = decoder->lsfs[0];
		second = decoder->lsfs[1];
		last = decoder->lsfs[2];
	}
	else
	{
		bits = decoder->single_lsf_bits;
		last = decoder->lsfs[decoder->frame];
	}
	if ((dword)decoder->superframe_bits < (dword)(decoder->superframe_position + bits))
		return k_wmav_need_data;
	switch (decoder->order)
	{
	case 10:
		if (decoder->mean_kind != 0)
			mean_row = 1;
		else
			mean_row = 0;
		break;
	case 16:
		if (decoder->mean_kind != 0)
			mean_row = 3;
		else
			mean_row = 2;
		break;
	default:
		return k_wmav_fail;
	}
	// the superframe before, without the mean; behind music the mean stands in
	if (decoder->after_speech == 0)
	{
		for (i = 0; i < decoder->order; i++)
			last_difference[i] = 0.0f;
	}
	else
	{
		for (i = 0; i < decoder->order; i++)
			last_difference[i] = decoder->last_superframe_lsf[i] - g_lsf_means[mean_row][i];
	}
	switch (decoder->order)
	{
	case 10:
		if (decoder->joint_lsf)
		{
			if (lsf_read_10(stream, &decoder->superframe_position, last))
				return k_wmav_fail;
			if (lsf_read_pair_10(stream, &decoder->superframe_position, last, last_difference, residual, prediction, decoder->prediction_kind))
				return k_wmav_fail;
		}
		else if (lsf_read_10(stream, &decoder->superframe_position, last))
			return k_wmav_fail;
		break;
	case 16:
		if (decoder->joint_lsf)
		{
			if (lsf_read_16(stream, &decoder->superframe_position, last))
				return k_wmav_fail;
			if (lsf_read_pair_16(stream, &decoder->superframe_position, last, last_difference, residual, prediction, decoder->prediction_kind))
				return k_wmav_fail;
		}
		else if (lsf_read_16(stream, &decoder->superframe_position, last))
			return k_wmav_fail;
		break;
	default:
		return k_wmav_fail;
	}
	if (decoder->joint_lsf)
	{
		for (i = 0; i < decoder->order; i++)
		{
			first[i] = g_lsf_means[mean_row][i] - prediction[2 * i] + residual[i];
			second[i] = residual[decoder->order + i] + g_lsf_means[mean_row][i] - prediction[2 * i + 1];
			last[i] += g_lsf_means[mean_row][i];
		}
		lsf_stabilize(first, decoder->samples_per_second, decoder->order);
		lsf_stabilize(second, decoder->samples_per_second, decoder->order);
		lsf_stabilize(last, decoder->samples_per_second, decoder->order);
	}
	else
	{
		for (i = 0; i < decoder->order; i++)
			last[i] += g_lsf_means[mean_row][i];
		lsf_stabilize(last, decoder->samples_per_second, decoder->order);
	}
	for (i = 0; i < decoder->order; i++)
		decoder->last_superframe_lsf[i] = last[i];
	return k_wmav_ok;
}

// Reads the mode of a frame and takes its values from the table. k_wmav_fail for a code or a mode that does not exist, also if the bits end
// first.
// @retail 0x34592f
HRESULT decoder_read_mode(s_wmav_decoder *decoder)
{
	short code = 0;
	const s_wmav_decoder_mode *entry;
	word mode;
	short i;

	if (bits_get_tree_code(g_mode_code_tree, 8, &code, decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits))
		return k_wmav_fail;
	mode = decoder->mode_tree[code];
	for (i = 0; i < k_tree_modes; i++)
	{
		if (g_decoder_modes[i].number == mode)
			break;
	}
	if (i >= k_tree_modes)
		return k_wmav_fail;
	entry = &g_decoder_modes[i];
	decoder->type = entry->type;
	decoder->pitch_coding = entry->pitch_coding;
	decoder->parts = entry->parts;
	decoder->code_book = entry->code_book;
	decoder->pulses = entry->pulses;
	decoder->part_samples = decoder->frame_samples / decoder->parts;
	return k_wmav_ok;
}

// Reads the epoch of a frame, from 6 bits or from 8 if it lies in the second half, and works out where the windows around the epochs lie:
// for each half frame how many, and where the first one begins (the later ones follow a pitch apart). k_wmav_fail for more than 11 windows,
// k_wmav_need_data if bits are missing.
// @retail 0x3459f0
HRESULT decoder_read_windows(s_wmav_decoder *decoder)
{
	short half = decoder->frame_samples >> 1;
	short code, more, index;
	word in_second_half;
	short starts[k_most_windows], centers[k_most_windows];
	short position, center, count, i;
	short width;
	word pitch;
	int shorter_pitch;
	short half_index;
	int first_found, first_repeats, second_found, second_repeats;
	HRESULT result;
	// first_window_count and what follows it as one list: two counts, then two starts; only for the compiler
	short *window_numbers;

	result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &code, 0, 0x3f, 1);
	if (result)
		return result;
	index = code;
	if (index < k_short_epoch_codes)
		in_second_half = 0;
	else
		in_second_half = 1;
	if (in_second_half)
	{
		result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &more, 0, 3, 1);
		if (result)
			return result;
		index = code * 4 + more - k_short_epoch_codes * 3;
	}
	decoder->epoch_in_second_half = in_second_half;
	decoder->epoch = g_epochs[index];
	// the width of the windows
	shorter_pitch = MIN(decoder->half_pitches[0], decoder->half_pitches[1]);
	if (shorter_pitch <= 32)
		decoder->window_width = 16;
	else
		decoder->window_width = 24;
	for (count = 0; count < k_most_windows; count++)
		starts[count] = k_no_epoch;
	for (count = 0; count < k_most_windows; count++)
		centers[count] = k_no_epoch;
	count = 0;
	// an epoch each pitch, with the pitch of the half in which it lies
	width = decoder->window_width;
	position = decoder->epoch;
	for (; position < decoder->frame_samples + width / 2; count++)
	{
		if (count >= k_most_windows)
			return k_wmav_fail;
		starts[count] = position - width / 2;
		centers[count] = position;
		half_index = MIN(MAX(position / half, 0), 1);
		position += decoder->half_pitches[half_index];
	}
	// count them, and note the first one of each half
	window_numbers = (short *)&decoder->first_window_count;
	window_numbers[1] = 0;
	window_numbers[0] = 0;
	decoder->first_window_start = decoder->second_window_start = k_no_epoch;
	first_repeats = second_repeats = first_found = second_found = 0;
	for (i = 0; i < k_most_windows; i++)
	{
		center = centers[i];
		if (center >= 0 && center < half)
		{
			decoder->first_window_count++;
			if (first_found == 0)
			{
				decoder->first_window_start = starts[i];
				first_found = 1;
				if (i != 0)
					first_repeats = 1;
			}
		}
		else if (center >= half && center < decoder->frame_samples)
		{
			decoder->second_window_count++;
			if (second_found == 0)
			{
				decoder->second_window_start = starts[i] - half;
				second_found = 1;
				if (i != 0)
					second_repeats = 1;
			}
		}
	}
	center = window_numbers[2];
	if (center != k_no_epoch && first_repeats == 1)
	{
		if (center - decoder->half_pitches[0] + width - 1 >= 0)
			do
			{
				window_numbers[2] -= decoder->half_pitches[0];
				// the first window moves to the left, a pitch at a time, as long as a part of it stays in the half
				center = window_numbers[2];
			}
			while (decoder->first_window_start - decoder->half_pitches[0] + width - 1 >= 0);
	}
	if (decoder->second_window_start != k_no_epoch && second_repeats == 1)
	{
		while (decoder->second_window_start - (pitch = decoder->half_pitches[1]) + width - 1 >= 0)
			decoder->second_window_start -= pitch;
	}
	decoder->first_half_empty = decoder->first_window_count == 0;
	return k_wmav_ok;
}

// The pitch of a frame on a line from the last frame's pitch: for each half (half_pitches), for each part (part_pitches) and for each
// sample (`pitches`). After a frame without pitch, or if the pitch jumps by more than a tenth, the frame's own pitch stands everywhere. As
// in the original the parts are the wrong way round: the first one gets most of the new pitch. Only the post filter uses them here.
// @retail 0x345cce
void decoder_interpolate_pitch(s_wmav_decoder *decoder, float *pitches)
{
	float last = (short)decoder->last_pitch;
	float pitch = decoder->pitch;
	float difference = (float)absolute(pitch - last);
	float share, step;
	word position;
	int i;

	if (decoder->last_type == k_class_unvoiced || decoder->last_type == k_class_silence || difference / ((pitch + last) * 0.5f) > 0.1f)
		last = pitch;
	decoder->half_pitches[0] = (word)(pitch * 0.25f + last * 0.75f + 0.5f);
	decoder->half_pitches[1] = (word)(pitch * 0.75f + last * 0.25f + 0.5f);
	position = 0;
	for (i = 0; i < decoder->parts; i++)
	{
		position += decoder->part_samples;
		share = (float)(position - decoder->part_samples / 2) / decoder->frame_samples;
		decoder->part_pitches[i] = (word)((float)(1.0 - share) * pitch + share * last + 0.5f);
	}
	step = (pitch - last) / decoder->frame_samples;
	for (i = 0; i < decoder->frame_samples; i++)
		pitches[i] = i * step + last;
}

// Keeps what the next frame needs of this one.
// @retail 0x345f20
void decoder_end_frame(s_wmav_decoder *decoder)
{
	switch (decoder->pitch_coding)
	{
	case k_pitch_none:
		decoder->last_pitch = 0;
		break;
	case k_pitch_part:
		decoder->last_pitch = decoder->part_pitches[decoder->parts - 1];
		break;
	default:
		decoder->last_pitch = decoder->pitch;
		break;
	}
	decoder->last_type = decoder->type;
	memcpy(decoder->last_lsf, decoder->lsf, decoder->order * sizeof(float));
	decoder->last_post_filter_mode = decoder->post_filter_mode;
	update_seed(&decoder->seed);
}

// Runs the post filter over a frame (`in`), in steps that do not depend on its parts, and writes the samples to the output buffer. Does
// nothing for an order that is not 2 to 16.
// @retail 0x345fb7
void decoder_post_filter_frame(s_wmav_decoder *decoder, const float *in, short frame)
{
	float lsf[16];
	float filter[16];
	float *out = decoder->output + decoder->frame_samples * frame;
	short i;

	for (i = 0; i < (short)decoder->post_filter_steps; i++)
	{
		lsf_interpolate(lsf, decoder->last_lsf, decoder->lsf, (i + 1) * decoder->post_filter_step_share, decoder->order);
		if (decoder->order > 16 || decoder->order <= 1)
			return;
		lsf_to_lpc(lsf, filter, decoder->order);
		post_filter_block(in, out, filter, (float *)decoder->post_filter, decoder->part_pitches[0], decoder->post_filter_step_samples,
				decoder->post_filter_mode, decoder->order,
			(word)decoder->history_samples, (word)decoder->min_lag, (word)decoder->max_lag, decoder->post_filter_shape,
					decoder->post_filter_tilt, decoder->post_filter_high_pass,
			decoder->forward_fft, decoder->inverse_fft, &decoder->post_filter_overlap_left, decoder->post_filter_enabled, decoder->post_filter_unused);
		in += (short)decoder->post_filter_step_samples;
		out += (short)decoder->post_filter_step_samples;
	}
}

// Decodes a frame: line spectral frequencies (unless the superframe has them for all its frames), mode and pitch; then for each part code
// vector, gains, old excitation, synthesis filter and post filter. The samples go to their place in the output buffer. Hands the error of a
// step on.
// @retail 0x34685d
HRESULT decoder_decode_frame(s_wmav_decoder *decoder)
{
	float history[k_most_history + k_most_frame_samples];
	float speech_buffer[k_most_order + k_most_frame_samples];
	float pitches[k_most_frame_samples];
	float pitch_part[k_most_frame_samples];
	float new_part[k_most_frame_samples];
	float lsf[16];
	float filter[16];
	short unused;                // the last place of a pulse, which only the encoder needs
	short codes[9];
	short index, gain_index, part_gain_factors, frame, k;
	word part_start, count, part, i;
	int last_lag_code;
	float lag, pitch_gain, gain, gain_factor, energy;
	float *excitation, *out;
	float *speech = speech_buffer + k_most_order;
	HRESULT result;

	lag = 0.0f;
	pitch_gain = 0.0f;
	gain_factor = 1.0f;
	gain = 0.0f;
	last_lag_code = 0;
	// 1. What the frame has once: spectrum, mode, pitch, gain of silence, windows
	frame = decoder->frame;
	out = decoder->output + decoder->frame_samples * frame;
	if (decoder->joint_lsf == 0)
	{
		if (decoder_read_lsf(decoder))
			return k_wmav_fail;
	}
	decoder->lsf = decoder->lsfs[frame];
	result = decoder_read_mode(decoder);
	if (result)
		return result;
	part_gain_factors = k_gain_factors / decoder->parts;
	if (decoder->pitch_coding == k_pitch_frame)
	{
		result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &decoder->pitch, (word)decoder->min_lag,
			(word)(decoder->max_lag - 1), 1);
		if (result)
			return result;
		decoder_interpolate_pitch(decoder, pitches);
	}
	if (decoder->pitch_coding == k_pitch_none)
	{
		for (i = 0; i < decoder->parts; i++)
			decoder->part_pitches[i] = 0;
	}
	if (decoder->code_book == k_code_silence)
	{
		result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &index, 0, 0xff, 1);
		if (result)
			return result;
		gain = g_silence_gains[index];
	}
	if (decoder->code_book == k_code_windows)
	{
		result = decoder_read_windows(decoder);
		if (result)
			return result;
	}
	switch (decoder->code_book)
	{
	case k_code_silence:
		decoder->post_filter_mode = k_post_filter_silence;
		break;
	case k_code_noise:
		decoder->post_filter_mode = k_post_filter_noise;
		break;
	default:
		decoder->post_filter_mode = k_post_filter_pitch;
		break;
	}
	// 2. The parts, each behind the old excitation
	if (decoder->history_samples <= k_most_history)
		float_copy(decoder->excitation_history, history, (word)decoder->history_samples);
	excitation = history + decoder->history_samples;
	part_start = 0;
	count = decoder->part_samples;
	for (part = 0; part < decoder->parts; part++)
	{
		if (decoder->pitch_coding == k_pitch_part)
		{
			// the lag: the first one in full, the others as a difference
			short delta;

			if (part == 0)
			{
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &delta, 0,
						(word)(decoder->lag_codes - 1), 1);
				if (result)
					return result;
			}
			else
			{
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &delta, (word)decoder->lowest_lag,
					(word)decoder->highest_lag, 1);
				if (result)
					return result;
				delta += last_lag_code;
			}
			last_lag_code = MIN(MAX(delta, -decoder->lowest_lag), decoder->lag_codes - decoder->highest_lag - 1);
			lag_from_code(delta, &decoder->first_lag, &lag);
			decoder->part_pitches[part] = (word)lag;
		}
		// the code vector
		switch (decoder->code_book)
		{
		case k_code_silence:
			codes[0] = noise_position(decoder->seed, part, count);
			float_mul(&g_noise[codes[0]], gain, new_part, count);
			break;
		case k_code_noise:
			result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[0], 0, 0xff, 1);
			if (result)
				return result;
			result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &index, 0, 0x3f, 1);
			if (result)
				return result;
			gain = g_unvoiced_gains[index];
			float_mul(&g_noise[codes[0]], gain, new_part, count);
			break;
		case k_code_windows:
			if (decoder->epoch_in_second_half == 1 && part == 0)
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[0], 0, 0x3ff, 1);
			else
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[0], 0, 0xfff, 1);
			if (result)
				return result;
			if (decoder->first_half_empty == 0 && part == 0)
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[1], 0, 0x3f, 1);
			else if (decoder->first_half_empty == 0 && part == 1)
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[1], 0, 0xf, 1);
			else
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[1], 0, 0x1f, 1);
			if (result)
				return result;
			window_decode(part, (short)(&decoder->first_window_count)[part], decoder->window_width, new_part, codes, 1, (&decoder->first_window_start)[part], count,
				decoder->half_pitches[part], &unused, decoder->first_half_empty);
			break;
		case k_code_pulses_80:
			switch (decoder->pulses)
			{
			case 5:
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, codes, 0, 0x1f, 5);
				if (result)
					return result;
				break;
			case 7:
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, codes, 0, 0x1ff, 2);
				if (result)
					return result;
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[2], 0, 0x1f, 3);
				if (result)
					return result;
				break;
			case 10:
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, codes, 0, 0x1ff, 5);
				if (result)
					return result;
				break;
			}
			pulses_decode(decoder->pulses, count, new_part, codes);
			break;
		case k_code_pulses_40:
			switch (decoder->pulses)
			{
			case 5:
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, codes, 0, 0xf, 5);
				if (result)
					return result;
				break;
			case 7:
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, codes, 0, 0x7f, 2);
				if (result)
					return result;
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[2], 0, 0xf, 3);
				if (result)
					return result;
				break;
			case 10:
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, codes, 0, 0x7f, 5);
				if (result)
					return result;
				break;
			}
			pulses_decode(decoder->pulses, count, new_part, codes);
			break;
		case k_code_pulses_20:
			switch (decoder->pulses)
			{
			case 5:
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, codes, 0, 7, 5);
				if (result)
					return result;
				break;
			case 7:
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, codes, 0, 0x1f, 2);
				if (result)
					return result;
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[2], 0, 7, 3);
				if (result)
					return result;
				break;
			case 10:
				result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, codes, 0, 0x1f, 5);
				if (result)
					return result;
				break;
			}
			pulses_decode(decoder->pulses, count, new_part, codes);
			break;
		default:
			return k_wmav_fail;
		}
		// the gains of pulses: a factor of the one that the last gains predict, together with the pitch gain
		gain_factor = 1.0f;
		switch (decoder->code_book)
		{
		case k_code_windows:
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			energy = float_dot_product(new_part, new_part, count);
			energy = energy < count ? 1.0f : energy / count;
			gain = (float)(g_mean_code_level / square_root(energy));
			for (k = 0; k < k_decoder_predictions; k++)
				gain = (float)(gain * power(decoder->gain_factors[k], g_gain_prediction[k]));
			result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &gain_index, 0, 0x7f, 1);
			if (result)
				return result;
			pitch_gain = g_pitch_gains[gain_index];
			gain_factor = g_code_gain_factors[gain_index];
			gain = (float)(gain * gain_factor);
			gain_factor = MIN(MAX(gain_factor, k_least_gain_factor), k_most_gain_factor);
			float_mul(new_part, gain, new_part, count);
			break;
		}
		k = k_gain_factors - 1;
		while (k >= part_gain_factors)
		{
			decoder->gain_factors[k] = decoder->gain_factors[k - part_gain_factors];
			k--;
		}
		float_fill(decoder->gain_factors, gain_factor, part_gain_factors);
		// the old excitation, and the sum
		switch (decoder->pitch_coding)
		{
		case k_pitch_none:
			float_clear(pitch_part, count);
			break;
		case k_pitch_frame:
			adaptive_code_along_lags(excitation + part_start, count, pitches + part_start);
			float_mul(excitation + part_start, pitch_gain, pitch_part, count);
			break;
		case k_pitch_part:
			adaptive_code_decode(excitation + part_start, count, pitch_part, lag);
			float_mul(pitch_part, pitch_gain, pitch_part, count);
			break;
		}
		if (decoder->pitch_coding == k_pitch_none)
			float_copy(new_part, excitation + part_start, count);
		else
			float_add(new_part, pitch_part, excitation + part_start, count);
		// behind music the post filter gets its past first; then the filters
		if (decoder->after_speech == 0)
			decoder_prime_post_filter(decoder);
		decoder->after_speech = 1;
		lsf_interpolate(lsf, decoder->last_lsf, decoder->lsf, (float)(2 * part + 1) / (2 * decoder->parts), decoder->order);
		if (decoder->order <= 16)
			lsf_to_lpc(lsf, filter, decoder->order);
		synthesis_filter(speech + part_start, excitation + part_start, filter, decoder->output_history, count, decoder->order, 1, 1);
		if (decoder->post_filter_by_part)
		{
			result = post_filter_block(speech + part_start, out + part_start, filter, (float *)decoder->post_filter, decoder->part_pitches[part],
					count, decoder->post_filter_mode,
				decoder->order, (word)decoder->history_samples, (word)decoder->min_lag, (word)decoder->max_lag, decoder->post_filter_shape, decoder->post_filter_tilt,
				decoder->post_filter_high_pass, decoder->forward_fft, decoder->inverse_fft, &decoder->post_filter_overlap_left,
						decoder->post_filter_enabled, decoder->post_filter_unused);
			if (result)
				return result;
		}
		part_start += count;
	}
	// 3. The post filter in steps, and what the next frame needs
	if (decoder->post_filter_by_part == 0)
		decoder_post_filter_frame(decoder, speech, frame);
	float_copy(excitation + (decoder->frame_samples - decoder->history_samples), decoder->excitation_history, (word)decoder->history_samples);
	decoder_end_frame(decoder);
	decoder->frame++;
	return k_wmav_ok;
}
