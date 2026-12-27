// Codes one frame in the mode of the search state, part by part: adaptive code, new code vector, gains, and their bits. The signal to noise
// ratio that it reaches decides between the modes. encoder_encode_speech calls it.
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
int weighting_zero_input(float *out, const float *filter, const float *synthesis, const float *excitation, short count, int save, float *history,
	float weight_in, float weight_out, word order);
int weighting_undo(float *out, const float *in, const float *filter, const float *synthesis, short count, float weight_in, float weight_out,
	word order);
void search_interpolate_pitch(s_wmav_search *search);
HRESULT search_write_windows(s_wmav_search *search, short *starts, short *counts, short *mode);
HRESULT lag_search(const float *target, const float *excitation, const float *filter, short again, word count, const float *limits, float *lag,
	short *index, float *out, word range);
void adaptive_code_along_lags(float *excitation, short count, const float *lags);
void adaptive_gain(float energy, float cross, float *gain);
void noise_code_for_silence(word seed, short count, float *out, const float *target, float *gain, short frame);
void noise_code_search(const float *target, const float *filter, short count, float *out, float *gain, short *index);
void window_code_search(float *plain, const float *signal, const float *target, const float *filter, short count, float *out, short *starts,
	short pitch, word window, short *counts, short part, float *gain, float *pitch_code, float energy, float cross, int one_pulse, int no_pitch, short *last,
	byte *packet, short few_bits);
int pulse_code_search(const float *target, const float *filter, word pulse_count, short count, float *out, float *gain, byte *packet, word effort);
void gain_quantize_silence(float *gain, short *index);
void gain_quantize_unvoiced(float *gain, short *index);
void gain_quantize_pair(float energy, const float *pitch, const float *code, const float *target, const float *filter, short count,
	float *pitch_gain, float *code_gain, short *index, float *match, float scale, float *factor);

extern const float g_gain_prediction[8];      // prediction of the gain

// Codes the excitation of a frame in one mode: for each part the pitch part, the code vector and their gains. k_wmav_fail for an
// unknown code book or a part whose length is no multiple of 4; else hands the error of a step on.
// @retail 0x34dc2e
HRESULT search_code_frame(s_wmav_search *search)
{
	float old_excitation[576];
	float plain_buffer[176];
	float synthesis[160];
	float windowed[160];
	float ringing_buffer[176];
	float code[160];
	float goal[160];
	float pitch_code[160];
	float impulse_buffer[176];
	float target[160];
	float filtered[160];
	short indices[10];
	short starts[8];
	short counts[8];
	float *plain = plain_buffer + 16;
	float *ringing = ringing_buffer + 16;
	float *impulse = impulse_buffer + 16;
	float limits[4];
	float pitch_gain = 0.0f, gain = 0.0f, noise = 0.0f, signal = 0.0f, energy = 0.0f, factor = 1.0f;
	float lag, step, predicted, sample, error, unused_match, cross;
	float *excitation, *out, *scaled;
	const float *weighted_target;
	const float *filter, *formant;
	short offset = 0, window_mode = 0, last_code = 0;
	short index, code_index, joint_index, difference, pitch, unused;
	short samples, count, per_part, low, high, codes;
	word width;
	short i, k;
	HRESULT result;

	packet_put_numbers(search->packet, &search->mode_code, 0, (1 << (byte)search->mode_code_width) - 1, 1);
	if (search->pitch_coding == k_pitch_none)
	{
		for (i = 0; i < search->parts; i++)
			search->part_pitches[i] = 0;
	}
	excitation = &search->excitation[search->history_samples];
	samples = search->frame_samples;
	weighted_target = &search->work[352 + search->order];
	per_part = 8 / search->parts;
	step = (search->max_lag - search->min_lag) * 0.0078125f;
	limits[0] = (float)search->min_lag;
	limits[1] = (float)(int)(50.0f * step);
	limits[2] = (float)(int)(88.0f * step);
	limits[3] = (float)(search->max_lag - 1);
	width = (word)step * 32;
	codes = (short)((float)((int)((limits[1] - limits[0]) * 4.0f) + (int)(limits[2] - limits[1]) * 2) + ((float)(int)(limits[3] - limits[2]) + 1.0f));
	low = -(width >> 1);
	high = (width >> 1) - 1;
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
		result = search_write_windows(search, starts, counts, &window_mode);
		if (result != 0)
			return result;
	}
	for (i = 0; i < search->parts; i++)
	{
		count = search->part_samples[i];
		formant = search->quantized_filters[i];
		filter = search->filters[i];
		out = &search->work[192 + offset];
		if (count % 4 != 0)
			return k_wmav_fail;
		if (search->code_books[i] == k_code_noise || search->code_books[i] == k_code_silence)
			result = weighting_impulse_response(impulse, filter, filter, count, search->weight_in, search->weight_out, search->order);
		else
			result = weighting_impulse_response(impulse, filter, formant, count, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		result = weighting_zero_input(ringing, filter, formant, excitation, count, 0, search->weighting_histories, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		float_sub(weighted_target + offset, ringing, goal, count);
		if (count <= 160)
			float_copy(goal, target, count);
		switch (search->pitch_coding)
		{
		case k_pitch_none:
			float_clear(excitation, count);
			break;
		case k_pitch_frame:
			adaptive_code_along_lags(excitation, count, &search->lags[offset]);
			if (count <= 160)
				float_copy(excitation, pitch_code, count);
			speech_convolve(filtered, pitch_code, impulse, count);
			energy = speech_dot_product(filtered, filtered, count);
			cross = speech_dot_product(target, filtered, count);
			adaptive_gain(energy, cross, &pitch_gain);
			speech_muladd(filtered, -pitch_gain, target, target, count);
			break;
		case k_pitch_part:
			float_copy(excitation - 416, old_excitation, 416);
			float_copy(&search->residual[offset], old_excitation + 416, count);
			result = lag_search(goal, old_excitation, impulse, 1, count, limits, &lag, &code_index, pitch_code, width);
			if (result != 0)
				return result;
			search->part_pitches[i] = (word)lag;
			speech_convolve(filtered, pitch_code, impulse, count);
			energy = speech_dot_product(filtered, filtered, count);
			cross = speech_dot_product(target, filtered, count);
			adaptive_gain(energy, cross, &pitch_gain);
			speech_muladd(filtered, -pitch_gain, target, target, count);
			if (i == 0)
				packet_put_numbers(search->packet, &code_index, 0, codes - 1, 1);
			else
			{
				difference = code_index - last_code;
				packet_put_numbers(search->packet, &difference, low, high, 1);
			}
			last_code = code_index;
			if (last_code < -low)
				last_code = -low;
			if (last_code > codes - high - 1)
				last_code = codes - high - 1;
			break;
		}
		if (search->samples_per_second == 8000)
		{
			result = weighting_undo(plain, target, filter, formant, count, search->weight_in, search->weight_out, search->order);
			if (result != 0)
				return result;
		}
		switch (search->code_books[i])
		{
		case k_code_silence:
			noise_code_for_silence(search->seed, count, code, &search->plain_residual[offset], &gain, i);
			break;
		case k_code_noise:
			noise_code_search(target, impulse, count, code, &gain, indices);
			packet_put_numbers(search->packet, indices, 0, 255, 1);
			break;
		case k_code_windows:
			float_clear(windowed, 160);
			window_code_search(windowed, plain, target, impulse, count, &search->work[688 + offset], starts, search->half_pitches[i],
				search->window_width, counts, i, &gain, windowed, 0.0f, 0.0f, 1, 1, &unused, search->packet, window_mode);
			break;
		case k_code_unfinished:
			break;
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			result = pulse_code_search(target, impulse, search->part_pulses[i], count, &search->work[688 + offset], &gain, search->packet,
				search->search_width);
			if (result != 0)
				return result;
			break;
		default:
			return k_wmav_fail;
		}
		switch (search->code_books[i])
		{
		case k_code_silence:
			gain_quantize_silence(&gain, &index);
			packet_put_numbers(search->packet, &index, 0, 255, 1);
			break;
		case k_code_noise:
			gain_quantize_unvoiced(&gain, &index);
			packet_put_numbers(search->packet, &index, 0, 63, 1);
			break;
		case k_code_unfinished:            // no mode uses it: the number that is written was never set
			packet_put_numbers(search->packet, &joint_index, 0, 511, 1);
			break;
		case k_code_windows:
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			sample = count;
			predicted = 173.520004272f / (float)sqrt(MAX(speech_dot_product(&search->work[688 + offset], &search->work[688 + offset], count) / (float)count, 1.0f));
			for (k = 0; k < 8; k++)
				predicted = (float)(power(search->gain_factors[k], g_gain_prediction[k]) * predicted);
			gain_quantize_pair(energy, filtered, impulse, goal, &search->work[688 + offset], count, &pitch_gain, &gain, &joint_index, &unused_match,
				predicted, &factor);
			packet_put_numbers(search->packet, &joint_index, 0, 127, 1);
			break;
		default:
			return k_wmav_fail;
		}
		for (k = 7; k >= per_part; k--)
			search->gain_factors[k] = search->gain_factors[k - per_part];
		for (k = 0; k < per_part; k++)
			search->gain_factors[k] = MIN(MAX(factor, 0.05f), 5.0f);
		scaled = &search->work[688 + offset];
		switch (search->code_books[i])
		{
		case k_code_silence:
		case k_code_noise:
			float_mul(code, gain, scaled, count);
			float_copy(&search->work[688 + offset], out, count);
			break;
		case k_code_windows:
		case k_code_pulses_80:
		case k_code_pulses_40:
		case k_code_pulses_20:
			speech_mul(&search->work[688 + offset], gain, scaled, count);
			float_copy(&search->work[688 + offset], out, count);
			break;
		default:
			return k_wmav_fail;
		}
		float_clear(&search->work[848 + offset], count);
		if (search->pitch_coding == k_pitch_none)
		{
			float_copy(out, excitation, count);
			float_clear(&search->work[528 + offset], count);
		}
		else
		{
			for (k = 0; k < count; k++)
				excitation[k] = pitch_gain * pitch_code[k];
			float_copy(excitation, &search->work[528 + offset], count);
			float_add(excitation, out, excitation, count);
		}
		search->work[184 + i] = gain;
		search->work[176 + i] = pitch_gain;
		if (search->measure_noise != 0)
		{
			speech_convolve(synthesis, excitation, impulse, count);
			for (k = 0; k < count; k++)
			{
				sample = goal[k];
				error = sample - synthesis[k];
				noise += error * error;
				signal += sample * sample;
			}
		}
		result = weighting_zero_input(ringing, filter, formant, excitation, count, 1, search->weighting_histories, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		offset += count;
		excitation += count;
	}
	search->signal_to_noise = (float)(log10(signal / noise) * 10.0);
	excitation = search->excitation;
	float_copy(excitation + samples, excitation, (word)search->history_samples);
	return k_wmav_ok;
}
