// Speech codec "wmav": bending the residual of a frame until its pitch follows a straight line
// (pulses are found in the energy of the target, every piece between two of them is shifted to fit), bits of a packet.
// @flags /O1 /Oi
#include "wmav_lib.h"

double fabs(double);
double sqrt(double);
double absv(double value);
void *memcpy(void *, const void *, unsigned int);
int abs(int);
#pragma intrinsic(fabs, sqrt, memcpy, abs)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) < (b) ? (b) : (a))

typedef struct                  // 0x1c bytes: distances in samples, for the sample rate in use
{
	word half;                   // 0x0   half a frame
	word ahead;                  // 0x2   a sixteenth of a frame
	word samples;                // 0x4   a frame
	word field_6;                // 0x6   half a window of the energy
	word field_8;                // 0x8
	word field_a;                // 0xa
	word field_c;                // 0xc
	word field_e;                // 0xe
	word field_10;               // 0x10
	word field_12;               // 0x12
	word field_14;               // 0x14
	float field_18;              // 0x18
} s_shift_limits;

void float_clear_WMSP(float *values, word count);
void float_copy_WMSP(const float *from, float *to, word count);
float x_corr_float(const float *a, const float *b, word count);
float _Stof(const float *a, const float *b, short count);
float float_max(const float *values, short count, short *index);
void openACBFilter(float *out, const float *excitation, float lag);
void prvLibIirFilter(float *out, const float *in, const float *filter, float *history, short count, short order, short load, short save);

extern const float data_4196d0[8][7];   // interpolation filters, an eighth of a sample apart

void prvComputeEnergyContour(const float *in, float *out, word count, const s_shift_limits *limits)
{
	short i;

	float_clear_WMSP(out, count);
	for (i = limits->field_6; i < count - limits->field_6; i++)
	{
		if (i < 0x140)
			out[i] = x_corr_float(&in[i - limits->field_6], &in[i - limits->field_6], (word)(limits->field_6 * 2 + 1));
	}
}

void prvComputeDelayContour(float *lags, float from, float to, word count, const s_shift_limits *limits)
{
	float step = (to - from) / count;
	short i;

	for (i = 0; i < count + limits->ahead; i++)
		lags[i] = i * step + from;
}

void prvUpdateResidualModifier(word type, float gain, float *pitch, float *shift, short *direction, short *start, short min_lag, short max_lag,
	const s_shift_limits *limits)
{
	if (type == 1 || type == 0 || gain < 0.1f || absv(*shift) > limits->field_10)
	{
		*shift = 0.0f;
		*start = 0;
		*direction = 0;
	}
	else
	{
		if (*shift > limits->field_14)
			*direction = -1;
		if (*shift < -(float)limits->field_14)
			*direction = 1;
		if (*shift <= limits->field_12 && *direction == -1)
			*direction = 0;
		if (*shift >= -(float)limits->field_12 && *direction == 1)
			*direction = 0;
		if (gain < 0.4f)
			*pitch += *direction;
	}
	*pitch = MIN(MAX((float)min_lag, *pitch), (float)max_lag);
}

void prvCheckiVoicing(short *voiced, const float *residual, short count, const float *energy, const s_shift_limits *limits)
{
	float most, mean, value;
	short i;

	if (count > 4)
	{
		most = energy[2];
		for (i = 1; i < count - 4; i++)
		{
			if (most <= energy[i + 2])
				most = energy[i + 2];
		}
	}
	else
		most = 0.0f;
	mean = (float)(energy[2] * 1.3 + 0.005);
	for (i = 5; i < count; i++)
	{
		{ double sample = residual[i]; value = (float)(sample * sample); }
		if (value < mean * 2.885)
			mean = (float)(value * 0.26 + mean * 0.8);
	}
	if (most / (mean * count) < limits->field_18)
		*voiced = 0;
}

void prvResModIntplFilter(float *out, const float *in, float lag)
{
	short whole = (short)((lag > 0.0f ? 1.0 : -1.0) * 4.0 + lag * 8.0f);
	short part;
	const float *filter;
	short i;

	whole = whole / 8;
	part = (short)((whole - lag) * 8.0f + 4.5f);
	whole -= part / 8;
	part %= 8;
	in += -3 - whole;
	*out = 0.0f;
	filter = &data_4196d0[part][7];
	in += 7;
	for (i = 0; i < 7; i++)
		*out += *--filter * *--in;
}

void prvComputeModifiedTarget(float *out, const float *in, const s_shift_limits *limits)
{
	short i;

	for (i = 0; i < limits->half + limits->ahead; i++)
		prvResModIntplFilter(out + i, out + i, in[i]);
}
