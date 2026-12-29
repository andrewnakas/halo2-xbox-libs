// Codes one frame in one mode, part by part: adaptive code, new code vector, gains, and their bits: search_code_frame. encoder_encode_speech
// calls it for each mode that is tried; encoder_pick_mode then chooses one, by the signal to noise ratio that they reach or by their bits.
// @flags /O1 /Oi
// @symbol _speech_mul 0x3425b8
#include "wmav_lib.h"

double sqrt(double);
double log10(double);
#pragma intrinsic(sqrt, log10)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

double power(double value, double exponent);
void float_clear(float *values, word count);
void float_copy(const float *from, float *to, word count);
void float_sub(const float *a, const float *b, float *out, word count);
void float_add(const float *a, const float *b, float *out, word count);
void float_mul(const float *a, float factor, float *out, word count);
void speech_mul(const float *a, float factor, float *out, word count);   // the same code, one address
void speech_muladd(const float *a, float factor, const float *b, float *out, word count);
void speech_convolve(float *out, const float *a, const float *b, short count);
float speech_dot_product(const float *a, const float *b, short count);
void packet_put_numbers(byte *packet, const short *values, word low, word high, short count);
int weighting_impulse_response(float *out, const float *filter, const float *synthesis, short count, float weight_in, float weight_out, word order);
int weighting_apply(float *out, const float *filter, const float *synthesis, const float *excitation, short count, int save, float *history,
	float weight_in, float weight_out, word order);
int weighting_undo(float *out, const float *in, const float *filter, const float *synthesis, short count, float weight_in, float weight_out,
	word order);
void search_interpolate_pitch(s_wmav_search *search);
HRESULT search_write_windows(s_wmav_search *search, short *starts, short *counts, short *in_second_half);
HRESULT lag_search(const float *target, const float *excitation, const float *filter, short near_guess, word count, const float *limits, float *lag,
	short *index, float *out, word range);
void adaptive_code_along_lags(float *excitation, short count, const float *lags);
void adaptive_gain(float energy, float cross, float *gain);
void noise_code_for_silence(word seed, short count, float *out, const float *target, float *gain, short part);
void noise_code_search(const float *target, const float *filter, short count, float *out, float *gain, short *index);
void window_code_search(float *plain, const float *unweighted, const float *target, const float *filter, short count, float *out, short *starts,
	short pitch, word window, short *counts, short part, float *gain, float *pitch_code, float energy, float cross, int one_pulse, int no_pitch, short *next,
	byte *packet, short epoch_in_second_half);
int pulse_code_search(const float *target, const float *impulse, word pulse_count, short count, float *out, float *gain, byte *packet, word effort);
void gain_quantize_silence(float *gain, short *index);
void gain_quantize_unvoiced(float *gain, short *index);
void gain_quantize_pair(float energy, const float *pitch, const float *impulse, const float *target, const float *code, short count,
	float *pitch_gain, float *code_gain, short *index, float *match, float scale, float *factor);

// The predicted root of the mean square of a code vector with its gain; the decoder has it in g_mean_code_level.
#define k_mean_code_level 173.520004272f

extern const float g_gain_prediction[k_gain_factors];      // weights of the last gain factors; the last two are 0, and the decoder leaves them out

// Finds the best gain of the pitch part after the filter, and takes it out of `target`.
#define TAKE_PITCH_PART_AWAY \
	speech_convolve(filtered, pitch_code, impulse, count); \
	energy = speech_dot_product(filtered, filtered, count); \
	cross = speech_dot_product(target, filtered, count); \
	adaptive_gain(energy, cross, &pitch_gain); \
	speech_muladd(filtered, -pitch_gain, target, target, count);

// Codes the excitation of a frame in one mode: for each part the pitch part (the old excitation), the code vector and their
// gains. The bits go to the search's packet; the excitation goes to its history, which has moved on by a frame at the end.
// With measure_noise, signal_to_noise tells in decibels how well the result fits; as in the original it is computed without
// it too, from two sums that are 0. k_wmav_fail for an unknown code book or a part whose length is not a multiple of 4; else
// the error of a step.
// @retail 0x34dc2e
HRESULT search_code_frame(s_wmav_search *search)
{
	float old_excitation[k_most_history + k_most_frame_samples];
	float unweighted_buffer[k_most_order + k_most_frame_samples];
	float synthesis[k_most_frame_samples];
	float no_pitch_part[k_most_frame_samples];
	float memory_buffer[k_most_order + k_most_frame_samples];
	float code[k_most_frame_samples];
	float pitch_target[k_most_frame_samples];
	float pitch_code[k_most_frame_samples];
	float impulse_buffer[k_most_order + k_most_frame_samples];
	float target[k_most_frame_samples];
	float filtered[k_most_frame_samples];
	short indices[10];
	short starts[8];
	short counts[8];
	float *unweighted = unweighted_buffer + k_most_order;
	float *memory_response = memory_buffer + k_most_order;
	float *impulse = impulse_buffer + k_most_order;
	float lag_limits[4];
	float pitch_gain = 0.0f, gain = 0.0f, error_energy = 0.0f, signal_energy = 0.0f, energy = 0.0f, factor = 1.0f;
	float lag, lag_range_128th, predicted, sample, error, unused_match, cross;
	float *excitation, *out, *scaled;
	const float *weighted_target;
	const float *filter, *quantized_filter;
	short part_start = 0, epoch_in_second_half = 0, last_lag_code = 0;
	short index, lag_code, joint_index, difference, pitch, window_next;
	short frame_samples, count, part_gain_factors, lowest_difference, highest_difference, lag_codes;
	word difference_range;
	short i, k;
	HRESULT result;

	// 1. The mode, and what is coded once for the frame
	packet_put_numbers(search->packet, &search->mode_code, 0, (1 << (byte)search->mode_code_width) - 1, 1);
	if (search->pitch_coding == k_pitch_none)
	{
		for (i = 0; i < search->parts; i++)
			search->part_pitches[i] = 0;
	}
	excitation = &search->excitation[search->history_samples];
	frame_samples = search->frame_samples;
	weighted_target = &search->work[k_work_target + search->order];
	part_gain_factors = k_gain_factors / search->parts;
	// The codes of the lags go up in quarters of a sample from the shortest lag to lag_limits[1], in halves to lag_limits[2] and in whole
	// samples to the longest one. The first part has its code in full, the others the difference from the code before.
	lag_range_128th = (search->max_lag - search->min_lag) * (1.0f / 128.0f);
	lag_limits[0] = (float)search->min_lag;
	lag_limits[1] = (float)(int)(k_quarter_lags_end * lag_range_128th);
	lag_limits[2] = (float)(int)(k_half_lags_end * lag_range_128th);
	lag_limits[3] = (float)(search->max_lag - 1);
	difference_range = (word)lag_range_128th * 32;
	lag_codes = (short)((float)((int)((lag_limits[1] - lag_limits[0]) * 4.0f) + (int)(lag_limits[2] - lag_limits[1]) * 2) + ((float)(int)(lag_limits[3] - lag_limits[2]) + 1.0f));
	lowest_difference = -(difference_range >> 1);
	highest_difference = (difference_range >> 1) - 1;
	if (search->pitch_coding == k_pitch_frame)
	{
		pitch = (short)search->pitch;
		packet_put_numbers(search->packet, &pitch, (word)search->min_lag, (word)(search->max_lag - 1), 1);
		search_interpolate_pitch(search);
	}
	else
		lag = search->pitch;
	if (search->code_book == k_code_windows || search->code_book == k_code_unfinished)
	{
		result = search_write_windows(search, starts, counts, &epoch_in_second_half);
		if (result != 0)
			return result;
	}
	for (i = 0; i < search->parts; i++)
	{
		// 2. The target of the part: the weighted speech without what the filters still give from earlier samples
		count = search->part_samples[i];
		quantized_filter = search->quantized_filters[i];
		filter = search->filters[i];
		out = &search->work[k_work_new_part + part_start];
		if (count % 4 != 0)
			return k_wmav_fail;
		if (search->code_books[i] == k_code_noise || search->code_books[i] == k_code_silence)
			result = weighting_impulse_response(impulse, filter, filter, count, search->weight_in, search->weight_out, search->order);
		else
			result = weighting_impulse_response(impulse, filter, quantized_filter, count, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		result = weighting_apply(memory_response, filter, quantized_filter, excitation, count, 0, search->weighting_histories, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		float_sub(weighted_target + part_start, memory_response, pitch_target, count);
		if (count <= k_most_frame_samples)
			float_copy(pitch_target, target, count);
		// 3. The pitch part; `target` keeps what it misses
		switch (search->pitch_coding)
		{
		case k_pitch_none:
			float_clear(excitation, count);
			break;
		case k_pitch_frame:
			adaptive_code_along_lags(excitation, count, &search->lags[part_start]);
			if (count <= k_most_frame_samples)
				float_copy(excitation, pitch_code, count);
			TAKE_PITCH_PART_AWAY
			break;
		case k_pitch_part:
			float_copy(excitation - k_most_history, old_excitation, k_most_history);
			float_copy(&search->residual[part_start], old_excitation + k_most_history, count);
			result = lag_search(pitch_target, old_excitation, impulse, 1, count, lag_limits, &lag, &lag_code, pitch_code, difference_range);
			if (result != 0)
				return result;
			search->part_pitches[i] = (word)lag;
			TAKE_PITCH_PART_AWAY
			if (i == 0)
				packet_put_numbers(search->packet, &lag_code, 0, lag_codes - 1, 1);
			else
			{
				difference = lag_code - last_lag_code;
				packet_put_numbers(search->packet, &difference, lowest_difference, highest_difference, 1);
			}
			// The decoder limits the code in the same way, so that every difference leads to a valid code
			last_lag_code = lag_code;
			if (last_lag_code < -lowest_difference)
				last_lag_code = -lowest_difference;
			if (last_lag_code > lag_codes - highest_difference - 1)
				last_lag_code = lag_codes - highest_difference - 1;
			break;
		}
		// 4. The code vector. The search in windows also wants the target before the weighting filter (`unweighted`); the pitch part is out of
		// the target already, so it gets zeros for it
		if (search->samples_per_second == 8000)
		{
			result = weighting_undo(unweighted, target, filter, quantized_filter, count, search->weight_in, search->weight_out, search->order);
			if (result != 0)
				return result;
		}
		switch (search->code_books[i])
		{
		case k_code_silence:
			noise_code_for_silence(search->seed, count, code, &search->plain_residual[part_start], &gain, i);
			break;
		case k_code_noise:
			noise_code_search(target, impulse, count, code, &gain, indices);
			packet_put_numbers(search->packet, indices, 0, k_noise_places - 1, 1);
			break;
		case k_code_windows:
			float_clear(no_pitch_part, k_most_frame_samples);
			window_code_search(no_pitch_part, unweighted, target, impulse, count, &search->work[k_work_code + part_start], starts, search->half_pitches[i],
				search->window_width, counts, i, &gain, no_pitch_part, 0.0f, 0.0f, 1, 1, &window_next, search->packet, epoch_in_second_half);
			break;
		case k_code_unfinished:
			break;
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			result = pulse_code_search(target, impulse, search->part_pulses[i], count, &search->work[k_work_code + part_start], &gain, search->packet,
				search->search_width);
			if (result != 0)
				return result;
			break;
		default:
			return k_wmav_fail;
		}
		// 5. The gains. For pulses the packet has the factor by which the gain differs from the predicted one, together with the pitch gain
		switch (search->code_books[i])
		{
		case k_code_silence:
			gain_quantize_silence(&gain, &index);
			packet_put_numbers(search->packet, &index, 0, k_silence_gains - 1, 1);
			break;
		case k_code_noise:
			gain_quantize_unvoiced(&gain, &index);
			packet_put_numbers(search->packet, &index, 0, k_unvoiced_gains - 1, 1);
			break;
		case k_code_unfinished:            // no mode uses it: the number that is written was never set
			packet_put_numbers(search->packet, &joint_index, 0, 511, 1);
			break;
		case k_code_windows:
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			// as in the original: not used, `sample` gets its value below
			sample = count;
			predicted = k_mean_code_level / (float)sqrt(MAX(speech_dot_product(&search->work[k_work_code + part_start], &search->work[k_work_code + part_start], count) / (float)count, 1.0f));
			for (k = 0; k < k_gain_factors; k++)
				predicted = (float)(power(search->gain_factors[k], g_gain_prediction[k]) * predicted);
			gain_quantize_pair(energy, filtered, impulse, pitch_target, &search->work[k_work_code + part_start], count, &pitch_gain, &gain, &joint_index, &unused_match,
				predicted, &factor);
			packet_put_numbers(search->packet, &joint_index, 0, k_gain_pairs - 1, 1);
			break;
		default:
			return k_wmav_fail;
		}
		// 6. Remember the factor, once for each eighth of a frame, and put the excitation together
		for (k = k_gain_factors - 1; k >= part_gain_factors; k--)
			search->gain_factors[k] = search->gain_factors[k - part_gain_factors];
		for (k = 0; k < part_gain_factors; k++)
			search->gain_factors[k] = MIN(MAX(factor, k_least_gain_factor), k_most_gain_factor);
		scaled = &search->work[k_work_code + part_start];
		switch (search->code_books[i])
		{
		case k_code_silence:
		case k_code_noise:
			float_mul(code, gain, scaled, count);
			float_copy(&search->work[k_work_code + part_start], out, count);
			break;
		case k_code_windows:
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			speech_mul(&search->work[k_work_code + part_start], gain, scaled, count);
			float_copy(&search->work[k_work_code + part_start], out, count);
			break;
		default:
			return k_wmav_fail;
		}
		float_clear(&search->work[k_work_unused + part_start], count);
		if (search->pitch_coding == k_pitch_none)
		{
			float_copy(out, excitation, count);
			float_clear(&search->work[k_work_pitch_part + part_start], count);
		}
		else
		{
			for (k = 0; k < count; k++)
				excitation[k] = pitch_gain * pitch_code[k];
			float_copy(excitation, &search->work[k_work_pitch_part + part_start], count);
			float_add(excitation, out, excitation, count);
		}
		search->work[k_work_code_gains + i] = gain;
		search->work[k_work_pitch_gains + i] = pitch_gain;
		// 7. What is left of the target
		if (search->measure_noise != 0)
		{
			speech_convolve(synthesis, excitation, impulse, count);
			for (k = 0; k < count; k++)
			{
				sample = pitch_target[k];
				error = sample - synthesis[k];
				error_energy += error * error;
				signal_energy += sample * sample;
			}
		}
		// The histories of the filters move on with this excitation
		result = weighting_apply(memory_response, filter, quantized_filter, excitation, count, 1, search->weighting_histories, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		part_start += count;
		excitation += count;
	}
	search->signal_to_noise = (float)(log10(signal_energy / error_energy) * 10.0);
	excitation = search->excitation;
	float_copy(excitation + frame_samples, excitation, (word)search->history_samples);
	return k_wmav_ok;
}
