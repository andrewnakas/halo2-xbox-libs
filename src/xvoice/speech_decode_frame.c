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

extern const float g_lsf_means[4][16];
extern const word g_epochs[];        // places of the first window
extern const byte g_mode_code_tree[];
extern const s_wmav_decoder_mode g_decoder_modes[17];
extern const float g_noise[];
extern const float g_unvoiced_gains[], g_silence_gains[];    // gains of the noise
extern const float g_code_gain_factors[], g_pitch_gains[];    // gains of the pulses and of the old excitation
extern const float g_mean_code_level;
extern const float g_gain_prediction[6];      // prediction of the gain

// The next seed of the noise, as noise_next_seed makes it.
__inline void update_seed(word *seed)
{
	*seed = (*seed + 1) % 0xffff;
}

// How many bits the excitation of a frame has in a mode; -1 if there is no such mode.
// @retail 0x34559a
short decoder_mode_bits(s_wmav_decoder *decoder, word mode)
{
	const s_wmav_decoder_mode *entry;
	short i;
	word bits;

	for (i = 0; i < 17; i++)
	{
		if (g_decoder_modes[i].number == mode)
			break;
	}
	if (i >= 17)
		return -1;
	entry = &g_decoder_modes[i];
	bits = (word)(entry->gain_bits + entry->code_bits) * entry->parts;
	if (entry->pitch_coding == k_pitch_frame)
		bits += decoder->pitch_width;
	else if (entry->pitch_coding == k_pitch_part)
		bits += (entry->parts - 1) * decoder->lag_difference_width + decoder->lag_width;
	return bits;
}

// Reads the line spectral frequencies of a superframe or of one frame and keeps them in order. k_wmav_need_data if bits are
// missing.
// @retail 0x345625
HRESULT decoder_read_lsf(s_wmav_decoder *decoder)
{
	float difference[16];
	float residual[2 * 16];
	float prediction[2 * 16];
	void *stream = decoder->superframe_data;
	float *first, *second, *last;
	int bits;
	short row, i;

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
			row = 1;
		else
			row = 0;
		break;
	case 16:
		if (decoder->mean_kind != 0)
			row = 3;
		else
			row = 2;
		break;
	default:
		return k_wmav_fail;
	}
	if (decoder->after_speech == 0)
	{
		for (i = 0; i < decoder->order; i++)
			difference[i] = 0.0f;
	}
	else
	{
		for (i = 0; i < decoder->order; i++)
			difference[i] = decoder->last_superframe_lsf[i] - g_lsf_means[row][i];
	}
	switch (decoder->order)
	{
	case 10:
		if (decoder->joint_lsf)
		{
			if (lsf_read_10(stream, &decoder->superframe_position, last))
				return k_wmav_fail;
			if (lsf_read_pair_10(stream, &decoder->superframe_position, last, difference, residual, prediction, decoder->prediction_kind))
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
			if (lsf_read_pair_16(stream, &decoder->superframe_position, last, difference, residual, prediction, decoder->prediction_kind))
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
			first[i] = g_lsf_means[row][i] - prediction[2 * i] + residual[i];
			second[i] = residual[decoder->order + i] + g_lsf_means[row][i] - prediction[2 * i + 1];
			last[i] += g_lsf_means[row][i];
		}
		lsf_stabilize(first, decoder->samples_per_second, decoder->order);
		lsf_stabilize(second, decoder->samples_per_second, decoder->order);
		lsf_stabilize(last, decoder->samples_per_second, decoder->order);
	}
	else
	{
		for (i = 0; i < decoder->order; i++)
			last[i] += g_lsf_means[row][i];
		lsf_stabilize(last, decoder->samples_per_second, decoder->order);
	}
	for (i = 0; i < decoder->order; i++)
		decoder->last_superframe_lsf[i] = last[i];
	return k_wmav_ok;
}

// Reads the mode of a frame and takes its values from the table.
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
	for (i = 0; i < 17; i++)
	{
		if (g_decoder_modes[i].number == mode)
			break;
	}
	if (i >= 17)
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

// Reads the epoch of a frame, from 6 bits or from 8 if it lies in the second half, and works out where the windows around the
// epochs lie. k_wmav_fail for more than 11 windows, k_wmav_need_data if bits are missing.
// @retail 0x3459f0
HRESULT decoder_read_windows(s_wmav_decoder *decoder)
{
	short half = decoder->frame_samples >> 1;
	short code, more, index;
	word flag;
	short starts[11], centers[11];
	short position, center, count, i;
	short width;
	word step;
	int shorter;
	short part;
	int first_found, first_moves, second_found, second_moves;
	HRESULT result;
	short *numbers;

	result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &code, 0, 0x3f, 1);
	if (result)
		return result;
	index = code;
	if (index < 54)
		flag = 0;
	else
		flag = 1;
	if (flag)
	{
		result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &more, 0, 3, 1);
		if (result)
			return result;
		index = code * 4 + more - 162;
	}
	decoder->epoch_in_second_half = flag;
	decoder->epoch = g_epochs[index];
	shorter = MIN(decoder->half_pitches[0], decoder->half_pitches[1]);
	if (shorter <= 32)
		decoder->window_width = 16;
	else
		decoder->window_width = 24;
	for (count = 0; count < 11; count++)
		starts[count] = k_no_epoch;
	for (count = 0; count < 11; count++)
		centers[count] = k_no_epoch;
	count = 0;
	width = decoder->window_width;
	position = decoder->epoch;
	for (; position < decoder->frame_samples + width / 2; count++)
	{
		if (count >= 11)
			return k_wmav_fail;
		starts[count] = position - width / 2;
		centers[count] = position;
		part = MIN(MAX(position / half, 0), 1);
		position += decoder->half_pitches[part];
	}
	numbers = (short *)&decoder->first_window_count;
	numbers[1] = 0;
	numbers[0] = 0;
	decoder->first_window_start = decoder->second_window_start = k_no_epoch;
	first_moves = second_moves = first_found = second_found = 0;
	for (i = 0; i < 11; i++)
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
					first_moves = 1;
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
					second_moves = 1;
			}
		}
	}
	center = numbers[2];
	if (center != k_no_epoch && first_moves == 1)
	{
		if (center - decoder->half_pitches[0] + width - 1 >= 0)
			do
			{
				numbers[2] -= decoder->half_pitches[0];
				center = numbers[2];
			}
			while (decoder->first_window_start - decoder->half_pitches[0] + width - 1 >= 0);
	}
	if (decoder->second_window_start != k_no_epoch && second_moves == 1)
	{
		while (decoder->second_window_start - (step = decoder->half_pitches[1]) + width - 1 >= 0)
			decoder->second_window_start -= step;
	}
	decoder->first_half_empty = decoder->first_window_count == 0;
	return k_wmav_ok;
}

// The pitch at each sample of a frame, on a line from the last frame's pitch. After a frame without pitch, or if the pitch
// jumps by more than a tenth, the frame's own pitch stands everywhere.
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

// Runs the post filter over a frame, in steps that do not depend on its parts.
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
			decoder->real_fft, decoder->complex_fft, &decoder->post_filter_overlap_left, decoder->post_filter_enabled, decoder->post_filter_unused);
		in += (short)decoder->post_filter_step_samples;
		out += (short)decoder->post_filter_step_samples;
	}
}

// Decodes a frame: line spectral frequencies (unless the superframe has them for all its frames), mode and pitch; then for each
// part code vector, gains, old excitation, synthesis filter and post filter. Hands the error of a step on.
// @retail 0x34685d
HRESULT decoder_decode_frame(s_wmav_decoder *decoder)
{
	float history[0x1a0 + 0xa0];
	float speech_buffer[16 + 0xa0];
	float pitches[0xa0];
	float old[0xa0];
	float fresh[0xa0];
	float lsf[16];
	float filter[16];
	short unused;                // the last place of a pulse, which only the encoder needs
	short codes[9];
	short index, gain_index, kept, frame, k;
	word position, count, part, i;
	int last;
	float pitch, old_gain, gain, scale, energy;
	float *excitation, *out;
	float *speech = speech_buffer + 16;
	HRESULT result;

	pitch = 0.0f;
	old_gain = 0.0f;
	scale = 1.0f;
	gain = 0.0f;
	last = 0;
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
	kept = 8 / decoder->parts;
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
		decoder->post_filter_mode = 0;
		break;
	case k_code_noise:
		decoder->post_filter_mode = 1;
		break;
	default:
		decoder->post_filter_mode = 2;
		break;
	}
	if (decoder->history_samples <= 0x1a0)
		float_copy(decoder->excitation_history, history, (word)decoder->history_samples);
	excitation = history + decoder->history_samples;
	position = 0;
	count = decoder->part_samples;
	for (part = 0; part < decoder->parts; part++)
	{
		if (decoder->pitch_coding == k_pitch_part)
		{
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
				delta += last;
			}
			last = MIN(MAX(delta, -decoder->lowest_lag), decoder->lag_codes - decoder->highest_lag - 1);
			lag_from_code(delta, &decoder->first_lag, &pitch);
			decoder->part_pitches[part] = (word)pitch;
		}
		switch (decoder->code_book)
		{
		case k_code_silence:
			codes[0] = noise_position(decoder->seed, part, count);
			float_mul(&g_noise[codes[0]], gain, fresh, count);
			break;
		case k_code_noise:
			result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &codes[0], 0, 0xff, 1);
			if (result)
				return result;
			result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &index, 0, 0x3f, 1);
			if (result)
				return result;
			gain = g_unvoiced_gains[index];
			float_mul(&g_noise[codes[0]], gain, fresh, count);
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
			window_decode(part, (short)(&decoder->first_window_count)[part], decoder->window_width, fresh, codes, 1, (&decoder->first_window_start)[part], count,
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
			pulses_decode(decoder->pulses, count, fresh, codes);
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
			pulses_decode(decoder->pulses, count, fresh, codes);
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
			pulses_decode(decoder->pulses, count, fresh, codes);
			break;
		default:
			return k_wmav_fail;
		}
		scale = 1.0f;
		switch (decoder->code_book)
		{
		case k_code_windows:
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			energy = float_dot_product(fresh, fresh, count);
			energy = energy < count ? 1.0f : energy / count;
			gain = (float)(g_mean_code_level / square_root(energy));
			for (k = 0; k < 6; k++)
				gain = (float)(gain * power(decoder->gain_factors[k], g_gain_prediction[k]));
			result = bits_get_numbers(decoder->superframe_data, &decoder->superframe_position, decoder->superframe_bits, &gain_index, 0, 0x7f, 1);
			if (result)
				return result;
			old_gain = g_pitch_gains[gain_index];
			scale = g_code_gain_factors[gain_index];
			gain = (float)(gain * scale);
			scale = MIN(MAX(scale, 0.05f), 5.0f);
			float_mul(fresh, gain, fresh, count);
			break;
		}
		k = 7;
		while (k >= kept)
		{
			decoder->gain_factors[k] = decoder->gain_factors[k - kept];
			k--;
		}
		float_fill(decoder->gain_factors, scale, kept);
		switch (decoder->pitch_coding)
		{
		case k_pitch_none:
			float_clear(old, count);
			break;
		case k_pitch_frame:
			adaptive_code_along_lags(excitation + position, count, pitches + position);
			float_mul(excitation + position, old_gain, old, count);
			break;
		case k_pitch_part:
			adaptive_code_decode(excitation + position, count, old, pitch);
			float_mul(old, old_gain, old, count);
			break;
		}
		if (decoder->pitch_coding == k_pitch_none)
			float_copy(fresh, excitation + position, count);
		else
			float_add(fresh, old, excitation + position, count);
		if (decoder->after_speech == 0)
			decoder_prime_post_filter(decoder);
		decoder->after_speech = 1;
		lsf_interpolate(lsf, decoder->last_lsf, decoder->lsf, (float)(2 * part + 1) / (2 * decoder->parts), decoder->order);
		if (decoder->order <= 16)
			lsf_to_lpc(lsf, filter, decoder->order);
		synthesis_filter(speech + position, excitation + position, filter, decoder->output_history, count, decoder->order, 1, 1);
		if (decoder->post_filter_by_part)
		{
			result = post_filter_block(speech + position, out + position, filter, (float *)decoder->post_filter, decoder->part_pitches[part],
					count, decoder->post_filter_mode,
				decoder->order, (word)decoder->history_samples, (word)decoder->min_lag, (word)decoder->max_lag, decoder->post_filter_shape, decoder->post_filter_tilt,
				decoder->post_filter_high_pass, decoder->real_fft, decoder->complex_fft, &decoder->post_filter_overlap_left,
						decoder->post_filter_enabled, decoder->post_filter_unused);
			if (result)
				return result;
		}
		position += count;
	}
	if (decoder->post_filter_by_part == 0)
		decoder_post_filter_frame(decoder, speech, frame);
	float_copy(excitation + (decoder->frame_samples - decoder->history_samples), decoder->excitation_history, (word)decoder->history_samples);
	decoder_end_frame(decoder);
	decoder->frame++;
	return k_wmav_ok;
}
