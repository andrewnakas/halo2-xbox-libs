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
	float difference = (float)(to - from);
	float step = (float)((double)difference / count);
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
	double sign = (lag > 0.0f ? 1.0 : -1.0) * 4.0;
	short whole = (short)(sign + lag * 8.0f);
	short part;
	const float *filter;
	short i;

	whole = whole / 8;
	part = (short)((whole - lag) * 8.0f + 4.5f);
	whole -= part / 8;
	part %= 8;
	in += -3 - whole;
	*out = 0.0f;
	for (i = 7; i-- > 0;)
		*out += data_4196d0[part][i] * in[i];
}

void prvComputeModifiedTarget(float *out, const float *in, const s_shift_limits *limits)
{
	short i;

	for (i = 0; i < limits->half + limits->ahead; i++)
		prvResModIntplFilter(out + i, out + i, in[i]);
}

// where the next pulse lies, which piece around it is shifted, and how far it may go to either side
void prvFindShiftLimits(short *first, short *last, short *left, short *right, short shift, float pitch, float gain, const float *residual,
	const float *energy, short *voiced, short start, short part, const s_shift_limits *limits)
{
	short count = limits->samples - limits->half * part - limits->field_6 + 80;
	short ahead;
	short at, from, to;
	short index;

	at = start - shift;
	from = at - (short)(pitch * 0.3f);
	ahead = (short)(pitch * 1.3f);
	to = at + ahead;
	to = MIN(to, count);
	float_max(&energy[from], (short)(to - from), &index);
	index += from + shift;
	if (index > start + pitch)
	{
		at = index - shift;
		from = at - ahead;
		to = at - (short)(pitch * 0.7f);
		to = MIN(to, count);
		float_max(&energy[from], (short)(to - from), &index);
		index += from + shift;
	}
	if (index < start)
	{
		at = index - shift;
		from = at + (short)(pitch * 0.7f);
		to = at + ahead;
		to = MIN(to, count);
		float_max(&energy[from], (short)(to - from), &index);
		index += from + shift;
	}
	*first = start;
	*last = index + limits->ahead;
	*last = MIN(*last, limits->half + limits->ahead);
	*voiced = 1;
	if (index >= *last || index < *first)
	{
		*voiced = 0;
		*last = MIN(*last, limits->half);
	}
	prvCheckiVoicing(voiced, &residual[*first - shift], (short)(*last - *first), &energy[*first - shift], limits);
	if (*voiced)
	{
		if (shift < 0)
		{
			*left = limits->field_8;
			*right = limits->field_a;
		}
		if (shift > 0)
		{
			*left = limits->field_a;
			*right = limits->field_8;
		}
		if (shift == 0)
			*left = *right = limits->field_a;
		if ((gain < 0.3f && abs(shift) > limits->field_e) || (gain < 0.5f && abs(shift) > limits->field_10))
		{
			if (shift < 0)
				*right = limits->field_c;
			else
				*left = limits->field_c;
		}
		*left = MIN(*left, limits->half - shift - 8);
		*right = MIN(*right, limits->half + shift - 8);
	}
}

// moves one piece of the residual to where it fits the target best
void prvWarpPiece(float *out, const float *residual, const float *target, float *shift, short *start, short voiced, short first, short last,
	short left, short right, float threshold)
{
	float work[167];
	float at_zero = 0.0f;
	float before, middle = 0.0f, current = 0.0f;
	float offset = 0.0f;
	short count = last - first;
	float energy = _Stof(&target[first], &target[first], count);
	float best, weight, slope, curve, peak, value;
	short i, j;

	if (energy == 0.0f)
		voiced = 0;
	if (voiced)
	{
		offset = 0.0f;
		best = -1e30f;
		for (i = 0; i <= left + right; i++)
		{
			weight = (float)(left - i) / (float)count;
			for (j = 0; j < count; j++)
				prvResModIntplFilter(&work[j], &residual[first + j], j * weight + *shift);
			if (i == left)
			{
				at_zero = _Stof(work, work, count);
				if (at_zero == 0.0f)
					break;
			}
			before = middle;
			middle = current;
			current = _Stof(work, &target[first], count);
			if (i > 1)
			{
				slope = (current - before) * 0.5f;
				curve = (before + current) * 0.5f - middle;
				if (fabs(curve) >= fabs(slope) && curve < 0.0f)
				{
					peak = (float)(slope * -0.5 / curve);
					value = (float)(peak * slope * 0.5 + middle);
				}
				else if (slope > 0.0f)
				{
					peak = 0.5f;
					value = (float)(curve * 0.25 + slope * 0.5 + middle);
				}
				else
				{
					peak = -0.5f;
					value = (float)(middle - slope * 0.5 + curve * 0.25);
				}
				if (value > best)
				{
					best = value;
					offset = left - i + 1 - peak;
				}
			}
		}
		if ((energy != 0.0f && at_zero != 0.0f ? best / (float)sqrt(energy * at_zero) : 0.0f) < threshold)
			offset = 0.0f;
	}
	offset = 1.0f / count * offset;
	for (j = 0; j < count; j++)
		openACBFilter(&out[first + j], &residual[first + j], j * offset + *shift);
	*shift += count * offset;
	*start = first + count;
}

void prvWarpResidual(float *out, float *shift, float gain, const float *target, const float *residual, short part, short *start, float pitch,
	const float *energy, int bend, const s_shift_limits *limits)
{
	short voiced;
	short first, last, left, right;

	if (bend)
	{
		while (*start < limits->half)
		{
			prvFindShiftLimits(&first, &last, &left, &right, (short)*shift, pitch, gain, residual, energy, &voiced, *start, part, limits);
			prvWarpPiece(out, residual, target, shift, start, voiced, first, last, left, right, 0.7f);
		}
		*start -= limits->half;
	}
	else
	{
		if (*start < limits->half)
			float_copy_WMSP(&residual[*start - (short)*shift], &out[*start], (word)(limits->half - *start));
		*start = 0;
	}
}

void prvExEBlockModResidual(s_wmav_search *search)
{
	float energy[320];
	float saved[160];
	float target[170];
	float out[90];
	s_shift_limits limits;
	float pitch, difference, scale;
	word type;
	word half;
	short offset;
	short i;

	float_clear_WMSP(out, 90);
	limits.samples = search->field_8;
	half = limits.samples >> 1;
	limits.half = half;
	limits.ahead = limits.samples >> 4;
	scale = limits.samples * 0.00625f;
	limits.field_6 = (word)(2.0f * scale);
	limits.field_8 = (word)(4.0f * scale);
	limits.field_a = (word)(3.0f * scale);
	limits.field_c = (word)scale;
	limits.field_e = (word)(15.0f * scale);
	limits.field_10 = (word)(30.0f * scale);
	limits.field_18 = 0.2963f;
	limits.field_12 = (word)(10.0f * scale);
	limits.field_14 = (word)(20.0f * scale);
	float_copy_WMSP(search->field_a8, saved, 160);
	pitch = search->field_1c;
	type = search->type;
	prvUpdateResidualModifier(type, search->field_2c, &search->pitch, &search->field_a0, (short *)&search->field_a4, (short *)&search->field_a6,
		(word)search->min_lag, (word)search->max_lag, &limits);
	difference = (float)absv(search->pitch - pitch);
	if (search->field_18 == 1 || search->field_18 == 0 || difference / ((pitch + search->pitch) * 0.5f) > 0.1f)
		pitch = search->pitch;
	search->field_144c[0] = (word)(pitch * 0.75f + search->pitch * 0.25f + 0.5f);
	search->field_144c[1] = (word)(pitch * 0.25f + search->pitch * 0.75f + 0.5f);
	if (type != 0 && type != 1)
	{
		prvComputeDelayContour(search->field_2d3c, pitch, search->pitch, search->field_8, &limits);
		if (search->field_1988 != 0 && search->field_8 + 160 <= 320)
			prvComputeEnergyContour(search->field_1478, energy, (word)(search->field_8 + 160), &limits);
		offset = 0;
		for (i = 0; i < 2; i++)
		{
			if ((short)search->field_a6 <= 90)
				float_copy_WMSP(search->field_38, out, search->field_a6);
			if (search->field_1988 != 0)
				prvComputeModifiedTarget(&target[offset], &search->field_2d3c[offset], &limits);
			prvWarpResidual(out, &search->field_a0, search->field_2c, &target[offset], &search->field_15b8[offset], i, (short *)&search->field_a6,
				search->field_144c[i], &energy[80 + offset], search->field_1988, &limits);
			if (half + offset <= 170)
				float_copy_WMSP(out, &target[offset], limits.half);
			if ((short)search->field_a6 <= 10)
				float_copy_WMSP(&out[half], search->field_38, search->field_a6);
			offset += limits.half;
		}
	}
	else
	{
		if (search->field_8 <= 170)
			float_copy_WMSP(search->field_15b8, target, search->field_8);
		float_clear_WMSP(search->field_2d3c, search->field_8);
	}
	if (search->field_8 <= 160)
		float_copy_WMSP(target, search->field_dbc, search->field_8);
	offset = 0;
	for (i = 0; i < search->field_1474; i++)
	{
		prvLibIirFilter(&search->field_2fe4[search->order + offset], &search->field_dbc[offset], search->field_103c[i], search->field_60,
			search->field_1978[i], search->order, 1, 1);
		offset += search->field_1978[i];
	}
}
