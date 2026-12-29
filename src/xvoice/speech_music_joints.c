// Joins speech and music in the decoder: fades from one to the other, and gives the speech filters the end of the music as
// their past. This build has no music decoder, so nothing here runs in the game. Begin with decoder_blend_music_into_speech
// and decoder_blend_speech_into_music.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
#pragma intrinsic(memcpy, memset)

#define k_blend_block 64
#define k_blend_blocks 7
#define k_filtered_blocks 4                               // of them go through the speech filters
#define k_blend_step 0.0022271716f                        // 1 / (7 * 64 + 1)
#define k_first_share 0.31076923f                         // 0.3 and a step; after 64 samples it is 1
#define k_share_step 0.01076923f                          // 0.7 / 65
#define MIN(a, b) ((a) < (b) ? (a) : (b))

void float_clear(float *values, word count);
void lpc_weight(float *out, const float *in, float weight, word order);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);
int prediction_filter(float *to, const float *from, const float *filter, float *history, word count, word order);
void lsf_to_lpc(const float *lsf, float *filter, int order);
// the definition has one parameter less: nothing reads `unused`
HRESULT post_filter_block(const float *input, float *out, const float *filter, float *state, word lag, word count, word mode, word order, word history, word min_lag,
	word max_lag, word shape, int take_tilt_out, byte high_pass, void *forward, void *inverse, word *overlap_left, int enabled,
	float unused);

// Remembers where the samples of the last music stand that the caller does not get, from `start` to `end`, because speech begins
// there; decoder_blend_music_into_speech fades them out. At most a superframe of them. Always k_wmav_ok.
// @retail 0x346109
HRESULT decoder_note_music_tail(s_wmav_decoder *decoder, word end, word start)
{
	decoder->music_tail_count = end - start;
	decoder->music_tail_count = MIN(decoder->music_tail_count, decoder->superframe_frames * decoder->frame_samples);
	decoder->music_tail = decoder->samples + start;
	return k_wmav_ok;
}

// Fades in a straight line from the end of the music to the superframe of speech that was just decoded.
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

// Prepares the speech filters after music: the residual of the music in front of the speech becomes the old excitation, and
// its last samples the history of the synthesis filter. Does nothing for an order that is not 2 to 16.
// @retail 0x3461b2
void decoder_prime_speech(s_wmav_decoder *decoder)
{
	float history[k_most_order];
	float filter[k_most_order];
	float *music;
	float *old_excitation;
	int i, order;

	if (decoder->order > 1 && decoder->order <= k_most_order)
	{
		music = (float *)((byte *)decoder->output - (decoder->history_samples << 2));
		old_excitation = decoder->excitation_history;
		order = decoder->order;
		// the filters keep their histories backward, the newest value first
		for (i = 0; i < order; i++)
			history[i] = music[-1 - i];
		memcpy(decoder->last_lsf, decoder->lsfs[0], order * sizeof(float));
		lsf_to_lpc(decoder->lsfs[0], filter, decoder->order);
		prediction_filter(old_excitation, music, filter, history, (word)decoder->history_samples, decoder->order);
		for (i = 0; i < decoder->order; i++)
			decoder->output_history[i] = decoder->output[-1 - i];
	}
}

// Prepares the memory of the post filter after music by running the filter over the music in front of the speech, 80 samples
// at a time; its output is dropped. Does nothing for an order that is not 2 to 16.
// @retail 0x3462a3
void decoder_prime_post_filter(s_wmav_decoder *decoder)
{
	float *high_pass_memory = (float *)&decoder->post_filter[k_post_filter_high_pass];
	const float *music_end = decoder->output;
	const float *music;
	float filtered[k_prime_block];
	float filter[k_most_order];
	word count, lag, mode;
	int i;

	if (decoder->order > 1 && decoder->order <= k_most_order)
	{
		count = 0;
		while (count + k_prime_block < decoder->history_samples)
			count += k_prime_block;
		switch (decoder->code_book)
		{
		case k_code_silence:
			mode = k_post_filter_silence;
			break;
		case k_code_noise:
			mode = k_post_filter_noise;
			break;
		default:
			mode = k_post_filter_pitch;
			break;
		}
		lag = decoder->part_pitches[0];
		lsf_to_lpc(decoder->lsfs[0], filter, decoder->order);
		music = music_end - count;
		float_clear((float *)decoder->post_filter, k_post_filter_state);
		for (i = 0; i < count; i += k_prime_block)
			post_filter_block(music + i, filtered, filter, (float *)decoder->post_filter, lag, k_prime_block, mode, decoder->order, (word)decoder->history_samples,
				(word)decoder->min_lag, (word)decoder->max_lag, decoder->post_filter_shape, decoder->post_filter_tilt, decoder->post_filter_high_pass, decoder->forward_fft,
				decoder->inverse_fft, &decoder->post_filter_overlap_left, decoder->post_filter_enabled, decoder->post_filter_unused);
		memset(high_pass_memory, 0, k_post_filter_high_pass_size * sizeof(float));
	}
}

// Blends the end of the speech into the music that follows, for 7 blocks of 64 samples. The first 4 run through the filters
// of the last speech, all of them through the post filter, whose share gets smaller from sample to sample. `out` may be `in`.
// A call may end between two blocks, and the next one goes on there.
// k_wmav_fail if the music ends within one of these blocks, or for an order that is not 2 to 16; else the error of the post
// filter.
// @retail 0x346417
HRESULT decoder_blend_speech_into_music(s_wmav_decoder *decoder, const short *in, short *out, word count)
{
	float weighted[k_most_order];
	float filter[k_most_order];
	float buffers[2][k_most_order + k_blend_block];
	float *residual = buffers[1] + k_most_order;
	float *input = buffers[0] + k_most_order;
	float *residual_history = decoder->blend_histories;
	float *synthesis_history = residual_history + k_most_order;
	float weight, share, smoothed;
	word mode;
	int done, i;
	dword size;
	HRESULT result;

	size = count;
	if ((dword)decoder->blend_blocks * k_blend_block + size < k_blend_blocks * k_blend_block && (size & (k_blend_block - 1)) != 0)
		return k_wmav_fail;
	if (decoder->order > k_most_order || decoder->order <= 1)
		return k_wmav_fail;
	lsf_to_lpc(decoder->last_lsf, filter, decoder->order);
	lpc_weight(weighted, filter, 0.8f, decoder->order);
	mode = decoder->last_post_filter_mode;
	if (mode != k_post_filter_silence)
		mode = k_post_filter_music;
	done = 0;
	// The filters go on from the speech. `weight` is the share of the signal that has not gone through the post filter
	if (decoder->blend_blocks == 0)
	{
		memcpy(residual_history, decoder->output_history, decoder->order * sizeof(float));
		memcpy(synthesis_history, decoder->output_history, decoder->order * sizeof(float));
		weight = k_blend_step;
	}
	else
		weight = decoder->blend_weight;
	for (; (dword)decoder->blend_blocks < k_blend_blocks && done < count; done += k_blend_block)
	{
		for (i = 0; i < k_blend_block; i++)
			input[i] = in[done + i];
		if ((dword)decoder->blend_blocks < k_filtered_blocks)
		{
			prediction_filter(residual, input, weighted, decoder->blend_histories, k_blend_block, decoder->order);
			if (decoder->blend_blocks == 0)
			{
				// the first block also goes smoothly from the last excitation to the residual of the music
				share = k_first_share;
				smoothed = decoder->excitation_history[decoder->history_samples - 1];
				for (i = 0; i < k_blend_block; i++)
				{
					smoothed = (float)(1.0 - share) * smoothed + share * residual[i];
					residual[i] = smoothed;
					share = (float)(share + k_share_step);
				}
			}
			synthesis_filter(residual, residual, weighted, residual_history + k_most_order, k_blend_block, decoder->order, 1, 1);
			memcpy(input, residual, k_blend_block * sizeof(float));
		}
		result = post_filter_block(input, residual, filter, (float *)decoder->post_filter, decoder->last_pitch, k_blend_block, mode, decoder->order, (word)(decoder->max_lag + k_lag_margin),
			(word)decoder->min_lag, (word)decoder->max_lag, decoder->post_filter_shape, decoder->post_filter_tilt, decoder->post_filter_high_pass, decoder->forward_fft,
			decoder->inverse_fft, &decoder->post_filter_overlap_left, decoder->post_filter_enabled, decoder->post_filter_unused);
		if (result)
			return result;
		for (i = 0; i < k_blend_block; i++)
		{
			out[done + i] = (short)((float)(1.0 - weight) * residual[i] + weight * input[i] + 0.5f);
			weight += k_blend_step;
		}
		decoder->blend_blocks++;
	}
	decoder->blend_weight = weight;
	if (decoder->blend_blocks == k_blend_blocks)
		decoder->is_blending = 0;
	return k_wmav_ok;
}

// Keeps the last samples of music in front of the output buffer, where the speech filters look for the past. Always
// k_wmav_ok.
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
