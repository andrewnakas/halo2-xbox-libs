// The weighting filter, which lets the search make its errors where the speech hides them; and what the prediction leaves of a frame. Begin
// with search_make_residual and search_weight_target. The weighting filter is A(z / weight_in) / A(z / weight_out), where A is the prediction
// filter; "synthesis" is the filter 1 / A of the decoder, with the quantised coefficients.
// @flags /O1 /Oi
#include "wmav_lib.h"

void float_clear(float *values, word count);
void float_copy(const float *from, float *to, word count);
int prediction_filter(float *to, const float *from, const float *filter, float *history, word count, word order);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);
void lpc_weight(float *out, const float *in, float weight, word order);
void lsf_interpolate(float *out, const float *from, const float *to, float weight, word order);
void lsf_to_lpc(const float *lsf, float *filter, int order);

// With `save` synthesis and weighting filter over an excitation; their ends stay in the histories (16 values each: synthesis, zeros,
// poles). Without it, what the filters still give from the past if nothing comes in; the histories stay. Returns 0.
// @retail 0x34e7b7
int weighting_zero_input(float *out, const float *filter, const float *synthesis, const float *excitation, short count, int save, float *history,
	float weight_in, float weight_out, short order)
{
	float work[16];
	float poles[16];
	float zeros[16];
	float *in_history = history + 16;
	float *out_history = history + 32;
	int result;

	lpc_weight(zeros, filter, weight_in, order);
	lpc_weight(poles, filter, weight_out, order);
	if (save)
	{
		synthesis_filter(out, excitation, synthesis, history, count, order, 1, 1);
		result = prediction_filter(out, out, zeros, in_history, count, order);
		if (result != 0)
			return result;
		synthesis_filter(out, out, poles, out_history, count, order, 1, 1);
	}
	else
	{
		float_clear(out, count);
		synthesis_filter(out, out, synthesis, history, count, order, 1, 0);
		if (order <= 16)
			float_copy(in_history, work, order);
		result = prediction_filter(out, out, zeros, work, count, order);
		if (result != 0)
			return result;
		synthesis_filter(out, out, poles, out_history, count, order, 1, 0);
	}
	return 0;
}

// From the weighted signal back to the excitation: all three filters turned around, with empty histories. The first sample goes through
// unchanged. Returns 0.
// @retail 0x34e8c4
int weighting_undo(float *out, const float *in, const float *filter, const float *synthesis, short count, float weight_in, float weight_out, short order)
{
	float weighted[16];
	float history[16];
	float first;
	int result;

	float_clear(history, order);
	result = prediction_filter(out, in, synthesis, history, count, order);
	if (result != 0)
		return result;
	out[0] = in[0];
	lpc_weight(weighted, filter, weight_in, order);
	float_clear(history, order);
	first = out[0];
	synthesis_filter(out, out, weighted, history, count, order, 1, 0);
	out[0] = first;
	lpc_weight(weighted, filter, weight_out, order);
	first = out[0];
	result = prediction_filter(out, out, weighted, history, count, order);
	if (result != 0)
		return result;
	out[0] = first;
	return 0;
}

// Impulse response of synthesis and weighting filter, `count` samples. In front of `out` must be room for `order` values. Returns 0.
// @retail 0x34e98a
int weighting_impulse_response(float *out, const float *filter, const float *synthesis, short count, float weight_in, float weight_out, short order)
{
	float weighted[16];
	float history[16];
	int result;

	float_clear(out - order, (word)(count + order));
	out[0] = 1.0f;
	synthesis_filter(out, out, synthesis, history, count, order, 0, 0);
	lpc_weight(weighted, filter, weight_in, order);
	float_clear(history, order);
	result = prediction_filter(out, out, weighted, history, count, order);
	if (result != 0)
		return result;
	lpc_weight(weighted, filter, weight_out, order);
	float_clear(out - order, order);
	synthesis_filter(out, out, weighted, history, count, order, 0, 0);
	return 0;
}

// The filters of each part, between those of the last frame and of this one, and what the prediction leaves of the speech, with 80 samples
// before the frame and 80 behind it: residual_before, plain_residual. Fails if prediction_filter does, which it never does.
// @retail 0x34ea44
HRESULT search_make_residual(s_wmav_search *search)
{
	const float *lsf_to = search->lsf;
	const float *lsf_from = search->last_lsf;
	const float *quantized_to = search->quantized_lsf;
	const float *quantized_from = search->last_quantized_lsf;
	const float *input = search->input;
	const float *next_filter = search->next_filter;
	word order = search->order;
	word parts = search->parts;
	word count = search->frame_samples;
	float history[16];
	float lsf[16];
	float *before, *residual;
	float weight;
	word i;
	float *at;
	HRESULT result;

	float_clear(history, order);
	for (i = 0; i < parts; i++)
	{
		weight = (float)(2 * i + 1) / (float)(2 * parts);
		lsf_interpolate(lsf, lsf_from, lsf_to, weight, order);
		lsf_to_lpc(lsf, search->filters[i], order);
		lsf_interpolate(lsf, quantized_from, quantized_to, weight, order);
		lsf_to_lpc(lsf, search->quantized_filters[i], order);
	}
	// 80 samples in front of the frame, the frame part by part, and 80 samples behind it, each with its own filter
	before = search->residual_before;
	float_copy(input - 80, before, 80);
	residual = before + 80;
	float_copy(input, residual, (word)(count + 80));
	if (order <= 16)
		lsf_to_lpc(lsf_from, lsf, order);
	result = prediction_filter(before, before, lsf, history, 80, order);
	if (result != 0)
		return result;
	at = residual;
	for (i = 0; i < parts; i++)
	{
		result = prediction_filter(at, at, search->filters[i], history, search->part_samples[i], order);
		if (result != 0)
			return result;
		at += search->part_samples[i];
	}
	return prediction_filter(at, at, next_filter, history, 80, order);
}

// The speech that the search shall hit (work[k_work_speech]), through the weighting filter to work[k_work_target].
// @retail 0x34ec1f
HRESULT search_weight_target(s_wmav_search *search)
{
	float zeros_out[160];
	float weighted[16];
	float *in = &search->work[k_work_speech + search->order];
	float *out = &search->work[k_work_target + search->order];
	float *filter;
	HRESULT result;
	short part_start = 0;
	short i;

	for (i = 0; i < search->parts; i++)
	{
		filter = search->filters[i];
		lpc_weight(weighted, filter, search->weight_in, search->order);
		result = prediction_filter(zeros_out, in + part_start, weighted, search->zeros_history, search->part_samples[i], search->order);
		if (result != 0)
			return result;
		lpc_weight(weighted, filter, search->weight_out, search->order);
		synthesis_filter(out + part_start, zeros_out, weighted, search->poles_history, search->part_samples[i], search->order, 1, 1);
		part_start += search->part_samples[i];
	}
	return k_wmav_ok;
}
