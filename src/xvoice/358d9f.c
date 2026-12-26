// Speech codec "wmav": searching the fixed code book, noise for unvoiced parts and pulses for voiced ones.
// @flags /O1 /Oi
#include "wmav_lib.h"

double sqrt(double);
int abs(int);
int printf(const char *, ...);

int g_SupportSSE1(void);
float _Stof(const float *a, const float *b, short count);
void function_3423b6(float *out, const float *in, const float *filter, short count);
float function_3425b3(const float *a, const float *b, short count);
float x_corr_float(const float *a, const float *b, short count);
void float_clear_WMSP(float *values, word count);
void float_copy_WMSP(const float *from, float *to, word count);
void float_add(const float *a, const float *b, float *out, word count);
void float_sub(const float *a, const float *b, float *out, word count);
void float_preset(float *values, float value, word count);
void short_preset(short *values, short value, word count);
float fabs_SpType(float value);
int search_tracks(const float *target, const float *filter, short count, float *out, float *gain, short **tracks, short *track_sizes,
	short track_count, short *pulses, short *widths, short *found);
int GenFcbIndex(short *positions, short *signs, word size, short count, short *index);
void InsertBits(byte *to, const void *value, int from, int mask, short parts);

extern const float data_42f0b8[1000];    // noise
extern const short data_430058[0x5e];    // epochs

void fcbsrch_Unvoiced_28b_FCB(const float *target, const float *filter, short count, float *out, float *gain, short *index)
{
	float first[161];
	float second[161];
	float energy, cross, filtered, best_energy, best_cross, best, value, target_energy, limit;
	float *now, *last, *swap;
	const float *noise;
	int i, k, best_i;

	target_energy = _Stof(target, target, count);
	first[0] = 0.0f;
	second[0] = 0.0f;
	now = first + 1;
	last = second + 1;
	function_3423b6(last, &data_42f0b8[255], filter, count);
	best_cross = function_3425b3(target, last, count);
	best_energy = function_3425b3(last, last, count);
	best = best_cross * best_cross;
	best_i = 255;
	noise = &data_42f0b8[254];
	for (k = 254; k >= 0; k--)
	{
		if (g_SupportSSE1())
		{
			__asm
			{
				mov eax, noise
				movss xmm0, [eax]
				shufps xmm0, xmm0, 0
				mov edi, now
				mov ebx, filter
				mov edx, target
				mov esi, last
				sub esi, 4
				movsx ecx, count
				shr ecx, 2
				xorps xmm6, xmm6
				xorps xmm7, xmm7
			next:
				movups xmm1, [ebx]
				mulps xmm1, xmm0
				add ebx, 16
				movups xmm4, [esi]
				addps xmm1, xmm4
				movups [edi], xmm1
				movaps xmm2, xmm1
				mulps xmm1, xmm1
				add esi, 16
				add edi, 16
				movups xmm5, [edx]
				mulps xmm2, xmm5
				addps xmm6, xmm1
				add edx, 16
				dec ecx
				addps xmm7, xmm2
				jne next
				movaps xmm4, xmm6
				shufps xmm4, xmm4, 14
				addps xmm6, xmm4
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 14
				addps xmm7, xmm5
				movaps xmm4, xmm6
				shufps xmm4, xmm4, 1
				addps xmm6, xmm4
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 1
				addps xmm7, xmm5
				movss energy, xmm6
				movss cross, xmm7
			}
		}
		else
		{
			now[0] = *noise;
			energy = now[0] * now[0];
			cross = now[0] * target[0];
			for (i = 1; i < count; i++)
			{
				now[i] = filter[i] * *noise + last[i - 1];
				energy += now[i] * now[i];
				cross += now[i] * target[i];
			}
		}
		filtered = cross * cross;
		if (filtered * best_energy > energy * best)
		{
			best = filtered;
			best_i = k;
			*(int *)&best_cross = *(int *)&cross;
			*(int *)&best_energy = *(int *)&energy;
		}
		swap = last;
		last = now;
		now = swap;
		noise--;
	}
	for (i = 0; i < count; i++)
		out[i] = data_42f0b8[best_i + i];
	*index = (short)best_i;
	value = 1.0f / best_energy;
	limit = (float)(sqrt(value * target_energy) * 0.699999988079071);
	value *= best_cross;
	if (value > limit)
		limit = value;
	*gain = limit;
}

void fcbsrch_one_pulse(const float *target, const float *filter, short count, short *codes, short *index, float *gain, short pitch,
	const float *correlation, float energy, short part, const short *pitches, const short *ends, short start, short window,
	const float *target_correlation, const float *code_correlation, float cross, short no_pitch, short *last, short *far_mode);

void gen_codevec_24(float *out, short *signs, const short *signs_of, short code, short count, const short *positions, short pitch)
{
	short i;
	short bits, at, sign;

	*signs = 0;
	for (i = 0; i < 3; i++)
	{
		bits = code & 7;
		sign = signs_of[(short)(bits * 2 + i + bits)];
		at = positions[(short)(bits * 2 + i + bits)];
		if (at >= 0)
		{
			for (; at < count; at += pitch)
				out[at] = sign;
		}
		code >>= 3;
		*signs = (short)((*signs << 4) | bits);
		if (sign < 0)
			*signs |= 8;
	}
}

void gen_codevec_16(float *out, short *signs, const short *signs_of, short code, short count, const short *positions, short pitch)
{
	short i;
	short bits, at, sign;

	*signs = 0;
	for (i = 0; i < 4; i++)
	{
		bits = code & 3;
		at = bits * 4 + i;
		sign = signs_of[at];
		at = positions[at];
		if (at >= 0)
		{
			for (; at < count; at += pitch)
				out[at] = sign;
		}
		code >>= 2;
		*signs = (short)((*signs << 3) | bits);
		if (sign < 0)
			*signs |= 4;
	}
}

void gen_codevec_2p(float *out, short code, short count)
{
	short limit, distance, first, second, sign;

	if (code < 0)
		code = 0;
	sign = code % 2 == 0 ? 1 : -1;
	first = code / 2;
	distance = 1;
	for (limit = count - 1; first >= limit; limit -= 2)
	{
		first -= limit;
		distance += 2;
	}
	second = distance + first;
	float_clear_WMSP(out, count);
	out[first] = 1.0f;
	out[second] = sign;
}

void preset_sign(short *signs, const float *target, const float *filter, short count)
{
	float energy = x_corr_float(target, target, count);
	float level = x_corr_float(filter, filter, count);
	short i;

	if (level * 0.00390625f > energy)
		level = 16.0f;
	else
		level = (float)sqrt(level / energy);
	for (i = 0; i < count; i++)
		signs[i] = level * target[i] + filter[i] * 2.0f >= 0.0f ? 1 : -1;
}

void QuantizeSignalPeak(short *peak, short *index)
{
	short i;
	short distance;
	int best = 100;

	*index = 0;
	for (i = 0; i < 0x5e; i++)
	{
		distance = *peak - data_430058[i];
		distance *= distance;
		if (distance < best)
		{
			best = distance;
			*index = i;
		}
	}
	*peak = data_430058[*index];
}

void get_acbgain(float energy, float cross, float *gain)
{
	float value;

	if (energy == 0.0f || cross == 0.0f)
		value = 0.0f;
	else
		value = cross / energy;
	if ((value > 0.0f ? value : 0.0f) < 1.36f)
		value = value > 0.0f ? value : 0.0f;
	else
		value = 1.36f;
	*gain = value;
}
