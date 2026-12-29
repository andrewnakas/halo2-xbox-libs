// The weighting filter, which lets the search make its errors where the speech hides them: begin with search_make_residual
// and search_weight_target.
// The filter is A(z / weight_in) / A(z / weight_out). A is the prediction filter with its leading 1, and A(z / w) means that
// coefficient n is multiplied by w to the power of n (lpc_weight). In front of it stands the synthesis filter, 1 / A: that of the
// decoder with the quantized coefficients (`synthesis`), or for noise the same A as in the weighting filter.
// @flags /O1 /Oi
#include "wmav_lib.h"

void float_clear(float *values, word count);
void float_copy(const float *from, float *to, word count);
int prediction_filter(float *to, const float *from, const float *filter, float *history, word count, word order);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);
void lpc_weight(float *out, const float *in, float weight, word order);
void lsf_interpolate(float *out, const float *from, const float *to, float weight, word order);
void lsf_to_lpc(const float *lsf, float *filter, int order);

// Runs the synthesis filter and the weighting filter. With `save` over an excitation: `out` is the weighted speech, and the
// ends of the three filters go to `history` (16 values each: synthesis, zeros, poles). Without `save` over silence: `out` is
// what the filters still give from earlier samples, and the histories stay as they are. In front of `out` there must be room
// for `order` values. Always 0.
// @retail 0x34e7b7
int weighting_apply(float *out, const float *filter, const float *synthesis, const float *excitation, short count, int save, float *history,
	float weight_in, float weight_out, short order)
{
	float work[k_most_order];
	float poles[k_most_order];
	float zeros[k_most_order];
	float *in_history = history + k_most_order;
	float *out_history = history + 2 * k_most_order;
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
		if (order <= k_most_order)
			float_copy(in_history, work, order);
		result = prediction_filter(out, out, zeros, work, count, order);
		if (result != 0)
			return result;
		synthesis_filter(out, out, poles, out_history, count, order, 1, 0);
	}
	return 0;
}

// Turns the weighted signal back into the excitation that would give it: runs all three filters in reverse, with empty
// histories. The first sample stays as it is. In front of `out` there must be room for `order` values. Always 0.
// @retail 0x34e8c4
int weighting_undo(float *out, const float *in, const float *filter, const float *synthesis, short count, float weight_in, float weight_out, short order)
{
	float weighted[k_most_order];
	float history[k_most_order];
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

// Gives the first `count` samples of the impulse response of the synthesis filter and the weighting filter together. In front
// of `out` there must be room for `order` values. Always 0.
// @retail 0x34e98a
int weighting_impulse_response(float *out, const float *filter, const float *synthesis, short count, float weight_in, float weight_out, short order)
{
	float weighted[k_most_order];
	float history[k_most_order];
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

// Makes the filters of each part and the residual of the frame, which is what the prediction leaves of the speech. The filters
// come from line spectral frequencies on a line between those of the last frame and of this one. The residual also covers 80 samples in front of the
// frame (residual_before) and 80 after it (at the end of plain_residual). Always k_wmav_ok.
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
	float history[k_most_order];
	float lsf[k_most_order];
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
	// 80 samples in front of the frame with the last filter, the frame part by part, and 80 samples after it with the next filter
	before = search->residual_before;
	float_copy(input - k_residual_margin, before, k_residual_margin);
	residual = before + k_residual_margin;
	float_copy(input, residual, (word)(count + k_residual_margin));
	if (order <= k_most_order)
		lsf_to_lpc(lsf_from, lsf, order);
	result = prediction_filter(before, before, lsf, history, k_residual_margin, order);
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
	return prediction_filter(at, at, next_filter, history, k_residual_margin, order);
}

// Makes the target of the search: runs the speech that it must meet (at k_work_speech) through the weighting filter to
// k_work_target. In both areas the samples stand after `order` other values. Always k_wmav_ok.
// @retail 0x34ec1f
HRESULT search_weight_target(s_wmav_search *search)
{
	float zeros_out[k_most_frame_samples];
	float weighted[k_most_order];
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
