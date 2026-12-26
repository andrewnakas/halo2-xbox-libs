// Speech codec "wmav": perceptual weighting. Zero-input response, impulse response, from the weighted target back to the
// residual, the filters of every part of a frame, and the weighted target itself.
// @flags /O1 /Oi
#include "wmav_lib.h"

void float_clear_WMSP(float *values, word count);
void float_copy_WMSP(const float *from, float *to, word count);
int prvLibFirFilter(float *out, const float *in, const float *filter, float *history, word count, word order);
void prvLibIirFilter(float *out, const float *in, const float *filter, float *history, short count, short order, short load, short save);
void prvLibLPWeight(float *out, const float *in, float weight, word order);
void prvLibInterpolLSPs(float *out, const float *from, const float *to, float weight, word order);
void dspLSPtoLPC_WMSP(const float *lsp, float *filter, int order);

int zero_input(float *out, const float *filter, const float *synthesis, const float *excitation, short count, int save, float *history,
	float weight_in, float weight_out, short order)
{
	float work[16];
	float poles[16];
	float zeros[16];
	float *in_history = history + 16;
	float *out_history = history + 32;
	int result;

	prvLibLPWeight(zeros, filter, weight_in, order);
	prvLibLPWeight(poles, filter, weight_out, order);
	if (save)
	{
		prvLibIirFilter(out, excitation, synthesis, history, count, order, 1, 1);
		result = prvLibFirFilter(out, out, zeros, in_history, count, order);
		if (result != 0)
			return result;
		prvLibIirFilter(out, out, poles, out_history, count, order, 1, 1);
	}
	else
	{
		float_clear_WMSP(out, count);
		prvLibIirFilter(out, out, synthesis, history, count, order, 1, 0);
		if (order <= 16)
			float_copy_WMSP(in_history, work, order);
		result = prvLibFirFilter(out, out, zeros, work, count, order);
		if (result != 0)
			return result;
		prvLibIirFilter(out, out, poles, out_history, count, order, 1, 0);
	}
	return 0;
}

int weight2res(float *out, const float *in, const float *filter, const float *synthesis, short count, float weight_in, float weight_out, short order)
{
	float weighted[16];
	float history[16];
	float first;
	int result;

	float_clear_WMSP(history, order);
	result = prvLibFirFilter(out, in, synthesis, history, count, order);
	if (result != 0)
		return result;
	out[0] = in[0];
	prvLibLPWeight(weighted, filter, weight_in, order);
	float_clear_WMSP(history, order);
	first = out[0];
	prvLibIirFilter(out, out, weighted, history, count, order, 1, 0);
	out[0] = first;
	prvLibLPWeight(weighted, filter, weight_out, order);
	first = out[0];
	result = prvLibFirFilter(out, out, weighted, history, count, order);
	if (result != 0)
		return result;
	out[0] = first;
	return 0;
}

int impulse_rzp(float *out, const float *filter, const float *synthesis, short count, float weight_in, float weight_out, short order)
{
	float weighted[16];
	float history[16];
	int result;

	float_clear_WMSP(out - order, (word)(count + order));
	out[0] = 1.0f;
	prvLibIirFilter(out, out, synthesis, history, count, order, 0, 0);
	prvLibLPWeight(weighted, filter, weight_in, order);
	float_clear_WMSP(history, order);
	result = prvLibFirFilter(out, out, weighted, history, count, order);
	if (result != 0)
		return result;
	prvLibLPWeight(weighted, filter, weight_out, order);
	float_clear_WMSP(out - order, order);
	prvLibIirFilter(out, out, weighted, history, count, order, 0, 0);
	return 0;
}

HRESULT prvExEBlockGenResIntLsp(s_wmav_search *search)
{
	const float *lsp_to = search->field_3c8;
	const float *lsp_from = search->field_3c0;
	const float *quantized_to = search->field_3c4;
	const float *quantized_from = search->field_3bc;
	const float *input = search->input;
	const float *next = search->field_28;
	word order = search->order;
	word parts = search->field_1474;
	word count = search->field_8;
	float history[16];
	float lsp[16];
	float *start, *residual;
	float weight;
	word i, k;
	word *size;
	float *at;
	HRESULT result;

	float_clear_WMSP(history, order);
	for (i = 0; i < parts; i++)
	{
		weight = (float)(2 * i + 1) / (float)(2 * parts);
		prvLibInterpolLSPs(lsp, lsp_from, lsp_to, weight, order);
		dspLSPtoLPC_WMSP(lsp, search->field_103c[i], order);
		prvLibInterpolLSPs(lsp, quantized_from, quantized_to, weight, order);
		dspLSPtoLPC_WMSP(lsp, search->field_123c[i], order);
	}
	start = search->field_1478;
	float_copy_WMSP(input - 80, start, 80);
	residual = start + 80;
	float_copy_WMSP(input, residual, (word)(count + 80));
	if (order <= 16)
		dspLSPtoLPC_WMSP(lsp_from, lsp, order);
	result = prvLibFirFilter(start, start, lsp, history, 80, order);
	if (result != 0)
		return result;
	at = residual;
	for (i = 0; i < parts; i++)
	{
		result = prvLibFirFilter(at, at, search->field_103c[i], history, search->field_1978[i], order);
		if (result != 0)
			return result;
		at += search->field_1978[i];
	}
	return prvLibFirFilter(at, at, next, history, 80, order);
}

HRESULT prvExEBlockGenWeightedTarget(s_wmav_search *search)
{
	float work[160];
	float weighted[16];
	float *in = &search->field_2fe4[search->order];
	float *out = &search->field_2fe4[352 + search->order];
	float *filter;
	HRESULT result;
	short offset = 0;
	short i;

	for (i = 0; i < search->field_1474; i++)
	{
		filter = search->field_103c[i];
		prvLibLPWeight(weighted, filter, search->weight_in, search->order);
		result = prvLibFirFilter(work, in + offset, weighted, search->field_328, search->field_1978[i], search->order);
		if (result != 0)
			return result;
		prvLibLPWeight(weighted, filter, search->weight_out, search->order);
		prvLibIirFilter(out + offset, work, weighted, search->field_368, search->field_1978[i], search->order, 1, 1);
		offset += search->field_1978[i];
	}
	return WMAV_OK;
}
