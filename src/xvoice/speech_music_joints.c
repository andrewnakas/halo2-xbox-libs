// Where speech and music meet in the decoder: fades from one to the other, and fills the filters with the end of the music before speech
// begins.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
#pragma intrinsic(memcpy, memset)

#define MIN(a, b) ((a) < (b) ? (a) : (b))

void float_clear(float *values, word count);
void lpc_weight(float *out, const float *in, float weight, word order);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);
int prediction_filter(float *to, const float *from, const float *filter, float *history, word count, word order);
void lsf_to_lpc(const float *lsf, float *filter, int order);
HRESULT post_filter_block(const float *input, float *out, const float *filter, float *state, word lag, word count, word mode, word order, word history, word min_lag,
	word max_lag, word shape, int take_tilt_out, byte high_pass, void *forward, void *inverse, word *overlap_left, int enabled,
	float unused);

// Remembers where the last samples of the music stand, at most a superframe of them, for decoder_blend_music_into_speech.
// @retail 0x346109
HRESULT decoder_note_music_tail(s_wmav_decoder *decoder, word end, word start)
{
	decoder->music_tail_count = end - start;
	decoder->music_tail_count = MIN(decoder->music_tail_count, decoder->superframe_frames * decoder->frame_samples);
	decoder->music_tail = decoder->samples + start;
	return k_wmav_ok;
}

// Fades on a straight line from the end of the music to the speech that was just decoded.
// @retail 0x346150
void decoder_blend_music_into_speech(s_wmav_decoder *decoder)
{
	const short *music = decoder->music_tail;
	float *out = decoder->output;
	short count = decoder->music_tail_count;
	short i;
	int value;
	float rest;
	float weight, step;

	step = weight = 1.0f / (count + 1);
	for (i = 0; i < count; i++)
	{
		value = music[i];
		rest = ((float)(1.0 - weight));
		out[i] = value * rest + weight * out[i];
		weight = (float)(weight + step);
	}
}

// Fills the filters from the music in front of the speech: what the prediction leaves of it becomes the old excitation. Nothing
// for an order that is not 2 to 16.
// @retail 0x3461b2
void decoder_prime_speech(s_wmav_decoder *decoder)
{
	float history[16];
	float filter[16];
	float *music;
	float *out;
	int i, order;

	if (decoder->order > 1 && decoder->order <= 16)
	{
		music = (float *)((byte *)decoder->output - (decoder->history_samples << 2));
		out = decoder->excitation_history;
		order = decoder->order;
		for (i = 0; i < order; i++)
			history[i] = music[-1 - i];
		memcpy(decoder->last_lsf, decoder->lsfs[0], order * sizeof(float));
		lsf_to_lpc(decoder->lsfs[0], filter, decoder->order);
		prediction_filter(out, music, filter, history, (word)decoder->history_samples, decoder->order);
		for (i = 0; i < decoder->order; i++)
			decoder->output_history[i] = decoder->output[-1 - i];
	}
}

// Runs the post filter over the music in front of the speech, 80 samples at a time, so that its state fits. Nothing for an
// order that is not 2 to 16.
// @retail 0x3462a3
void decoder_prime_post_filter(s_wmav_decoder *decoder)
{
	float *high_pass_memory = (float *)&decoder->post_filter[0x261];
	const float *music_end = decoder->output;
	const float *music;
	float filtered[80];
	float filter[16];
	word count, lag, mode;
	int i;

	if (decoder->order > 1 && decoder->order <= 16)
	{
		count = 0;
		while (count + 80 < decoder->history_samples)
			count += 80;
		switch (decoder->code_book)
		{
		case k_code_silence:
			mode = 0;
			break;
		case k_code_noise:
			mode = 1;
			break;
		default:
			mode = 2;
			break;
		}
		lag = decoder->part_pitches[0];
		lsf_to_lpc(decoder->lsfs[0], filter, decoder->order);
		music = music_end - count;
		float_clear((float *)decoder->post_filter, 0x307);
		for (i = 0; i < count; i += 80)
			post_filter_block(music + i, filtered, filter, (float *)decoder->post_filter, lag, 80, mode, decoder->order, (word)decoder->history_samples,
				(word)decoder->min_lag, (word)decoder->max_lag, decoder->post_filter_shape, decoder->post_filter_tilt, decoder->post_filter_high_pass, decoder->real_fft,
				decoder->complex_fft, &decoder->post_filter_overlap_left, decoder->post_filter_enabled, decoder->post_filter_unused);
		memset(high_pass_memory, 0, 6 * sizeof(float));
	}
}

// Goes from speech to the music that follows, in 7 blocks of 64 samples: the first 4 run through the speech filters, all of
// them through the post filter, whose share gets smaller. k_wmav_fail if the music ends within one of these blocks, or for an
// order that is not 2 to 16.
// @retail 0x346417
HRESULT decoder_blend_speech_into_music(s_wmav_decoder *decoder, const short *in, short *out, word count)
{
	float weighted[16];
	float filter[16];
	float buffers[2][16 + 64];
	float *residual = buffers[1] + 16;
	float *input = buffers[0] + 16;
	float *memory = decoder->blend_histories;
	float *old_memory = memory + 16;
	float weight, share, last;
	word mode;
	int done, i;
	dword size;
	HRESULT result;

	size = count;
	if ((dword)decoder->blend_blocks * 64 + size < 448 && (size & 63) != 0)
		return k_wmav_fail;
	if (decoder->order > 16 || decoder->order <= 1)
		return k_wmav_fail;
	lsf_to_lpc(decoder->last_lsf, filter, decoder->order);
	lpc_weight(weighted, filter, 0.8f, decoder->order);
	mode = decoder->last_post_filter_mode;
	if (mode != 0)
		mode = 3;
	done = 0;
	if (decoder->blend_blocks == 0)
	{
		memcpy(memory, decoder->output_history, decoder->order * sizeof(float));
		memcpy(old_memory, decoder->output_history, decoder->order * sizeof(float));
		weight = 0.0022271716f;
	}
	else
		weight = decoder->blend_weight;
	for (; (dword)decoder->blend_blocks < 7 && done < count; done += 64)
	{
		for (i = 0; i < 64; i++)
			input[i] = in[done + i];
		if ((dword)decoder->blend_blocks < 4)
		{
			prediction_filter(residual, input, weighted, decoder->blend_histories, 64, decoder->order);
			if (decoder->blend_blocks == 0)
			{
				share = 0.31076923f;
				last = decoder->excitation_history[decoder->history_samples - 1];
				for (i = 0; i < 64; i++)
				{
					last = (float)(1.0 - share) * last + share * residual[i];
					residual[i] = last;
					share = (float)(share + 0.01076923f);
				}
			}
			synthesis_filter(residual, residual, weighted, memory + 16, 64, decoder->order, 1, 1);
			memcpy(input, residual, 64 * sizeof(float));
		}
		result = post_filter_block(input, residual, filter, (float *)decoder->post_filter, decoder->last_pitch, 64, mode, decoder->order, (word)(decoder->max_lag + 8),
			(word)decoder->min_lag, (word)decoder->max_lag, decoder->post_filter_shape, decoder->post_filter_tilt, decoder->post_filter_high_pass, decoder->real_fft,
			decoder->complex_fft, &decoder->post_filter_overlap_left, decoder->post_filter_enabled, decoder->post_filter_unused);
		if (result)
			return result;
		for (i = 0; i < 64; i++)
		{
			out[done + i] = (short)((float)(1.0 - weight) * residual[i] + weight * input[i] + 0.5f);
			weight += 0.0022271716f;
		}
		decoder->blend_blocks++;
	}
	decoder->blend_weight = weight;
	if (decoder->blend_blocks == 7)
		decoder->is_blending = 0;
	return k_wmav_ok;
}

// Keeps the last samples that were played in front of the output buffer, where the filters look for the past.
// @retail 0x346748
HRESULT decoder_note_history(s_wmav_decoder *decoder, const short *samples, word count)
{
	word history = (word)(decoder->history_samples + decoder->order);
	float *out = decoder->output - history;
	word from, i;

	if (count > history)
	{
		from = count - history;
		for (i = 0; i < history; i++)
			out[i] = samples[from++];
	}
	else
	{
		for (i = 0; i < history - count; i++)
		{
			from = i + count;
			out[i] = out[from];
		}
		from = 0;
		while (i < history)
			out[i++] = samples[from++];
	}
	return k_wmav_ok;
}
