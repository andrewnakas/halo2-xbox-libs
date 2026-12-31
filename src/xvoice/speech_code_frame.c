// Codes one frame in one mode, part by part: adaptive code, new code vector, gains, and their bits: search_code_frame. encoder_encode_speech
// calls it for each mode that is tried; encoder_pick_mode then chooses one: by the signal to noise ratio that they reach and
// by their bits at 8000 Hz with 500 or 625 bytes a second, else by their order.
// @flags /O1 /Oi
// @symbol _speech_mul 0x3425b8
#include "wmav_functions.h"

double sqrt(double);
double log10(double);
#pragma intrinsic(sqrt, log10)

void speech_mul(const float *a, float factor, float *out, word count);   // speech_vectors.c, the same as float_mul

// The predicted root of the mean square of a code vector with its gain; the decoder has it in g_mean_code_level.
#define k_mean_code_level 173.520004272f

#define k_unfinished_gain_codes 512    // for k_code_unfinished; windows and pulses have k_gain_pairs

extern const float g_gain_prediction[k_gain_factors];      // weights of the last gain factors; the last two are 0, and the decoder leaves them out

// Finds the best gain of the pitch part after the filter, and takes it out of `target`.
#define TAKE_PITCH_PART_AWAY \
	speech_convolve(filtered, pitch_code, impulse, count); \
	energy = speech_dot_product(filtered, filtered, count); \
	cross = speech_dot_product(target, filtered, count); \
	adaptive_gain(energy, cross, &pitch_gain); \
	speech_muladd(filtered, -pitch_gain, target, target, count);

// Where a part begins in one of the arrays of search->work, which hold a frame each.
#define PART_OF(array) &search->work[array + part_start]

// Works out how the lags of the frame are coded. The codes go up in quarters of a sample from the shortest lag, lag_limits[0], to lag_limits[1], in
// halves to lag_limits[2] and in whole samples to the longest one, lag_limits[3]. `lag_codes` receives their number, and `difference_range` the
// number of codes for the difference between the lags of two parts.
static __forceinline void find_lag_codes(const s_wmav_search *search, float *lag_limits, word *difference_range, short *lag_codes)
{
	float lag_range_128th = (search->max_lag - search->min_lag) * (1.0f / 128.0f);

	lag_limits[0] = (float)search->min_lag;
	lag_limits[1] = (float)(int)(k_quarter_lags_end * lag_range_128th);
	lag_limits[2] = (float)(int)(k_half_lags_end * lag_range_128th);
	lag_limits[3] = (float)(search->max_lag - 1);
	*difference_range = (word)lag_range_128th * k_lag_difference_codes;
	*lag_codes = (short)((float)((int)((lag_limits[1] - lag_limits[0]) * 4.0f) + (int)(lag_limits[2] - lag_limits[1]) * 2)
		+ ((float)(int)(lag_limits[3] - lag_limits[2]) + 1.0f));
}

// Puts the code of a part's lag into the packet: for the first part of the frame in full, for the others the difference from `last_lag_code`. Then
// last_lag_code becomes the code of this part, limited so that every difference leads to a valid code; the decoder limits it in the same way.
static __forceinline void put_lag_code(s_wmav_search *search, short part, short *lag_code, short *last_lag_code, short lag_codes, short lowest_difference,
	short highest_difference)
{
	short difference;

	if (part == 0)
		packet_put_numbers(&search->packet, lag_code, 0, lag_codes - 1, 1);
	else
	{
		difference = *lag_code - *last_lag_code;
		packet_put_numbers(&search->packet, &difference, lowest_difference, highest_difference, 1);
	}
	*last_lag_code = *lag_code;
	if (*last_lag_code < -lowest_difference)
		*last_lag_code = -lowest_difference;
	if (*last_lag_code > lag_codes - highest_difference - 1)
		*last_lag_code = lag_codes - highest_difference - 1;
}

// Predicts the gain of a code vector: the gain that brings it to the usual level, times the last gain factors, each to the power of its weight.
static __forceinline float predicted_gain(const s_wmav_search *search, const float *code, short count)
{
	float predicted;
	short k;

	predicted = k_mean_code_level / (float)sqrt(MAX(speech_dot_product(code, code, count) / (float)count, 1.0f));
	for (k = 0; k < k_gain_factors; k++)
		predicted = (float)(power(search->gain_factors[k], g_gain_prediction[k]) * predicted);
	return predicted;
}

// Puts the gain factor of a part in front of the ones that are remembered, `eighths` times: once for each eighth of a frame that the part has.
static __forceinline void remember_gain_factor(s_wmav_search *search, const float *factor, short eighths)
{
	short k;

	for (k = k_gain_factors - 1; k >= eighths; k--)
		search->gain_factors[k] = search->gain_factors[k - eighths];
	for (k = 0; k < eighths; k++)
		search->gain_factors[k] = MIN(MAX(*factor, k_least_gain_factor), k_most_gain_factor);
}

// Adds the energy of the wanted samples and that of what the synthesized ones miss to the sums of the frame.
static __forceinline void add_energies(const float *wanted, const float *synthesis, short count, float *error_energy, float *signal_energy)
{
	float sample, error;
	short k;

	for (k = 0; k < count; k++)
	{
		sample = wanted[k];
		error = sample - synthesis[k];
		*error_energy += error * error;
		*signal_energy += sample * sample;
	}
}

// Codes the excitation of a frame in one mode: for each part the pitch part (the old excitation), the code vector and their gains. The bits
// go to the search's packet; the excitation goes to its history, which has moved on by a frame at the end. With measure_noise,
// signal_to_noise tells in decibels how well the result fits. As in the original signal_to_noise is computed without measure_noise too, as
// the logarithm of 0 / 0, which is not a number; that is so at all sample rates but 8000 Hz, and there nothing reads it. Returns k_wmav_ok,
// k_wmav_fail for an unknown code book or a part whose length is not a multiple of 4, or the error of a step.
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
	short noise_indices[10];                // only the first one is used
	short window_starts[k_most_frame_parts];     // by half of the frame
	short window_counts[k_most_frame_parts];
	float *unweighted = unweighted_buffer + k_most_order;
	float *memory_response = memory_buffer + k_most_order;
	float *impulse = impulse_buffer + k_most_order;
	float lag_limits[4];
	float pitch_gain = 0.0f, gain = 0.0f, error_energy = 0.0f, signal_energy = 0.0f, energy = 0.0f, factor = 1.0f;
	float lag, predicted, unused_match, cross;
	float *excitation, *out, *scaled;
	const float *weighted_target;
	const float *filter, *quantized_filter;
	short part_start = 0, epoch_in_second_half = 0, last_lag_code = 0;
	short index, lag_code, joint_index, pitch, window_next;
	short frame_samples, count, part_gain_factors, lowest_difference, highest_difference, lag_codes;
	word difference_range;
	short i, k;
	HRESULT result;

	// 1. The mode, and what is coded once for the frame
	packet_put_numbers(&search->packet, &search->mode_code, 0, (1 << (byte)search->mode_code_width) - 1, 1);
	if (search->pitch_coding == k_pitch_none)
	{
		for (i = 0; i < search->parts; i++)
			search->part_pitches[i] = 0;
	}
	excitation = &search->excitation[search->history_samples];
	frame_samples = search->frame_samples;
	weighted_target = &search->work[k_work_target + search->order];
	part_gain_factors = k_gain_factors / search->parts;
	find_lag_codes(search, lag_limits, &difference_range, &lag_codes);
	lowest_difference = -(difference_range >> 1);
	highest_difference = (difference_range >> 1) - 1;
	if (search->pitch_coding == k_pitch_frame)
	{
		pitch = (short)search->pitch;
		packet_put_numbers(&search->packet, &pitch, (word)search->min_lag, (word)(search->max_lag - 1), 1);
		search_interpolate_pitch(search);
	}
	else
		lag = search->pitch;
	if (search->code_book == k_code_windows || search->code_book == k_code_unfinished)
	{
		result = search_write_windows(search, window_starts, window_counts, &epoch_in_second_half);
		if (result != 0)
			return result;
	}
	for (i = 0; i < search->parts; i++)
	{
		// 2. The target of the part: the weighted speech without what the filters still give from earlier samples
		count = search->part_samples[i];
		quantized_filter = search->quantized_filters[i];
		filter = search->filters[i];
		out = PART_OF(k_work_new_part);
		if (count % 4 != 0)
			return k_wmav_fail;
		if (search->code_books[i] == k_code_noise || search->code_books[i] == k_code_silence)
			result = weighting_impulse_response(impulse, filter, filter, count, search->weight_in, search->weight_out, search->order);
		else
			result = weighting_impulse_response(impulse, filter, quantized_filter, count, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		result = weighting_apply(memory_response, filter, quantized_filter, excitation, count, 0, search->weighting_histories,
			search->weight_in, search->weight_out, search->order);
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
			result = lag_search(pitch_target, old_excitation, impulse, k_search_near_guess, count, lag_limits, &lag, &lag_code, pitch_code,
				difference_range);
			if (result != 0)
				return result;
			search->part_pitches[i] = (word)lag;
			TAKE_PITCH_PART_AWAY
			put_lag_code(search, i, &lag_code, &last_lag_code, lag_codes, lowest_difference, highest_difference);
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
			noise_code_search(target, impulse, count, code, &gain, noise_indices);
			packet_put_numbers(&search->packet, noise_indices, 0, k_noise_places - 1, 1);
			break;
		case k_code_windows:
			float_clear(no_pitch_part, k_most_frame_samples);
			window_code_search(no_pitch_part, unweighted, target, impulse, count, PART_OF(k_work_code), window_starts,
				search->half_pitches[i], search->window_width, window_counts, i, &gain, no_pitch_part, 0.0f, 0.0f, k_with_extra_pulse,
				k_pitch_part_is_out, &window_next, &search->packet, epoch_in_second_half);
			break;
		case k_code_unfinished:
			break;
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			result = pulse_code_search(target, impulse, search->part_pulses[i], count, PART_OF(k_work_code), &gain, &search->packet,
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
			packet_put_numbers(&search->packet, &index, 0, k_silence_gains - 1, 1);
			break;
		case k_code_noise:
			gain_quantize_unvoiced(&gain, &index);
			packet_put_numbers(&search->packet, &index, 0, k_unvoiced_gains - 1, 1);
			break;
		case k_code_unfinished:            // its only mode has no number, so no stream has it; the index that is written was never set
			packet_put_numbers(&search->packet, &joint_index, 0, k_unfinished_gain_codes - 1, 1);
			break;
		case k_code_windows:
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			predicted = predicted_gain(search, PART_OF(k_work_code), count);
			gain_quantize_pair(energy, filtered, impulse, pitch_target, PART_OF(k_work_code), count, &pitch_gain, &gain,
				&joint_index, &unused_match, predicted, &factor);
			packet_put_numbers(&search->packet, &joint_index, 0, k_gain_pairs - 1, 1);
			break;
		default:
			return k_wmav_fail;
		}
		// 6. The excitation: the code vector with its gain, and the pitch part with its own
		remember_gain_factor(search, &factor, part_gain_factors);
		scaled = PART_OF(k_work_code);
		switch (search->code_books[i])
		{
		case k_code_silence:
		case k_code_noise:
			float_mul(code, gain, scaled, count);
			float_copy(PART_OF(k_work_code), out, count);
			break;
		case k_code_windows:
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			speech_mul(PART_OF(k_work_code), gain, scaled, count);
			float_copy(PART_OF(k_work_code), out, count);
			break;
		default:
			return k_wmav_fail;
		}
		float_clear(PART_OF(k_work_unused), count);
		if (search->pitch_coding == k_pitch_none)
		{
			float_copy(out, excitation, count);
			float_clear(PART_OF(k_work_pitch_part), count);
		}
		else
		{
			for (k = 0; k < count; k++)
				excitation[k] = pitch_gain * pitch_code[k];
			float_copy(excitation, PART_OF(k_work_pitch_part), count);
			float_add(excitation, out, excitation, count);
		}
		search->work[k_work_code_gains + i] = gain;
		search->work[k_work_pitch_gains + i] = pitch_gain;
		// 7. What is left of the target
		if (search->measure_noise != 0)
		{
			speech_convolve(synthesis, excitation, impulse, count);
			add_energies(pitch_target, synthesis, count, &error_energy, &signal_energy);
		}
		// The histories of the filters move on with this excitation
		result = weighting_apply(memory_response, filter, quantized_filter, excitation, count, 1, search->weighting_histories,
			search->weight_in, search->weight_out, search->order);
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
