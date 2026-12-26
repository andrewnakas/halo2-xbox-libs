// Speech codec "wmav": line spectral frequencies (interpolation, ordering, back to a filter), the adaptive code book, the high-pass
// filter of the input, linear prediction and class of every part of a superframe, and smoothing of class and pitch.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
double fabs(double);
#pragma intrinsic(memcpy, fabs)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

double absv(double value);
double cosine(double value);
void prvInitSmoothEnergy(s_wmav_pcp *pcp, const float *samples, int parts);
void prvComputePCParameter(s_wmav_pcp *pcp, const float *samples, s_wmav_sub_pcp *sub);
void dspSmoothEnergy(s_wmav_pcp *pcp, float energy);
void dspClassifier(s_wmav_pcp *pcp, s_wmav_sub_pcp *sub);
void dspMinCostIndex(const float *cost, int count, int *best, int *second);
int dspTrackPitch(float pitch, s_wmav_sub_pcp *sub);
float dspMultiCheck(float a, float b);
void dspAutocorrelation(const float *samples, float *correlation, int count, dword window_size, const float *lag_window, const float *window);
float dspDurbin(const float *correlation, float *filter, float *reflection, float *work, int order);
int dspLPCtoLSP(const float *filter, float *lsp, float *work, int order);
void prvLatticeHighPassFilter(const short *in, float *out, float *state, int count, dword samples_per_second);
HRESULT prvLSPQuantization(short samples_per_second, word order, word *widths, word *indices, word frames, float **field_5810, float **field_5814,
	float **field_5804, float **field_5808, float *previous);

extern const float data_430a40[8][17];  // interpolation filters, an eighth of a sample apart
extern const float data_42d5b8[4][16];  // line spectral frequencies to start from

void prvLibInterpolLSPs(float *out, const float *from, const float *to, float weight, word order)
{
	short i;

	for (i = 0; i < order; i++)
		out[i] = (float)(1.0 - weight) * from[i] + weight * to[i];
}

static void function_3431d5(const float *x, float *f, int count)
{
	short i, j;
	float b;

	b = -(2.0f * x[0]);
	f[0] = b;
	b = -(2.0f * x[1]);
	f[1] = b * f[0] + 2.0f;
	f[0] -= 2.0f * x[1];
	for (i = 2; i < count; i++)
	{
		b = -(2.0f * x[i]);
		f[i] = 2.0f * f[i - 2] + b * f[i - 1];
		for (j = i - 1; j > 1; j--)
			f[j] = (b * f[j - 1] + f[j]) + f[j - 2];
		f[1] = b * f[0] + f[1] + 1.0f;
		f[0] -= 2.0f * x[i];
	}
}

void openACBFilter(float *out, const float *excitation, float lag)
{
	short whole = (short)(lag + 0.5f);
	short part = (short)((whole - lag) * 8.0f + 4.5f);
	const float *from;
	const float *filter;
	short i;

	whole -= part / 8;
	part %= 8;
	excitation += -8 - whole;
	*out = 0.0f;
	for (i = 0; i < 17; i++)
		*out += data_430a40[part][16 - i] * excitation[16 - i];
}

void prvStabilizeLSP_WMSP(float *lsp, dword samples_per_second, word count)
{
	float work[16];
	float rate = (float)samples_per_second;
	float distance = (float)(0.00625f * rate);
	float low = (float)((float)rate * 0.00075f);
	float high = (rate) * 0.499249995f;
	float value;
	short i, j;
	word order = MIN(MAX(count, 1), 16);

	for (i = 0; i < order; i++)
		work[i] = rate * lsp[i];
	work[0] = MAX(work[0], low);
	for (i = 0; i < order - 1; i++)
		work[i + 1] = MAX(work[i + 1], work[i] + distance);
	work[order - 1] = MIN(work[order - 1], high);
	for (i = 0; i < order; i++)
		lsp[i] = 1.0f / rate * work[i];
	for (i = 1; i < order; i++)
	{
		if (lsp[i] < lsp[i - 1])
		{
			for (i = 1; i < order; i++)
			{
				value = lsp[i];
				for (j = i - 1; j >= 0 && value < lsp[j]; j--)
					lsp[j + 1] = lsp[j];
				lsp[j + 1] = value;
			}
			break;
		}
	}
}

void dspLSPtoLPC_WMSP(const float *lsp, float *filter, int order)
{
	float even[8], odd[8], sum[8], difference[8];
	int half;
	int i;

	if (order % 2 == 0)
	{
		half = order / 2;
		for (i = 0; i < half; i++)
		{
			even[i] = (float)cosine(lsp[2 * i] * 6.283185482f);
			odd[i] = (float)cosine(lsp[2 * i + 1] * 6.283185482f);
		}
		function_3431d5(even, sum, half);
		function_3431d5(odd, difference, half);
		even[0] = sum[0] + 1.0f;
		odd[0] = difference[0] - 1.0f;
		for (i = 1; i < half; i++)
		{
			even[i] = sum[i - 1] + sum[i];
			odd[i] = difference[i] - difference[i - 1];
		}
		for (i = 0; i < half; i++)
		{
			filter[i] = (odd[i] + even[i]) * 0.5f;
			filter[order - 1 - i] = (even[i] - odd[i]) * 0.5f;
		}
	}
}

void compute_acb(float *excitation, short count, const float *lags)
{
	short i;

	for (i = 0; i < count; i++)
		openACBFilter(excitation + i, excitation + i, lags[i]);
}

void prvHighPassFilter(s_wmav_encoder *encoder)
{
	int count = encoder->field_10 * encoder->field_12 * encoder->field_e;

	if (encoder->field_24 == 3)
		prvLatticeHighPassFilter(encoder->field_474c, encoder->field_4760, encoder->field_4764, count + encoder->field_1c,
			encoder->samples_per_second);
	else
		prvLatticeHighPassFilter(encoder->field_474c + encoder->field_1c, encoder->field_4760 + encoder->field_1c, encoder->field_4764, count,
			encoder->samples_per_second);
}

void prvLPCAnalysis(s_wmav_encoder *encoder, int superframe)
{
	int frame, i;

	for (frame = 0; frame < encoder->field_10; frame++)
	{
		if (encoder->field_14 == 2)
		{
			for (i = 0; i < encoder->field_4788; i++)
			{
				encoder->field_5804[frame][i] = encoder->sub_pcp[(superframe * encoder->field_10 + frame) * 2 + 1].field_78[i];
				encoder->field_5810[frame][i] = encoder->sub_pcp[(superframe * encoder->field_10 + frame) * 2 + 1].field_b8[i];
				encoder->field_580c[frame][i] = encoder->sub_pcp[(superframe * encoder->field_10 + frame) * 2 + 1].field_f8[i];
			}
		}
		else
		{
			for (i = 0; i < encoder->field_4788; i++)
			{
				encoder->field_5804[frame][i] = encoder->sub_pcp[superframe * encoder->field_10 + frame].field_78[i];
				encoder->field_5810[frame][i] = encoder->sub_pcp[superframe * encoder->field_10 + frame].field_b8[i];
				encoder->field_580c[frame][i] = encoder->sub_pcp[superframe * encoder->field_10 + frame].field_f8[i];
			}
		}
	}
}

HRESULT prvSuperframeLSPQuantization(s_wmav_encoder *encoder)
{
	word kind, order;

	switch (encoder->samples_per_second)
	{
	case 8000:
		kind = 0;
		order = 10;
		break;
	case 11025:
		kind = 1;
		order = 10;
		break;
	case 16000:
		kind = 0;
		order = 16;
		break;
	case 22050:
		kind = 1;
		order = 16;
		break;
	default:
		return WMAV_BAD_FORMAT;
	}
	if (kind != encoder->field_57da || kind != encoder->field_57d8 || order != encoder->order)
		return WMAV_FAIL;
	return prvLSPQuantization((short)encoder->samples_per_second, encoder->order, encoder->field_57f0, encoder->field_57dc, encoder->field_10,
		encoder->field_5810, encoder->field_5814, encoder->field_5804, encoder->field_5808, encoder->field_5898);
}

HRESULT prvInitializePrevLSFInt(s_wmav_encoder *encoder)
{
	word kind, order;
	int row;

	switch (encoder->samples_per_second)
	{
	case 8000:
		kind = 0;
		order = 10;
		row = 0;
		break;
	case 11025:
		kind = 1;
		order = 10;
		row = 1;
		break;
	case 16000:
		kind = 0;
		order = 16;
		row = 2;
		break;
	case 22050:
		kind = 1;
		order = 16;
		row = 3;
		break;
	default:
		return WMAV_BAD_FORMAT;
	}
	if (kind != encoder->field_57da || kind != encoder->field_57d8 || order != encoder->order)
		return WMAV_FAIL;
	memcpy(encoder->field_5898, data_42d5b8[row], encoder->order * sizeof(float));
	return WMAV_OK;
}

void prvCheckConditionForUnvoiced(s_wmav_encoder *encoder, int superframe, int frame)
{
	const s_wmav_sub_pcp *sub;
	float level, left, energy, crossings, value;
	int i;

	if (encoder->samples_per_second == 16000 && encoder->field_5970[frame] > 1)
	{
		int part = superframe * encoder->field_10 + frame;

		sub = &encoder->sub_pcp[part];
		level = (sub->energy - encoder->pcp.noise_level) / (encoder->pcp.speech_level - encoder->pcp.noise_level);
		left = 1.0f;
		for (i = 0; i < encoder->field_4788; i++)
		{
			value = encoder->field_580c[frame][i];
			left = (float)(left * (1.0f - value * value));
		}
		if (left > 0.2f && (level < 0.2f || encoder->sub_pcp[part].correlation < 0.9f))
			encoder->field_5970[frame] = 1;
	}
	if (encoder->samples_per_second == 8000 && (encoder->bytes_per_second == 500 || encoder->bytes_per_second == 625) && encoder->field_5970[frame] > 1)
	{
		int part = (superframe * encoder->field_10 + frame) * encoder->field_14;

		energy = MAX(encoder->sub_pcp[part].energy, encoder->sub_pcp[part + 1].energy);
		level = (energy - encoder->pcp.noise_level) / (encoder->pcp.speech_level - encoder->pcp.noise_level);
		if (level < 0.5f)
		{
			left = 1.0f;
			for (i = 0; i < encoder->field_4788; i++)
			{
				value = encoder->field_580c[frame][i];
				left = (float)(left * (1.0f - value * value));
			}
			crossings = MIN(encoder->sub_pcp[part].zero_crossings, encoder->sub_pcp[part + 1].zero_crossings);
			value = MAX(encoder->sub_pcp[part].field_58, encoder->sub_pcp[part + 1].field_58);
			if ((left > 0.6f || crossings > 0.5f) && value < 1.4f)
				encoder->field_5970[frame] = 1;
		}
	}
}

int prvPitchClassParameters(s_wmav_encoder *encoder)
{
	int part = encoder->field_e / encoder->field_14;
	float correlation[20];
	int quarter, i, k, first, result;
	float value;

	if (encoder->field_14 == 1)
		quarter = part / 4;
	else
		quarter = 0;
	if (encoder->field_24 == 3)
	{
		prvInitSmoothEnergy(&encoder->pcp, encoder->field_4760, encoder->sub_pcp_count);
		i = 0;
		dspAutocorrelation(encoder->field_4760 + (part / 2 - encoder->window_size / 2 + quarter), correlation, encoder->field_4788 + 1,
			encoder->window_size, encoder->lag_window, encoder->window);
		dspDurbin(correlation, encoder->sub_pcp[i].field_78, encoder->sub_pcp[i].field_f8, encoder->field_5818, encoder->field_4788);
		encoder->sub_pcp[i].field_74 = 1.0f;
		for (k = 0; k < encoder->field_4788; k++)
		{
			encoder->sub_pcp[i].field_74 *= 1.0f - encoder->sub_pcp[i].field_f8[k] * encoder->sub_pcp[i].field_f8[k];
		}
		result = dspLPCtoLSP(encoder->sub_pcp[i].field_78, encoder->sub_pcp[i].field_b8, encoder->field_5858, encoder->order);
		if (result)
			return result;
		prvComputePCParameter(&encoder->pcp, encoder->field_4760, &encoder->sub_pcp[i]);
		dspSmoothEnergy(&encoder->pcp, encoder->sub_pcp[i].field_50);
		dspClassifier(&encoder->pcp, &encoder->sub_pcp[i]);
		if (encoder->field_20 == 2)
		{
			for (i = encoder->sub_pcp_count / -2; i < 0; i++)
			{
				encoder->field_596c[i] = 0;
				encoder->field_5988[i] = -50.0f;
			}
			encoder->field_596c[0] = (byte)encoder->sub_pcp[0].type;
			encoder->field_5988[0] = encoder->sub_pcp[0].energy;
		}
		for (i = 1; i < encoder->sub_pcp_count - 3; i++)
		{
			dspAutocorrelation(encoder->field_4760 + (part / 2 - encoder->window_size / 2 + i * part + quarter), correlation, encoder->field_4788 + 1,
				encoder->window_size, encoder->lag_window, encoder->window);
			dspDurbin(correlation, encoder->sub_pcp[i].field_78, encoder->sub_pcp[i].field_f8, encoder->field_5818, encoder->field_4788);
			encoder->sub_pcp[i].field_74 = 1.0f;
			for (k = 0; k < encoder->field_4788; k++)
			{
				encoder->sub_pcp[i].field_74 *= 1.0f - encoder->sub_pcp[i].field_f8[k] * encoder->sub_pcp[i].field_f8[k];
			}
			result = dspLPCtoLSP(encoder->sub_pcp[i].field_78, encoder->sub_pcp[i].field_b8, encoder->field_5858, encoder->order);
			if (result)
				return result;
		}
		for (i = 1; i < encoder->sub_pcp_count; i++)
		{
			prvComputePCParameter(&encoder->pcp, encoder->field_4760 + i * part, &encoder->sub_pcp[i]);
			dspSmoothEnergy(&encoder->pcp, encoder->sub_pcp[i].field_50);
			dspClassifier(&encoder->pcp, &encoder->sub_pcp[i]);
			if (encoder->field_20 == 2)
			{
				encoder->field_596c[i] = (byte)encoder->sub_pcp[i].type;
				encoder->field_5988[i] = encoder->sub_pcp[i].energy;
			}
		}
	}
	else
	{
		int frames = encoder->field_12 * encoder->field_10;

		first = encoder->sub_pcp_count - encoder->field_14 * frames;
		if (encoder->field_20 == 2)
		{
			for (i = encoder->sub_pcp_count / -2; i < encoder->sub_pcp_count - encoder->field_14 * frames; i++)
			{
				encoder->field_596c[i] = encoder->field_596c[encoder->field_14 * frames + i];
				encoder->field_5988[i] = encoder->field_5988[encoder->field_14 * frames + i];
			}
		}
		for (i = first - 3; i < encoder->sub_pcp_count - 3; i++)
		{
			dspAutocorrelation(encoder->field_4760 + (part / 2 - encoder->window_size / 2 + i * part + quarter), correlation, encoder->field_4788 + 1,
				encoder->window_size, encoder->lag_window, encoder->window);
			dspDurbin(correlation, encoder->sub_pcp[i].field_78, encoder->sub_pcp[i].field_f8, encoder->field_5818, encoder->field_4788);
			encoder->sub_pcp[i].field_74 = 1.0f;
			for (k = 0; k < encoder->field_4788; k++)
			{
				encoder->sub_pcp[i].field_74 *= 1.0f - encoder->sub_pcp[i].field_f8[k] * encoder->sub_pcp[i].field_f8[k];
			}
			result = dspLPCtoLSP(encoder->sub_pcp[i].field_78, encoder->sub_pcp[i].field_b8, encoder->field_5858, encoder->order);
			if (result)
				return result;
		}
		for (i = first; i < encoder->sub_pcp_count; i++)
		{
			prvComputePCParameter(&encoder->pcp, encoder->field_4760 + i * part, &encoder->sub_pcp[i]);
			dspSmoothEnergy(&encoder->pcp, encoder->sub_pcp[i].field_50);
			dspClassifier(&encoder->pcp, &encoder->sub_pcp[i]);
			if (encoder->field_20 == 2)
			{
				encoder->field_596c[i] = (byte)encoder->sub_pcp[i].type;
				encoder->field_5988[i] = encoder->sub_pcp[i].energy;
			}
		}
	}
	return 0;
}

#define IS_VOICED(type) ((type) == 2 || (type) == 3)

void dspClassSmooth(s_wmav_encoder *encoder, s_wmav_sub_pcp *sub)
{
	float step, large_step;
	float energy, last_energy, next_energy, third_energy;
	int silence, voiced;
	int type, last_type, next_type;
	int count, i;

	if (encoder->pcp.speech_level - encoder->pcp.noise_level > 30.0f)
	{
		step = 8.0f;
		large_step = 12.0f;
	}
	else
	{
		step = 5.0f;
		large_step = 10.0f;
	}
	silence = encoder->field_5980;
	energy = sub[0].energy;
	type = sub[0].type;
	last_type = encoder->field_5978;
	last_energy = encoder->field_598c;
	next_type = sub[1].type;
	next_energy = sub[1].energy;
	third_energy = sub[2].energy;
	if (last_type == 2)
		voiced = encoder->field_597c + 1;
	else
		voiced = 0;
	if (voiced > 500)
		voiced = 500;
	if (silence > 20 && type != 0)
	{
		count = 0;
		for (i = 1; i <= 5; i++)
		{
			if (sub[i].type == 0)
				count++;
		}
		if (count >= 4 && energy < encoder->pcp.noise_level * 0.6f + encoder->pcp.speech_level * 0.4f)
			type = 0;
	}
	if (IS_VOICED(last_type) && type == 0)
		type = 1;
	if (last_type == 2 && next_type == 2 && type == 1)
		type = 2;
	if (voiced <= 1 && (IS_VOICED(next_type) || IS_VOICED(sub[2].type)))
	{
		if ((energy - last_energy > 0.0f && next_energy - energy > 0.0f && third_energy - next_energy > 0.0f &&
			(next_energy - last_energy > step || third_energy - energy > step)) || energy - last_energy > step ||
			next_energy - energy > large_step)
			type = 3;
	}
	if (IS_VOICED(last_type) && !(IS_VOICED(next_type) && IS_VOICED(sub[2].type)))
	{
		if (energy - last_energy < 0.0f && next_energy - energy < 0.0f && third_energy - next_energy < 0.0f &&
			(next_energy - last_energy < -step || third_energy - energy < -step))
			type = 3;
	}
	if ((last_type == 0 || last_type == 1) && (next_type == 0 || next_type == 1) && type == 2)
		type = 3;
	sub[0].type = type;
	if (type == 0)
		silence++;
	else
		silence = 0;
	if (silence > 500)
		silence = 500;
	encoder->field_597c = voiced;
	encoder->field_5980 = silence;
}

void dspPitchSmooth(s_wmav_encoder *encoder, s_wmav_sub_pcp *sub)
{
	float last_pitch = encoder->field_5940;
	float last_energy = encoder->field_598c;
	float energy = sub[0].energy;
	int next_type = sub[1].type;
	float next_energy = sub[1].energy;
	int last_type = encoder->field_5978;
	int voiced = encoder->field_5984;
	int third_type = sub[2].type;
	float third_energy = sub[2].energy;
	int best, second;
	int last_best, last_second;
	int next_best, next_second;
	int trend;
	float pitch, value, other_pitch, other_value;
	float result, result_value, larger, offset, factor, best_value;
	int i, k;

	if (IS_VOICED(last_type))
	{
		voiced++;
		if (voiced > 500)
			voiced = 500;
	}
	else
		voiced = 0;
	for (i = 0; i < 5; i++)
		sub[0].costs[i] = (1.0f - sub[0].candidate_values[i]) * 100.0f;
	dspMinCostIndex(sub[0].costs, 5, &best, &second);
	last_best = last_second = -1;
	if (IS_VOICED(last_type))
	{
		for (i = 0; i < 5; i++)
		{
			sub[0].costs[i] = (1.0f - sub[0].candidate_values[i]) * 100.0f;
			sub[0].costs[i] += (float)absv(last_pitch - sub[0].candidates[i]);
		}
		dspMinCostIndex(sub[0].costs, 5, &last_best, &last_second);
	}
	next_best = next_second = -1;
	if (IS_VOICED(next_type))
	{
		if (IS_VOICED(third_type))
		{
			for (i = 0; i < 5; i++)
			{
				k = dspTrackPitch(sub[1].candidates[i], &sub[2]);
				sub[1].costs[i] = (1.0f - sub[1].candidate_values[i]) * 100.0f;
				sub[1].costs[i] += (float)absv(sub[1].candidates[i] - sub[2].candidates[k]);
				sub[1].costs[i] += (1.0f - sub[2].candidate_values[k]) * 100.0f;
			}
		}
		else
		{
			for (i = 0; i < 5; i++)
				sub[1].costs[i] = (1.0f - sub[1].candidate_values[i]) * 100.0f;
		}
		for (i = 0; i < 5; i++)
		{
			k = dspTrackPitch(sub[0].candidates[i], &sub[1]);
			sub[0].costs[i] = (1.0f - sub[0].candidate_values[i]) * 100.0f;
			sub[0].costs[i] += (float)absv(sub[0].candidates[i] - sub[1].candidates[k]);
			sub[0].costs[i] += sub[1].costs[k];
		}
		dspMinCostIndex(sub[0].costs, 5, &next_best, &next_second);
	}
	trend = 0;
	if (voiced == 0 || voiced == 1 || (energy - last_energy > 0.0f && next_energy - energy > 0.0f && third_energy - next_energy > 0.0f &&
		(next_energy - last_energy > 8.0f || third_energy - energy > 8.0f)) || next_energy - energy > 12.0f || third_energy - next_energy > 12.0f)
		trend = 1;
	else if (!IS_VOICED(next_type) || !IS_VOICED(third_type) || (energy - last_energy < 0.0f && next_energy - energy < 0.0f &&
		third_energy - next_energy < 0.0f && (next_energy - last_energy < -8.0f || third_energy - energy < -8.0f)))
		trend = 2;
	pitch = sub[0].candidates[best];
	value = sub[0].candidate_values[best];
	other_pitch = sub[0].candidates[second];
	other_value = sub[0].candidate_values[second];
	if (trend == 1)
	{
		if (next_best < 0)
		{
			pitch = sub[0].candidates[best];
			value = sub[0].candidate_values[best];
			if (last_best < 0)
			{
				other_pitch = sub[0].candidates[second];
				other_value = sub[0].candidate_values[second];
			}
			else
			{
				other_pitch = sub[0].candidates[last_best];
				other_value = sub[0].candidate_values[last_best];
				goto done;
			}
		}
		else
		{
			pitch = sub[0].candidates[next_best];
			value = sub[0].candidate_values[next_best];
			if (best != next_best)
			{
				other_pitch = sub[0].candidates[best];
				other_value = sub[0].candidate_values[best];
			}
			else if (last_best >= 0)
			{
				other_pitch = sub[0].candidates[last_best];
				other_value = sub[0].candidate_values[last_best];
			}
			else
			{
				other_pitch = sub[0].candidates[next_second];
				other_value = sub[0].candidate_values[next_second];
				if (sub[0].candidate_values[next_best] - sub[0].candidate_values[next_second] > 0.35f)
				{
					if (sub[0].candidate_values[next_best] - sub[0].candidate_values[second] < 0.35f)
					{
						other_pitch = sub[0].candidates[second];
						other_value = sub[0].candidate_values[second];
					}
					else
					{
						other_pitch = pitch;
						other_value = value;
						goto done;
					}
				}
			}
		}
	}
	else if (trend == 2)
	{
		if (last_best < 0)
		{
			pitch = sub[0].candidates[best];
			value = sub[0].candidate_values[best];
			if (next_best < 0)
			{
				other_pitch = sub[0].candidates[second];
				other_value = sub[0].candidate_values[second];
			}
			else
			{
				other_pitch = sub[0].candidates[next_best];
				other_value = sub[0].candidate_values[next_best];
			}
		}
		else
		{
			pitch = sub[0].candidates[last_best];
			value = sub[0].candidate_values[last_best];
			if (best != last_best)
			{
				other_pitch = sub[0].candidates[best];
				other_value = sub[0].candidate_values[best];
			}
			else if (next_best >= 0)
			{
				other_pitch = sub[0].candidates[next_best];
				other_value = sub[0].candidate_values[next_best];
			}
			else
			{
				other_pitch = sub[0].candidates[last_second];
				other_value = sub[0].candidate_values[last_second];
				if (sub[0].candidate_values[last_best] - sub[0].candidate_values[last_second] > 0.35)
				{
					if (sub[0].candidate_values[last_best] - sub[0].candidate_values[second] < 0.35)
					{
						other_pitch = sub[0].candidates[second];
						other_value = sub[0].candidate_values[second];
					}
					else
					{
						other_pitch = pitch;
						other_value = value;
						goto done;
					}
				}
			}
		}
	}
	else if (voiced > 0)
	{
		if (next_best == last_best)
		{
			pitch = sub[0].candidates[last_best];
			value = sub[0].candidate_values[last_best];
			if (best != last_best)
			{
				other_pitch = sub[0].candidates[best];
				other_value = sub[0].candidate_values[best];
			}
			else
			{
				other_pitch = pitch;
				other_value = value;
			}
		}
		else if (last_best == best)
		{
			pitch = sub[0].candidates[last_best];
			value = sub[0].candidate_values[last_best];
			if (next_best >= 0)
			{
				other_pitch = sub[0].candidates[next_best];
				other_value = sub[0].candidate_values[next_best];
				if (sub[0].candidate_values[last_best] - sub[0].candidate_values[next_best] > 0.35 &&
					sub[0].candidate_values[last_best] - sub[0].candidate_values[last_second] < 0.35)
				{
					other_pitch = sub[0].candidates[last_second];
					other_value = sub[0].candidate_values[last_second];
				}
			}
			else if (sub[0].candidate_values[last_second] > sub[0].candidate_values[second])
			{
				other_pitch = sub[0].candidates[last_second];
				other_value = sub[0].candidate_values[last_second];
			}
			else
			{
				other_pitch = sub[0].candidates[second];
				other_value = sub[0].candidate_values[second];
			}
		}
		else if (last_best == second)
		{
			pitch = sub[0].candidates[last_best];
			value = sub[0].candidate_values[last_best];
			if (next_best == best)
			{
				other_pitch = sub[0].candidates[next_best];
				other_value = sub[0].candidate_values[next_best];
			}
			else if (next_best == last_second)
			{
				other_pitch = sub[0].candidates[next_best];
				other_value = sub[0].candidate_values[next_best];
			}
			else if (next_best == second)
			{
				other_pitch = sub[0].candidates[next_best];
				other_value = sub[0].candidate_values[next_best];
			}
			else
			{
				other_pitch = sub[0].candidates[best];
				other_value = sub[0].candidate_values[best];
			}
		}
		else if (last_best == next_second)
		{
			pitch = sub[0].candidates[last_best];
			value = sub[0].candidate_values[last_best];
			other_pitch = sub[0].candidates[next_best];
			other_value = sub[0].candidate_values[next_best];
		}
		else if (next_best == best)
		{
			pitch = sub[0].candidates[next_best];
			value = sub[0].candidate_values[next_best];
			other_pitch = sub[0].candidates[last_best];
			other_value = sub[0].candidate_values[last_best];
		}
		else if (last_best >= 0)
		{
			pitch = sub[0].candidates[last_best];
			value = sub[0].candidate_values[last_best];
			other_pitch = sub[0].candidates[best];
			other_value = sub[0].candidate_values[best];
		}
		else if (next_best >= 0)
		{
			pitch = sub[0].candidates[next_best];
			value = sub[0].candidate_values[next_best];
			other_pitch = sub[0].candidates[best];
			other_value = sub[0].candidate_values[best];
		}
		else
		{
			pitch = sub[0].candidates[best];
			value = sub[0].candidate_values[best];
			other_pitch = sub[0].candidates[second];
			other_value = sub[0].candidate_values[second];
		}
	}
done:
	result = pitch;
	result_value = value;
	if (other_pitch < pitch && dspMultiCheck(pitch, other_pitch) < 0.1f)
	{
		if (other_value > value || other_value > 0.9f || (other_value > value - 0.1f &&
			fabs(other_pitch - last_pitch) / MAX(other_pitch, last_pitch) < 0.1f))
		{
			result = other_pitch;
			result_value = other_value;
		}
	}
	if (last_type == 2)
	{
		larger = MAX(result, last_pitch);
		if (fabs(result - last_pitch) / larger > 0.3f)
		{
			if (!IS_VOICED(next_type) || !IS_VOICED(third_type))
			{
				k = dspTrackPitch(last_pitch, sub);
				if (k >= 0 && sub[0].candidate_values[k] > 0.4f)
					result = last_pitch;
			}
		}
	}
	encoder->field_5978 = sub[0].type;
	encoder->field_598c = sub[0].energy;
	encoder->field_5940 = result;
	encoder->field_5944 = result_value;
	encoder->field_5984 = voiced;
	sub[0].pitch = result;
	sub[0].field_8 = sub[0].candidates[0];
	best_value = sub[0].candidate_values[0];
	for (i = 1; i < 5; i++)
	{
		if (sub[0].candidate_values[i] > best_value)
		{
			sub[0].field_8 = sub[0].candidates[i];
			best_value = sub[0].candidate_values[i];
		}
	}
	for (i = 4; i >= 0; i--)
	{
		k = (int)(sub[0].field_8 / sub[0].candidates[i] + 0.5f);
		if (k != 1)
		{
			value = (float)(absv(k * sub[0].candidates[i] - sub[0].field_8) / sub[0].field_8);
			if (value < 0.2f)
			{
				factor = sub[0].field_8 > 90.0f ? 0.8f : 0.85f;
				if (sub[0].candidate_values[i] > best_value * factor)
				{
					best_value = sub[0].candidate_values[i];
					sub[0].field_8 = sub[0].candidates[i];
				}
			}
			offset = (float)absv(sub[0].candidates[i] - encoder->field_5948[0]);
			if (offset / sub[0].candidates[i] < 0.2f)
			{
				if (sub[0].field_8 > 90.0f)
					factor = value < 0.2f ? 0.5f : 0.7f;
				else
					factor = value < 0.2f ? 0.55f : 0.75f;
				if (sub[0].candidate_values[i] > best_value * factor)
				{
					best_value = sub[0].candidate_values[i];
					sub[0].field_8 = sub[0].candidates[i];
				}
			}
		}
	}
	if (sub[0].type == 2)
	{
		if (sub[0].correlation >= 0.8f)
		{
			for (i = 1; i < 4; i++)
				encoder->field_5948[i] = encoder->field_5948[i + 1];
			encoder->field_5948[4] = sub[0].pitch;
		}
		else
		{
			for (i = 1; i < 5; i++)
				encoder->field_5948[i] = encoder->field_5948[i] * 0.95f + 2.0f;
		}
		value = encoder->field_5948[1];
		for (i = 2; i < 5; i++)
			value += encoder->field_5948[i];
		encoder->field_5948[0] = value * 0.25f;
	}
	if (sub[0].correlation < 0.5f)
		sub[0].field_8 = encoder->field_5948[0];
}
