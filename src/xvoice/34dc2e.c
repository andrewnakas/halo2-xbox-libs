// Speech codec "wmav": one hypothesis of the encoder. A frame is coded in the mode of the search state, part by part: adaptive code book,
// fixed code book, gains, their bits; the signal to noise ratio it reaches decides between the hypotheses.
// @flags /O1 /Oi
// @symbol _SpType_mul 0x3425b8
#include "wmav_lib.h"

double sqrt(double);
double log10(double);
#pragma intrinsic(sqrt, log10)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

double power(double value, double exponent);
void float_clear_WMSP(float *values, word count);
void float_copy_WMSP(const float *from, float *to, word count);
void float_sub(const float *a, const float *b, float *out, word count);
void float_add(const float *a, const float *b, float *out, word count);
void float_mul(const float *a, float factor, float *out, word count);
void SpType_mul(const float *a, float factor, float *out, word count);   // the same code, one address
void SpType_muladd(const float *a, float factor, const float *b, float *out, word count);
void function_3423b6(float *out, const float *in, const float *filter, short count);
float function_3425b3(const float *a, const float *b, short count);
void InsertBits(byte *packet, const short *values, word low, word high, short count);
int impulse_rzp(float *out, const float *filter, const float *synthesis, short count, float weight_in, float weight_out, word order);
int zero_input(float *out, const float *filter, const float *synthesis, const float *excitation, short count, int save, float *history,
	float weight_in, float weight_out, word order);
int weight2res(float *out, const float *in, const float *filter, const float *synthesis, short count, float weight_in, float weight_out,
	word order);
void prvExEBlockIntPitch(s_wmav_search *search);
HRESULT find_all_epochs(s_wmav_search *search, short *starts, short *counts, short *mode);
HRESULT acbglobalsearch(const float *target, const float *excitation, const float *filter, short again, word count, const float *limits, float *lag,
	short *code, float *out, word width);
void compute_acb(float *excitation, short count, const float *lags);
void get_acbgain(float energy, float cross, float *gain);
void fcb_s(word seed, short count, float *out, const float *target, float *gain, short frame);
void fcbsrch_Unvoiced_28b_FCB(const float *target, const float *filter, short count, float *out, float *gain, short *index);
void fcbsrch_Voiced_AW_FCB(float *plain, const float *signal, const float *target, const float *filter, short count, float *out, short *starts,
	short pitch, word window, short *counts, short frame, float *gain, float *windowed, float a14, float a15, int a16, int a17, short *a18,
	byte *packet, short mode);
int fcbsrch_V_MP(const float *target, const float *filter, word number, short count, float *out, float *gain, byte *packet, word bits);
void q_gain_Silent_8b_FCB(float *gain, short *index);
void q_gain_Unvoiced_28b_FCB(float *gain, short *index);
void q_gain_joint_fcb_acb(float energy, const float *pitch, const float *code, const float *target, const float *filter, short count,
	float *pitch_gain, float *gain, short *index, float *a10, float predicted, float *factor);

extern const float data_430a20[8];      // prediction of the gain

HRESULT prvExEBlockHypProcess(s_wmav_search *search)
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
	float lag, step, predicted, size, error, spare, cross;
	float *excitation, *out, *scaled;
	const float *weighted_target;
	const float *filter, *formant;
	short offset = 0, aw_mode = 0, last_code = 0;
	short index, code_index, joint_index, difference, pitch, unused;
	short samples, count, per_part, low, high, codes;
	word width;
	short i, k;
	HRESULT result;

	InsertBits(search->packet, &search->field_3fa4, 0, (1 << (byte)search->field_3fa6) - 1, 1);
	if (search->field_1468 == 0)
	{
		for (i = 0; i < search->field_1474; i++)
			search->field_143cs[i] = 0;
	}
	excitation = &search->excitation[search->field_c];
	samples = search->field_8;
	weighted_target = &search->field_2fe4[352 + search->order];
	per_part = 8 / search->field_1474;
	step = (search->max_lag - search->min_lag) * 0.0078125f;
	limits[0] = (float)search->min_lag;
	limits[1] = (float)(int)(50.0f * step);
	limits[2] = (float)(int)(88.0f * step);
	limits[3] = (float)(search->max_lag - 1);
	width = (word)step * 32;
	codes = (short)((float)((int)((limits[1] - limits[0]) * 4.0f) + (int)(limits[2] - limits[1]) * 2) + ((float)(int)(limits[3] - limits[2]) + 1.0f));
	low = -(width >> 1);
	high = (width >> 1) - 1;
	if (search->field_1468 == 1)
	{
		pitch = (short)search->pitch;
		InsertBits(search->packet, &pitch, (word)search->min_lag, (word)(search->max_lag - 1), 1);
		prvExEBlockIntPitch(search);
	}
	else
		lag = search->pitch;
	if (search->field_1458 == 2 || search->field_1458 == 3)
	{
		result = find_all_epochs(search, starts, counts, &aw_mode);
		if (result != 0)
			return result;
	}
	for (i = 0; i < search->field_1474; i++)
	{
		count = search->field_1978[i];
		formant = search->field_123c[i];
		filter = search->field_103c[i];
		out = &search->field_2fe4[192 + offset];
		if (count % 4 != 0)
			return WMAV_FAIL;
		if (search->field_1458s[i] == 1 || search->field_1458s[i] == 0)
			result = impulse_rzp(impulse, filter, filter, count, search->weight_in, search->weight_out, search->order);
		else
			result = impulse_rzp(impulse, filter, formant, count, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		result = zero_input(ringing, filter, formant, excitation, count, 0, search->field_3cc, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		float_sub(weighted_target + offset, ringing, goal, count);
		if (count <= 160)
			float_copy_WMSP(goal, target, count);
		switch (search->field_1468)
		{
		case 0:
			float_clear_WMSP(excitation, count);
			break;
		case 1:
			compute_acb(excitation, count, &search->field_2d3c[offset]);
			if (count <= 160)
				float_copy_WMSP(excitation, pitch_code, count);
			function_3423b6(filtered, pitch_code, impulse, count);
			energy = function_3425b3(filtered, filtered, count);
			cross = function_3425b3(target, filtered, count);
			get_acbgain(energy, cross, &pitch_gain);
			SpType_muladd(filtered, -pitch_gain, target, target, count);
			break;
		case 2:
			float_copy_WMSP(excitation - 416, old_excitation, 416);
			float_copy_WMSP(&search->field_dbc[offset], old_excitation + 416, count);
			result = acbglobalsearch(goal, old_excitation, impulse, 1, count, limits, &lag, &code_index, pitch_code, width);
			if (result != 0)
				return result;
			search->field_143cs[i] = (word)lag;
			function_3423b6(filtered, pitch_code, impulse, count);
			energy = function_3425b3(filtered, filtered, count);
			cross = function_3425b3(target, filtered, count);
			get_acbgain(energy, cross, &pitch_gain);
			SpType_muladd(filtered, -pitch_gain, target, target, count);
			if (i == 0)
				InsertBits(search->packet, &code_index, 0, codes - 1, 1);
			else
			{
				difference = code_index - last_code;
				InsertBits(search->packet, &difference, low, high, 1);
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
			result = weight2res(plain, target, filter, formant, count, search->weight_in, search->weight_out, search->order);
			if (result != 0)
				return result;
		}
		switch (search->field_1458s[i])
		{
		case 0:
			fcb_s(search->seed, count, code, &search->field_15b8[offset], &gain, i);
			break;
		case 1:
			fcbsrch_Unvoiced_28b_FCB(target, impulse, count, code, &gain, indices);
			InsertBits(search->packet, indices, 0, 255, 1);
			break;
		case 2:
			float_clear_WMSP(windowed, 160);
			fcbsrch_Voiced_AW_FCB(windowed, plain, target, impulse, count, &search->field_2fe4[688 + offset], starts, search->field_144c[i],
				search->field_1994, counts, i, &gain, windowed, 0.0f, 0.0f, 1, 1, &unused, search->packet, aw_mode);
			break;
		case 3:
			break;
		case 4:
		case 5:
		case 6:
			result = fcbsrch_V_MP(target, impulse, search->field_2d28[i], count, &search->field_2fe4[688 + offset], &gain, search->packet,
				search->field_2d38);
			if (result != 0)
				return result;
			break;
		default:
			return WMAV_FAIL;
		}
		switch (search->field_1458s[i])
		{
		case 0:
			q_gain_Silent_8b_FCB(&gain, &index);
			InsertBits(search->packet, &index, 0, 255, 1);
			break;
		case 1:
			q_gain_Unvoiced_28b_FCB(&gain, &index);
			InsertBits(search->packet, &index, 0, 63, 1);
			break;
		case 3:
			InsertBits(search->packet, &joint_index, 0, 511, 1);
			break;
		case 2:
		case 4:
		case 5:
		case 6:
			size = count;
			predicted = 173.520004272f / (float)sqrt(MAX(function_3425b3(&search->field_2fe4[688 + offset], &search->field_2fe4[688 + offset], count) / (float)count, 1.0f));
			for (k = 0; k < 8; k++)
				predicted = (float)(power(search->field_494[k], data_430a20[k]) * predicted);
			q_gain_joint_fcb_acb(energy, filtered, impulse, goal, &search->field_2fe4[688 + offset], count, &pitch_gain, &gain, &joint_index, &spare,
				predicted, &factor);
			InsertBits(search->packet, &joint_index, 0, 127, 1);
			break;
		default:
			return WMAV_FAIL;
		}
		for (k = 7; k >= per_part; k--)
			search->field_494[k] = search->field_494[k - per_part];
		for (k = 0; k < per_part; k++)
			search->field_494[k] = MIN(MAX(factor, 0.05f), 5.0f);
		scaled = &search->field_2fe4[688 + offset];
		switch (search->field_1458s[i])
		{
		case 0:
		case 1:
			float_mul(code, gain, scaled, count);
			float_copy_WMSP(&search->field_2fe4[688 + offset], out, count);
			break;
		case 2:
		case 4:
		case 5:
		case 6:
			SpType_mul(&search->field_2fe4[688 + offset], gain, scaled, count);
			float_copy_WMSP(&search->field_2fe4[688 + offset], out, count);
			break;
		default:
			return WMAV_FAIL;
		}
		float_clear_WMSP(&search->field_2fe4[848 + offset], count);
		if (search->field_1468 == 0)
		{
			float_copy_WMSP(out, excitation, count);
			float_clear_WMSP(&search->field_2fe4[528 + offset], count);
		}
		else
		{
			for (k = 0; k < count; k++)
				excitation[k] = pitch_gain * pitch_code[k];
			float_copy_WMSP(excitation, &search->field_2fe4[528 + offset], count);
			float_add(excitation, out, excitation, count);
		}
		search->field_2fe4[184 + i] = gain;
		search->field_2fe4[176 + i] = pitch_gain;
		if (search->field_1454 != 0)
		{
			function_3423b6(synthesis, excitation, impulse, count);
			for (k = 0; k < count; k++)
			{
				size = goal[k];
				error = size - synthesis[k];
				noise += error * error;
				signal += size * size;
			}
		}
		result = zero_input(ringing, filter, formant, excitation, count, 1, search->field_3cc, search->weight_in, search->weight_out, search->order);
		if (result != 0)
			return result;
		offset += count;
		excitation += count;
	}
	search->field_198c = (float)(log10(signal / noise) * 10.0);
	excitation = search->excitation;
	float_copy_WMSP(excitation + samples, excitation, (word)search->field_c);
	return WMAV_OK;
}
