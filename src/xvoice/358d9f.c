// Speech codec "wmav": searching the fixed code book, noise for unvoiced parts and pulses for voiced ones.
// @flags /O1 /Oi
#include "wmav_lib.h"

double sqrt(double);
void *memset(void *, int, unsigned int);
int abs(int);
int printf(const char *, ...);

int g_SupportSSE1(void);
float _Stof(const float *a, const float *b, short count);
void function_3423b6(float *out, const float *in, const float *filter, short count);
float function_3425b3(const float *a, const float *b, short count);
float x_corr_float(const float *a, const float *b, short count);
void float_clear_WMSP(float *values, short count);
void float_copy_WMSP(const float *from, float *to, short count);
void float_add(const float *a, const float *b, float *out, short count);
void float_sub(const float *a, const float *b, float *out, short count);
void float_preset(float *values, float value, short count);
void short_preset(short *values, short value, short count);
float fabs_SpType(float value);
int search_tracks(const float *target, const float *filter, short count, float *out, float *gain, short **tracks, short *track_sizes,
	short track_count, short *pulses, short *widths, short *found);
int GenFcbIndex(short *positions, short *signs, word size, short count, short *index);
void InsertBits(byte *to, const void *value, int from, int mask, short parts);

extern const float data_42f0b8[1000];    // noise
extern const short data_430058[0x5e];    // epochs

void fcbsrch_Unvoiced_28b_FCB(const float *target, const float *filter, short count, float *out, float *gain, short *index)
{
	float work[2][161];
	float energy, cross, filtered, best_energy, best_cross, best, value, target_energy, limit;
	float *now, *last, *swap;
	const float *noise;
	int i, k, best_i;

	target_energy = _Stof(target, target, count);
	work[0][0] = 0.0f;
	work[1][0] = 0.0f;
	now = &work[0][1];
	last = &work[1][1];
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
			best_energy = energy;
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

#define NONE ((short)0xff01)

static __forceinline short wrap(short at, short pitch)
{
	while (at < 0)
		at += pitch;
	return at;
}

static __forceinline float correlate(const float *a, const float *b, word count)
{
	float sum = 0.0f;

	for (; count; count--)
		sum += *a++ * *b++;
	return sum;
}

void fcbsrch_one_pulse(const float *target, const float *filter, short count, float *codes, short *index, float *gain, short pitch,
	const float *pitch_code, float energy, short part, const short *counts, short start, short window, const float *pitch_filtered,
	const float *target_filtered, float cross, short no_pitch, short *last, short *mode)
{
	float with_noise[80];
	float with_target[80];
	float with_pitch[80];
	float sum[80];
	float train[80];
	short allowed[80];
	short positions[32];
	float best, sum_pitch, sum_target, sum_energy, sign, total, first, second, a, b, value, inverse;
	float twice = 0.0f;
	float best_sign = 1.0f;
	short best_at = 0;
	short best_number = 0;
	short best_code = 0;
	short at = 0;
	short size, mark, number, tries, i, k, from;

	if (start != NONE)
	{
		while (start + window - 1 < 0)
			start += pitch;
	}
	if (counts[0] == 0)
	{
		*mode = 1;
		size = 16;
		mark = 0;
		if (start != NONE)
			at = start - 8;
	}
	else
	{
		*mode = 0;
		if (part == 0)
		{
			size = 32;
			mark = 0;
			if (start != NONE)
				at = start - 16;
		}
		else if (part == 1)
		{
			size = 8;
			mark = 1;
			if (start != NONE)
				at = *last - 4;
		}
		else
		{
			size = 16;
			mark = 0;
			if (start != NONE)
				at = start - 8;
		}
	}
	short_preset(allowed, 1, count);
	if (start != NONE)
	{
		for (k = 0; k < 10; k++)
		{
			for (i = 0; i < window; i++)
			{
				if (start + i >= 0 && start + i < count)
					allowed[start + i] = mark;
			}
			start += pitch;
		}
	}
	memset(positions, 0, sizeof(positions));
	number = 0;
	tries = 0;
	while (number < size && tries < 500)
	{
		tries++;
		if (at < 0)
		{
			from = at;
			do
				from += pitch;
			while (from < 0);
		}
		else
			from = at;
		if (from >= count)
		{
			for (from = 0; from < count; from++)
			{
				if (allowed[from] != 0)
					break;
			}
		}
		if (from < count && allowed[from] != 0)
		{
			allowed[from] = 0;
			positions[number] = from;
			number++;
		}
		at++;
	}
	size = size < number ? size : number;
	best = -3.402823466e+38f;
	float_clear_WMSP(train, count);
	for (i = 0; i < count; i += pitch)
		float_add(&train[i], filter, &train[i], count - i);
	for (i = 0; i < size; i++)
	{
		from = positions[i];
		with_target[from] = function_3425b3(&target[from], train, count - from);
		with_pitch[from] = function_3425b3(&pitch_code[from], train, count - from);
		with_noise[from] = function_3425b3(train, train, count - from);
	}
	for (k = 0; k < 4; k++)
	{
		float_clear_WMSP(sum, count);
		sum_pitch = 0.0f;
		sum_target = 0.0f;
		for (i = 0; i < count; i++)
		{
			if (codes[k * 80 + i] == 1.0f)
			{
				float_add(&sum[i], filter, &sum[i], count - i);
				sum_target += target_filtered[i];
				sum_pitch += pitch_filtered[i];
			}
			else if (codes[k * 80 + i] == -1.0f)
			{
				float_sub(&sum[i], filter, &sum[i], count - i);
				sum_target -= target_filtered[i];
				sum_pitch -= pitch_filtered[i];
			}
		}
		sum_energy = function_3425b3(sum, sum, count);
		sign = 1.0f;
		for (number = 0; number < size * 2; number++)
		{
			from = positions[number >> 1];
			if (sign > 0.0f)
			{
				first = sum_target + with_target[from];
				second = sum_pitch + with_pitch[from];
				twice = correlate(&sum[from], train, count - from);
				twice *= 2.0f;
				total = sum_energy + with_noise[from] + twice;
			}
			else
			{
				first = sum_target - with_target[from];
				second = sum_pitch - with_pitch[from];
				total = sum_energy + with_noise[from] - twice;
			}
			if (total == 0.0f)
			{
				printf("div by zero!");
				total = 1.0f;
			}
			a = energy * total - second * second;
			b = cross * total - second * first;
			fabs_SpType(a);
			if (fabs_SpType(a) > 1e-32f)
				a = b / a;
			else
			{
				a = 0.0f;
				b = 0.0f;
			}
			if (a < 0.0f || no_pitch != 0)
			{
				inverse = 1.0f / total;
				value = (first * first) * inverse;
				a = 0.0f;
			}
			else if (a > 1.36f)
			{
				b = first - second * 1.36f;
				inverse = 1.0f / total;
				value = (b * b) * inverse;
				a = 1.36f;
			}
			else
			{
				inverse = 1.0f / total;
				value = (a * b) * inverse + first * first;
			}
			if (value > best)
			{
				best = value;
				*gain = (first - a * second) * inverse;
				best_at = from;
				best_number = number;
				best_sign = sign;
				best_code = k;
			}
			sign = -sign;
		}
	}
	index[0] = index[best_code * 4];
	index[1] = best_number;
	float_copy_WMSP(&codes[best_code * 80], codes, count);
	for (from = best_at; from < count; from += pitch)
		codes[from] += best_sign;
	*last = from - count;
}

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
	short difference;
	short i;
	int distance;
	int best = 100;

	*index = 0;
	best = 100;
	for (i = 0; i < 0x5e; i++)
	{
		difference = *peak - data_430058[i];
		distance = (short)(difference * difference);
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
