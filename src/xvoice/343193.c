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
		out[i] = (float)((1.0 - weight) * from[i] + weight * to[i]);
}

static void function_3431d5(const float *x, float *f, int count)
{
	short i, j;
	float b;

	b = -2.0f * x[0];
	f[0] = b;
	f[1] = -2.0f * x[1] * b + 2.0f;
	f[0] -= 2.0f * x[1];
	for (i = 1; i + 1 < count; i++)
	{
		b = -2.0f * x[i + 1];
		f[i + 1] = 2.0f * f[i - 1] + b * f[i];
		for (j = i; j > 1; j--)
			f[j] = b * f[j - 1] + f[j] + f[j - 2];
		f[1] = b * f[0] + f[1] + 1.0f;
		f[0] -= 2.0f * x[i + 1];
	}
}

void openACBFilter(float *out, const float *excitation, float lag)
{
	short whole = (short)(lag + 0.5f);
	short part = (short)((whole - lag) * 8.0f + 4.5f);
	const float *from;
	const float *filter;
	int i;

	whole -= part / 8;
	part %= 8;
	from = excitation - 8 - whole;
	filter = data_430a40[part];
	*out = 0.0f;
	for (i = 16; i >= 0; i--)
		*out += filter[i] * from[i];
}

void prvStabilizeLSP_WMSP(float *lsp, dword samples_per_second, word count)
{
	float work[16];
	float rate = (float)samples_per_second;
	float distance = 0.00625f * rate;
	float low = rate * 0.00075f;
	float high = rate * 0.499249995f;
	float value;
	short i, j;
	word order = MIN(MAX(count, 1), 16);

	for (i = 0; i < order; i++)
		work[i] = rate * lsp[i];
	work[0] = MAX(work[0], low);
	for (i = 0; i < order - 1; i++)
		work[i + 1] = MAX(work[i] + distance, work[i + 1]);
	work[order - 1] = MIN(work[order - 1], high);
	for (i = 0; i < order; i++)
		lsp[i] = 1.0f / rate * work[i];
	for (i = 1; i < order; i++)
	{
		if (lsp[i] < lsp[i - 1])
		{
			for (i = 0; i + 1 < order; i++)
			{
				value = lsp[i + 1];
				for (j = i; j >= 0 && value < lsp[j]; j--)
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
	int half = order / 2;
	int i;

	if (order % 2 == 0)
	{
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
		sub = &encoder->sub_pcp[superframe * encoder->field_10 + frame];
		level = (sub->energy - encoder->pcp.noise_level) / (encoder->pcp.speech_level - encoder->pcp.noise_level);
		left = 1.0f;
		for (i = 0; i < encoder->field_4788; i++)
		{
			value = encoder->field_580c[frame][i];
			left *= 1.0f - value * value;
		}
		if (left > 0.2f && (level < 0.2f || sub->correlation < 0.9f))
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
				left *= 1.0f - value * value;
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
	float correlation[17];
	int quarter, i, k, first, result;
	float value;

	if (encoder->field_14 == 1)
		quarter = part / 4;
	else
		quarter = 0;
	if (encoder->field_24 == 3)
	{
		prvInitSmoothEnergy(&encoder->pcp, encoder->field_4760, encoder->sub_pcp_count);
		dspAutocorrelation(encoder->field_4760 + (part / 2 - encoder->window_size / 2 + quarter), correlation, encoder->field_4788 + 1,
			encoder->window_size, encoder->lag_window, encoder->window);
		dspDurbin(correlation, encoder->sub_pcp[0].field_78, encoder->sub_pcp[0].field_f8, encoder->field_5818, encoder->field_4788);
		encoder->sub_pcp[0].field_74 = 1.0f;
		for (k = 0; k < encoder->field_4788; k++)
		{
			value = encoder->sub_pcp[0].field_f8[k];
			encoder->sub_pcp[0].field_74 *= 1.0f - value * value;
		}
		result = dspLPCtoLSP(encoder->sub_pcp[0].field_78, encoder->sub_pcp[0].field_b8, encoder->field_5858, encoder->order);
		if (result)
			return result;
		prvComputePCParameter(&encoder->pcp, encoder->field_4760, &encoder->sub_pcp[0]);
		dspSmoothEnergy(&encoder->pcp, encoder->sub_pcp[0].field_50);
		dspClassifier(&encoder->pcp, &encoder->sub_pcp[0]);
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
				value = encoder->sub_pcp[i].field_f8[k];
				encoder->sub_pcp[i].field_74 *= 1.0f - value * value;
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
				value = encoder->sub_pcp[i].field_f8[k];
				encoder->sub_pcp[i].field_74 *= 1.0f - value * value;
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
