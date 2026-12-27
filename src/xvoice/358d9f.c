// Speech codec "wmav": searching the fixed and the adaptive code book: noise, pulses, tracks, epochs, pitch.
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
int GenFcbIndex(short *positions, short *signs, short size, int count, short *index);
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

static __forceinline float correlate(const float *a, const float *b, short count)
{
	float sum = 0.0f;
	short i;

	for (i = count; i; i--)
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
	float twice = 0.0f;
	float best_sign = 1.0f;
	short at = 0;
	short best_at = 0;
	short best_number = 0;
	short best_code = 0;
	float best, sum_target, sum_pitch, sum_energy, sign, first, second, total, a, b, c, x, value, inverse;
	short size, mark, found, tries, i, k, n, from;
	float cross_sum;
	const float *p, *q;
	word left;

	if (start != NONE)
	{
		while (start + window - 1 < 0)
			start += pitch;
	}
	if (counts[0] == 0)
		*mode = 1;
	else
		*mode = 0;
	if (*mode == 0 && part == 0)
	{
		size = 32;
		mark = 0;
		if (start != NONE)
			at = start - 16;
		else
			at = 0;
	}
	else if (*mode == 0 && part == 1)
	{
		size = 8;
		mark = 1;
		if (start != NONE)
			at = *last - 4;
		else
			at = 0;
	}
	else
	{
		size = 16;
		mark = 0;
		if (start != NONE)
			at = start - 8;
		else
			at = 0;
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
	tries = found = 0;
	while (found < size && tries < 500)
	{
		tries++;
		from = at;
		while (from < 0)
			from += pitch;
		if (from >= count)
		{
			for (i = 0; i < count; i++)
			{
				if (allowed[i] != 0)
					break;
			}
			from = i;
		}
		if (from < count && allowed[from] != 0)
		{
			positions[found] = from;
			allowed[from] = 0;
			found++;
		}
		at++;
	}
	size = size < found ? size : found;
	best = -3.402823466e+38f;
	float_clear_WMSP(train, count);
	for (i = 0; i < count; i += pitch)
		float_add(&train[i], filter, &train[i], count - i);
	for (k = 0; k < size; k++)
	{
		from = positions[k];
		with_target[from] = function_3425b3(&target[from], train, count - from);
		with_pitch[from] = function_3425b3(&pitch_code[from], train, count - from);
		with_noise[from] = function_3425b3(train, train, count - from);
	}
	for (k = 0; k < 4; k++)
	{
		float_clear_WMSP(sum, count);
		sum_pitch = 0.0f;
		sum_target = 0.0f;
		for (from = 0; from < count; from++)
		{
			if (codes[k * 80 + from] == 1.0f)
			{
				float_add(&sum[from], filter, &sum[from], count - from);
				sum_target += target_filtered[from];
				sum_pitch += pitch_filtered[from];
			}
			else if (codes[k * 80 + from] == -1.0f)
			{
				float_sub(&sum[from], filter, &sum[from], count - from);
				sum_target -= target_filtered[from];
				sum_pitch -= pitch_filtered[from];
			}
		}
		sum_energy = function_3425b3(sum, sum, count);
		sign = 1.0f;
		for (n = 0; n < size * 2; n++)
		{
			from = positions[n >> 1];
			if (sign > 0.0f)
			{
				cross_sum = 0.0f;
				first = sum_target + with_target[from];
				second = sum_pitch + with_pitch[from];
				q = train;
				p = &sum[from];
				for (left = count - from; left; left--)
					cross_sum += *p++ * *q++;
				twice = cross_sum * 2.0f;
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
			x = energy * total - second * second;
			b = cross * total - second * first;
			fabs_SpType(x);
			if (fabs_SpType(x) > 1e-32f)
				a = b / x;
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
				c = first - second * 1.36f;
				inverse = 1.0f / total;
				value = (c * c) * inverse;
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
				best_number = n;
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
	short limit, distance, first;
	short at[2], sign[2];

	if (code < 0)
		code = 0;
	sign[0] = 1;
	sign[1] = code % 2 == 0 ? 1 : -1;
	first = code / 2;
	distance = 1;
	for (limit = count - 1; first >= limit; limit -= 2)
	{
		first -= limit;
		distance += 2;
	}
	at[0] = first;
	at[1] = distance + first;
	float_clear_WMSP(out, count);
	out[at[0]] = sign[0];
	out[at[1]] = sign[1];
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
	int best;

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
#include "wmav_lib.h"



extern const float data_42f0b8[1000];    // noise
extern const short data_430058[0x5e];    // epochs


static __forceinline void copy(const float *from, float *to, short count)
{
	short i;

	for (i = count; i; i--)
		*to++ = *from++;
}

static __forceinline void accumulate(const float *from, float *to, short count)
{
	short i;

	for (i = count; i; i--)
	{
		*to = *from + *to;
		to++;
		from++;
	}
}

// out[i] = sum of in[i + k] * filter[k]
static __forceinline void correlate_all(const float *in, const float *filter, float *out, short count)
{
	short left = count;
	const float *a, *b;
	word n;

	while (left--)
	{
		*out = 0.0f;
		a = &in[count - left - 1];
		b = filter;
		for (n = left + 1; n; n--)
			*out += *a++ * *b++;
		out++;
	}
}

void gen_codevec_24(float *out, short *signs, const short *signs_of, short code, short count, const short *positions, short pitch);
void gen_codevec_16(float *out, short *signs, const short *signs_of, short code, short count, const short *positions, short pitch);
void preset_sign(short *signs, const float *target, const float *filter, short count);

typedef struct                  // 0xb90 bytes: pulses found
{
	short positions[20];         // 0x0
	short count;                 // 0x28
	int signs[729];              // 0x2c
} s_pulses;

int fcbsrch_V_MP(const float *target, const float *filter, short number, short count, float *out, float *gain, byte *packet, short bits)
{
	short tracks[5][20];
	s_pulses found;
	short *track_list[5];
	short sizes[5];
	short widths[5];
	short codes[5];
	short pulses[5];
	short signs[2];
	short positions[2];
	int result = 0;
	short i, k;

	widths[0] = 3;
	widths[1] = 3;
	widths[2] = 3;
	switch (bits)
	{
	case 1:
		for (i = 0; i < 5; i++)
			widths[i] = 1;
		break;
	case 2:
		for (i = 0; i < 3; i++)
			widths[i] = 2;
		widths[3] = widths[4] = 1;
		break;
	case 3:
		for (i = 0; i < 3; i++)
			widths[i] = 3;
		widths[3] = widths[4] = 2;
		break;
	case 4:
		for (i = 0; i < 5; i++)
			widths[i] = 3;
		break;
	default:
		for (i = 0; i < 5; i++)
			widths[i] = 3;
		break;
	}
	for (i = 0; i < 5; i++)
	{
		track_list[i] = tracks[i];
		sizes[i] = count / 5;
		for (k = 0; k < sizes[i]; k++)
			tracks[i][k] = i + k * 5;
	}
	if (number == 5)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 1;
		result = search_tracks(target, filter, count, out, gain, track_list, sizes, 5, pulses, widths, found.positions);
		if (result != 0)
			return result;
		if (*gain < 0.0f)
		{
			for (i = 0; i < found.count; i++)
				found.signs[i] = -found.signs[i];
			for (i = 0; i < count; i++)
				out[i] *= -1.0f;
			*gain = -*gain;
		}
		for (i = 0; i < 5; i++)
		{
			positions[0] = (found.positions[i] - i) / 5;
			signs[0] = (short)found.signs[i];
			result = GenFcbIndex(positions, signs, sizes[i], 1, &codes[i]);
			if (result != 0)
				break;
		}
	}
	else if (number == 7)
	{
		pulses[0] = pulses[1] = 2;
		pulses[2] = pulses[3] = pulses[4] = 1;
		result = search_tracks(target, filter, count, out, gain, track_list, sizes, 5, pulses, widths, found.positions);
		if (result != 0)
			return result;
		if (*gain < 0.0f)
		{
			for (i = 0; i < found.count; i++)
				found.signs[i] = -found.signs[i];
			for (i = 0; i < count; i++)
				out[i] *= -1.0f;
			*gain = -*gain;
		}
		for (i = 0; i < 2; i++)
		{
			positions[0] = (found.positions[i * 2] - i) / 5;
			positions[1] = (found.positions[i * 2 + 1] - i) / 5;
			signs[0] = (short)found.signs[i * 2];
			signs[1] = (short)found.signs[i * 2 + 1];
			result = GenFcbIndex(positions, signs, sizes[i], 2, &codes[i]);
			if (result != 0)
				break;
		}
		if (result != 0)
			return result;
		for (i = 2; i < 5; i++)
		{
			positions[0] = (found.positions[i + 2] - i) / 5;
			signs[0] = (short)found.signs[i + 2];
			result = GenFcbIndex(positions, signs, sizes[i], 1, &codes[i]);
			if (result != 0)
				break;
		}
	}
	else if (number == 10)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 2;
		result = search_tracks(target, filter, count, out, gain, track_list, sizes, 5, pulses, widths, found.positions);
		if (result != 0)
			return result;
		if (*gain < 0.0f)
		{
			for (i = 0; i < found.count; i++)
				found.signs[i] = -found.signs[i];
			for (i = 0; i < count; i++)
				out[i] *= -1.0f;
			*gain = -*gain;
		}
		for (i = 0; i < 5; i++)
		{
			positions[0] = (found.positions[i * 2] - i) / 5;
			positions[1] = (found.positions[i * 2 + 1] - i) / 5;
			signs[0] = (short)found.signs[i * 2];
			signs[1] = (short)found.signs[i * 2 + 1];
			result = GenFcbIndex(positions, signs, sizes[i], 2, &codes[i]);
			if (result != 0)
				break;
		}
	}
	if (result != 0)
		return result;
	if (count == 80)
	{
		if (number == 5)
			InsertBits(packet, codes, 0, 0x1f, 5);
		if (number == 7)
		{
			InsertBits(packet, codes, 0, 0x1ff, 2);
			InsertBits(packet, &codes[2], 0, 0x1f, 3);
		}
		else if (number == 10)
			InsertBits(packet, codes, 0, 0x1ff, 5);
	}
	else if (count == 40)
	{
		if (number == 5)
			InsertBits(packet, codes, 0, 0xf, 5);
		else if (number == 7)
		{
			InsertBits(packet, codes, 0, 0x7f, 2);
			InsertBits(packet, &codes[2], 0, 0xf, 3);
		}
		else if (number == 10)
			InsertBits(packet, codes, 0, 0x7f, 5);
	}
	else if (count == 20)
	{
		if (number == 5)
			InsertBits(packet, codes, 0, 7, 5);
		if (number == 7)
		{
			InsertBits(packet, codes, 0, 0x1f, 2);
			InsertBits(packet, &codes[2], 0, 7, 3);
		}
		else if (number == 10)
			InsertBits(packet, codes, 0, 0x1f, 5);
	}
	else
		return 0x80010004;
	return 0;
}

void fcbsrch_windowed(const float *target, const float *signal, const float *filtered, const float *filter, short count, float *codes, short *index,
	float *gains, short start, short number, const float *pitch_code, float energy, float cross, short pitch, short wrap_around, short no_pitch)
{
	float products[24 * 24];
	float correlation[80];
	float response[80];
	short picks[4];
	float best[4];
	short best_codes[4];
	short positions[24];
	short signs[24];
	float c, first, second, total, a, b, value, inverse, x;
	short mask, shift, tracks, code_count, bits, at, i, k, difference, left;
	const short *sign;
	float *to, *pitch_to;
	short code = 0;

	copy(filter, response, count);
	for (k = 1; k * pitch < count; k++)
		accumulate(filter, &response[(short)(k * pitch)], count - k * pitch);
	for (i = 0; i < number; i++)
	{
		at = start + i;
		if (wrap_around != 0)
		{
			while (at >= pitch)
				at -= pitch;
		}
		while (at < 0)
			at += pitch;
		if (at >= count)
			at = -1;
		positions[i] = at;
	}
	correlate_all(filtered, filter, correlation, count);
	{
		short all_signs[80];

		preset_sign(all_signs, signal, correlation, count);
		for (i = 0; i < number; i++)
		{
			if (positions[i] >= 0)
				signs[i] = all_signs[positions[i]];
			else
				signs[i] = 1;
		}
	}
	{
		float with_target[24];
		float with_pitch[24];

		if (number == 24)
		{
			mask = 7;
			tracks = 3;
			shift = 3;
			code_count = 512;
		}
		else
		{
			mask = 3;
			tracks = 4;
			shift = 2;
			code_count = 256;
		}
		sign = signs;
		to = with_target;
		pitch_to = with_pitch;
		for (i = 0; i < number; i++)
		{
			at = positions[i];
			if (at >= 0)
			{
				const float *from = response;
				const float *with = &target[at];
				const float *pitch_with = &pitch_code[at];
				word n;

				first = second = 0.0f;
				for (n = count - at; n; n--)
				{
					first += *with++ * *from;
					second += *pitch_with++ * *from++;
				}
				if (*sign++ < 0)
				{
					*to++ = -first;
					*pitch_to++ = -second;
				}
				else
				{
					*to++ = first;
					*pitch_to++ = second;
				}
			}
			else
			{
				*to++ = 0.0f;
				*pitch_to++ = 0.0f;
			}
		}
		for (i = 0; i < 24; i++)
		{
			for (k = 0; k < 24; k++)
				products[k * 24 + i] = 0.0f;
		}
		for (i = 0; i < number; i++)
		{
			for (k = 0; k <= i; k++)
			{
				at = positions[i];
				if (at >= 0 && positions[k] >= 0)
				{
					difference = at - positions[k];
					difference = difference < 0 ? -difference : difference;
					left = count - at < count - positions[k] ? count - at : count - positions[k];
					products[k * number + i] = function_3425b3(response, &response[difference], left);
					if (signs[i] != signs[k])
						products[k * number + i] = -products[k * number + i];
				}
				else
					products[k * number + i] = 0.0f;
			}
		}
		for (i = 0; i < number; i++)
		{
			products[i * number + i] *= 0.5f;
			if (products[i * number + i] < 1e-06f)
				products[i * number + i] = 1e-06f;
		}
		for (i = 0; i < number; i++)
		{
			for (k = i + 1; k < number; k++)
				products[k * number + i] = products[i * number + k];
		}
		float_preset(best, -3.402823466e+38f, 4);
		for (; code < code_count; code++)
		{
			first = 0.0f;
			second = 0.0f;
			total = 0.0f;
			bits = code;
			for (i = 0; i < tracks; i++)
			{
				picks[i] = (bits & mask) * tracks + i;
				first += with_target[picks[i]];
				second += with_pitch[picks[i]];
				total += products[picks[i] * (number + 1)];
				bits >>= shift;
			}
			for (i = 0; i < tracks; i++)
			{
				for (k = 0; k < i; k++)
					total += products[picks[i] * number + picks[k]];
			}
			total *= 2.0f;
			x = energy * total - second * second;
			b = cross * total - second * first;
			if (fabs_SpType(x) > 1e-32f)
				a = b / x;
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
				c = first - second * 1.36f;
				inverse = 1.0f / total;
				value = (c * c) * inverse;
				a = 1.36f;
			}
			else
			{
				inverse = 1.0f / total;
				value = (a * b + first * first) * inverse;
			}
			if (value > best[3])
			{
				for (i = 3; i >= 0; i--)
				{
					if (value <= best[i])
						break;
				}
				i++;
				for (k = 3; k >= i + 1; k--)
				{
					best[k] = best[k - 1];
					best_codes[k] = best_codes[k - 1];
					gains[k] = gains[k - 1];
				}
				best[i] = value;
				best_codes[i] = code;
				gains[i] = (first - a * second) * inverse;
			}
		}
		for (i = 0; i < 4; i++)
		{
			float_clear_WMSP(&codes[i * 80], count);
			if (number == 16)
				gen_codevec_16(&codes[i * 80], &index[i * 4], signs, best_codes[i], count, positions, pitch);
			else
				gen_codevec_24(&codes[i * 80], &index[i * 4], signs, best_codes[i], count, positions, pitch);
		}
	}
}
#include "wmav_lib.h"

void float_mul(const float *a, float factor, float *out, short count);
void short_copy(const short *from, short *to, short count);
void QuantizeSignalPeak(short *peak, short *index);
void gen_codevec_2p(float *out, short code, short count);
void fcbsrch_one_pulse(const float *target, const float *filter, short count, float *codes, short *index, float *gain, short pitch,
	const float *pitch_code, float energy, short part, const short *counts, short start, short window, const float *pitch_filtered,
	const float *target_filtered, float cross, short no_pitch, short *last, short *mode);
void fcbsrch_windowed(const float *target, const float *signal, const float *filtered, const float *filter, short count, float *codes, short *index,
	float *gains, short start, short number, const float *pitch_code, float energy, float cross, short pitch, short wrap_around, short no_pitch);

extern const float data_430c60[4][16];  // interpolation filters, a quarter of a sample apart

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

void fcbsrch_winless(const float *filter, short count, float *codes, short *index, float *gains, float energy, float cross,
	const float *with_pitch, const float *with_target, short no_pitch)
{
	float energies[80];
	float neighbours[80];
	short best_codes[4];
	float best[4];
	float c, first, second, twice, total, a, b, value, inverse, sum, x;
	float *to, *energy_to;
	const float *from, *later, *start;
	short sign, at, distance, last, left, other, i, k;
	int number;
	word n;
	short code = 0;

	float_preset(best, -3.402823466e+38f, 4);
	float_clear_WMSP(neighbours, 80);
	from = filter;
	left = count - 1;
	energy_to = &energies[count - 1];
	sum = 0.0f;
	to = &neighbours[count - 2];
	x = *from;
	from++;
	total = (float)(x * x);
	*energy_to-- = total;
	for (n = left; n; n--)
	{
		x = *from;
		total += x * x;
		sum += from[-1] * from[0];
		from++;
		*to-- = sum;
		*energy_to-- = total;
	}
	sign = -1;
	at = -1;
	distance = 1;
	last = left;
	number = 0;
	left = count - 1;
	for (; code < 512; code++, number++)
	{
		sign = -sign;
		if (number % 2 == 0)
			at++;
		if (at == last)
		{
			distance += 2;
			at = 0;
			left -= 2;
			last -= 2;
			sum = 0.0f;
			to = &neighbours[count - distance - 1];
			later = &filter[distance];
			start = filter;
			for (n = left; n; n--)
			{
				sum += *start++ * *later++;
				*to-- = sum;
			}
		}
		other = distance + at;
		if (sign > 0)
		{
			first = with_target[at] + with_target[other];
			second = with_pitch[at] + with_pitch[other];
			twice = (neighbours[at] * 2.0f);
		}
		else
		{
			first = with_target[at] - with_target[other];
			second = with_pitch[at] - with_pitch[other];
			twice = (-(neighbours[at] * 2.0f));
		}
		total = (float)(energies[at] + energies[other] + twice);
		x = energy * total - second * second;
		b = cross * total - second * first;
		if (fabs_SpType(x) > 1e-32f)
			a = b / x;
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
			c = first - second * 1.36f;
			inverse = 1.0f / total;
			value = (c * c) * inverse;
			a = 1.36f;
		}
		else
		{
			inverse = 1.0f / total;
			value = (a * b + first * first) * inverse;
		}
		if (value > best[3])
		{
			for (i = 3; i >= 0; i--)
			{
				if (value <= best[i])
					break;
			}
			i++;
			if (i < 4)
			{
				for (k = 3; k >= i + 1; k--)
				{
					best[k] = best[k - 1];
					best_codes[k] = best_codes[k - 1];
					gains[k] = gains[k - 1];
				}
				best[i] = value;
				best_codes[i] = code;
				gains[i] = (first - a * second) * inverse;
			}
		}
	}
	for (i = 0; i < 4; i++)
	{
		index[i * 4] = best_codes[i];
		gen_codevec_2p(&codes[i * 80], best_codes[i], count);
	}
}

HRESULT find_all_epochs(s_wmav_search *search, short *starts, short *counts, short *mode)
{
	short epochs[11];
	short begins[11];
	int late_first, late_second, found_first, found_second, voiced, part, high, low;
	short peak, index, next, end, at, i;
	short width;
	word half;

	voiced = 0;
	half = search->field_8 / 2;
	width = search->field_1994;
	peak = search->field_1996;
	if (search->field_18 == 2 || search->field_18 == 3)
		voiced = 1;
	if (search->field_1990 == 0 && voiced != 0)
	{
		do
		{
			part = peak / half;
			part = MIN(MAX(part, 0), 1);
			next = peak - search->field_144c[part];
			end = next + (search->field_1994 >> 1) - 1;
			if (end >= 0)
				peak = next;
		}
		while (end >= 0);
	}
	QuantizeSignalPeak(&peak, &index);
	if (peak < half)
	{
		*mode = 0;
		InsertBits(search->packet, &index, 0, 0x3f, 1);
	}
	else
	{
		*mode = 1;
		high = (index - 54) / 4 + 54;
		low = (index - 54) % 4;
		InsertBits(search->packet, &high, 0, 0x3f, 1);
		InsertBits(search->packet, &low, 0, 3, 1);
	}
	for (i = 0; i < 11; i++)
		begins[i] = NONE;
	for (i = 0; i < 11; i++)
		epochs[i] = NONE;
	for (at = peak, i = 0; at < search->field_8 + width / 2; i++)
	{
		if (i >= 11)
			return WMAV_FAIL;
		begins[i] = at - width / 2;
		epochs[i] = at;
		part = (short)MIN(MAX(at / half, 0), 1);
		at += search->field_144c[part];
	}
	counts[0] = counts[1] = 0;
	starts[0] = starts[1] = NONE;
	found_first = found_second = 0;
	late_first = late_second = 0;
	for (i = 0; i < 11; i++)
	{
		if (epochs[i] >= 0 && epochs[i] < half)
		{
			counts[0]++;
			if (found_first == 0)
			{
				starts[0] = begins[i];
				found_first = 1;
				if (i != 0)
					late_first = 1;
			}
		}
		else if (epochs[i] >= half && epochs[i] < search->field_8)
		{
			counts[1]++;
			if (found_second == 0)
			{
				starts[1] = begins[i] - half;
				found_second = 1;
				if (i != 0)
					late_second = 1;
			}
		}
	}
	if (starts[0] != NONE && late_first == 1)
	{
		while (starts[0] - search->field_144c[0] + width - 1 >= 0)
			starts[0] -= search->field_144c[0];
	}
	if (starts[1] != NONE && late_second == 1)
	{
		while (starts[1] - search->field_144c[1] + width - 1 >= 0)
			starts[1] -= search->field_144c[1];
	}
	return WMAV_OK;
}

void fcbsrch_Voiced_AW_FCB(const float *plain, const float *signal, const float *target, const float *filter, short count, float *out,
	const short *starts, short pitch, short window, const short *counts, short part, float *gain, const float *pitch_code, float energy,
	float cross, int one_pulse, short no_pitch, short *last, byte *packet, short few_bits)
{
	float codes[4 * 80];
	float with_pitch[80];
	float with_target[80];
	short index[16];
	float gains[4];
	short values[20];
	short mode = 0;
	short number, i;
	const float *from;
	short left;
	word n;

	for (i = 0; i < 16; i++)
		index[i] = -32768;
	from = no_pitch != 0 ? target : plain;
	float_clear_WMSP(gains, 4);
	number = counts[part];
	{
		float *a = with_target;
		float *b = with_pitch;

		left = count;
		while (left--)
		{
			const float *h = filter;
			const float *p = &pitch_code[count - left - 1];
			const float *q = &from[count - left - 1];

			*a = 0.0f;
			*b = 0.0f;
			for (n = left + 1; n; n--)
			{
				*a += *q++ * *h;
				*b += *p++ * *h++;
			}
			a++;
			b++;
		}
	}
	if (number > 0)
		fcbsrch_windowed(from, signal, target, filter, count, codes, index, gains, starts[part], window, pitch_code, energy, cross, pitch, 0,
			no_pitch);
	else
		fcbsrch_winless(filter, count, codes, index, gains, energy, cross, with_pitch, with_target, no_pitch);
	if (one_pulse)
	{
		float_clear_WMSP(gains, 4);
		fcbsrch_one_pulse(from, filter, count, codes, index, gain, pitch, pitch_code, energy, part, counts, starts[part], window, with_pitch,
			with_target, cross, no_pitch, last, &mode);
	}
	else
		*gain = gains[0];
	short_copy(index, values, 4);
	if (*gain > 0.0f)
		float_copy_WMSP(codes, out, count);
	else
	{
		float_mul(codes, -1.0f, out, count);
		*gain = -*gain;
		if (number > 0)
		{
			if (window == 24)
				values[0] ^= 0x888;
			else
				values[0] ^= 0x924;
		}
		else
			values[0] ^= 0x200;
		values[1] ^= 1;
	}
	if (few_bits == 1 && part == 0)
		InsertBits(packet, &values[0], 0, 0x3ff, 1);
	else
		InsertBits(packet, &values[0], 0, 0xfff, 1);
	if (one_pulse)
	{
		if (mode == 0 && part == 0)
			InsertBits(packet, &values[1], 0, 0x3f, 1);
		else if (mode == 0 && part == 1)
			InsertBits(packet, &values[1], 0, 0xf, 1);
		else
			InsertBits(packet, &values[1], 0, 0x1f, 1);
	}
}

// number of a pitch lag: quarters of a sample first, then halves, then whole ones
void GenAcbIndex(float lag, const float *limits, int *index)
{
	if (lag >= limits[2])
		*index = (int)((limits[1] - limits[0]) * 4.0f + (limits[2] - limits[1]) * 2.0f + (lag - limits[2]));
	else if (lag >= limits[1])
		*index = (int)((limits[1] - limits[0]) * 4.0f + (lag - limits[1]) * 2.0f);
	else
		*index = (int)((lag - limits[0]) * 4.0f);
}

void SaveAcbExc(const float *excitation, float *output, float *history, float lag, int count, int phase)
{
	int whole = (int)(lag + 0.800000012f);
	const float *filter;
	int i, ready;
	short k;

	if (phase == 3)
	{
		ready = MIN(whole, count);
		for (i = 0; i < ready; i++)
			output[i] = excitation[i - whole];
		for (; i < count; i++)
			output[i] = output[i - whole];
	}
	else
	{
		filter = data_430c60[phase];
		ready = MIN(whole - 8, count);
		for (i = 0; i < ready; i++)
			output[i] = history[i] = excitation[i - whole];
		if (g_SupportSSE1())
		{
			__asm
			{
				mov ecx, count
				sub ecx, i
				jle done
				mov ebx, history
				mov eax, i
				lea edi, [ebx + eax*4 - 4]
				mov ebx, output
				lea edx, [ebx + eax*4 - 4]
				mov esi, filter
				movups xmm0, [esi]
				movups xmm1, [esi + 16]
				movups xmm2, [esi + 32]
				movups xmm3, [esi + 48]
				sub eax, 7
				sub eax, whole
				mov ebx, history
				lea esi, [ebx + eax*4]
			next:
				xorps xmm7, xmm7
				movups xmm4, [esi]
				mulps xmm4, xmm0
				movups xmm5, [esi + 16]
				mulps xmm5, xmm1
				addps xmm7, xmm4
				movups xmm6, [esi + 32]
				mulps xmm6, xmm2
				addps xmm7, xmm5
				add edi, 4
				add edx, 4
				movups xmm4, [esi + 48]
				mulps xmm4, xmm3
				addps xmm7, xmm6
				add esi, 4
				dec ecx
				addps xmm7, xmm4
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 14
				addps xmm7, xmm5
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 1
				addps xmm7, xmm5
				movss [edi], xmm7
				movss [edx], xmm7
				jne next
			done:
			}
		}
		else
		{
			for (; i < count; i++)
			{
				history[i] = 0.0f;
				for (k = 0; k < 16; k++)
					history[i] += history[i - whole - 7 + k] * filter[k];
				output[i] = history[i];
			}
		}
	}
}

void AcbInterpolation(const float *excitation, float *output, int count, int shortest, int longest, int phase)
{
	const float *filter = data_430c60[phase];
	int i;
	short k;

	if (g_SupportSSE1())
	{
		__asm
		{
			mov ebx, output
			mov eax, longest
			neg eax
			lea edi, [ebx + eax*4 - 4]
			mov esi, filter
			movups xmm0, [esi]
			movups xmm1, [esi + 16]
			movups xmm2, [esi + 32]
			movups xmm3, [esi + 48]
			mov ebx, excitation
			mov ecx, longest
			mov eax, -7
			sub eax, ecx
			lea esi, [ebx + eax*4]
			add ecx, count
			sub ecx, shortest
		next:
			xorps xmm7, xmm7
			movups xmm4, [esi]
			mulps xmm4, xmm0
			movups xmm5, [esi + 16]
			mulps xmm5, xmm1
			addps xmm7, xmm4
			movups xmm6, [esi + 32]
			mulps xmm6, xmm2
			addps xmm7, xmm5
			movups xmm4, [esi + 48]
			mulps xmm4, xmm3
			addps xmm7, xmm6
			add edi, 4
			add esi, 4
			dec ecx
			addps xmm7, xmm4
			movaps xmm5, xmm7
			shufps xmm5, xmm5, 14
			addps xmm7, xmm5
			movaps xmm5, xmm7
			shufps xmm5, xmm5, 1
			addps xmm7, xmm5
			movss [edi], xmm7
			jne next
		}
	}
	else
	{
		for (i = -longest; i < count - shortest; i++)
		{
			output[i] = 0.0f;
			for (k = 0; k < 16; k++)
				output[i] += filter[k] * excitation[i - 7 + k];
		}
	}
}

int AcbInnerLoop(const float *target, const float *excitation, const float *filter, int count, int low, int high, float *best_value, int *best_lag)
{
	float work[2][161];
	float energy, cross, best_energy, best, value, square;
	float *now, *last, *swap;
	int i, best_i;
	int better;

	work[0][0] = 0.0f;
	work[1][0] = 0.0f;
	now = &work[0][1];
	last = &work[1][1];
	function_3423b6(last, excitation - low, filter, (short)count);
	cross = function_3425b3(target, last, (short)count);
	best_energy = energy = function_3425b3(last, last, (short)count);
	best = cross * cross;
	best_i = low;
	for (i = low + 1; i <= high; i++)
	{
		if (g_SupportSSE1())
		{
			__asm
			{
				mov ecx, excitation
				mov ebx, i
				neg ebx
				lea eax, [ecx + ebx*4]
				movss xmm0, [eax]
				shufps xmm0, xmm0, 0
				mov edi, now
				mov ebx, filter
				mov edx, target
				mov esi, last
				sub esi, 4
				mov ecx, count
				shr ecx, 2
				xorps xmm6, xmm6
				xorps xmm7, xmm7
			four:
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
				jne four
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
			__asm
			{
				mov ecx, excitation
				mov ebx, i
				neg ebx
				lea eax, [ecx + ebx*4]
				mov edi, now
				mov ebx, filter
				mov edx, target
				fld dword ptr [eax]
				fst dword ptr [edi]
				fmul st(0), st
				mov esi, last
				add ebx, 4
				add edi, 4
				fld dword ptr [eax]
				fmul dword ptr [edx]
				add edx, 4
				mov ecx, count
				dec ecx
			one:
				fld dword ptr [eax]
				fmul dword ptr [ebx]
				add ebx, 4
				fadd dword ptr [esi]
				fst dword ptr [edi]
				fld st(0)
				fmul dword ptr [edx]
				add esi, 4
				add edi, 4
				faddp st(2), st
				fmul st(0), st
				add edx, 4
				dec ecx
				faddp st(2), st
				jne one
				fstp cross
				fstp energy
			}
		}
		square = cross * cross;
		if (square * best_energy > energy * best)
		{
			best = square;
			best_i = i;
			best_energy = energy;
		}
		swap = now;
		now = last;
		last = swap;
	}
	value = best_energy > 0.0f ? best / best_energy : 0.0f;
	better = 0;
	if (value > *best_value)
	{
		*best_value = value;
		*best_lag = best_i;
		better = 1;
	}
	return better;
}

void AcbSearchMultiCandidates(const float *target, const float *excitation, const float *filter, int count, int low, int high, float *lags,
	int number, float *values)
{
	float scores[416];
	const float *next;
	int i, k, n;

	{
		float work[2][160];
		float energy, cross;
		float *now, *last, *swap;

		now = work[0];
		last = work[1];
		function_3423b6(last, excitation - low, filter, (short)count);
		cross = function_3425b3(target, last, (short)count);
		energy = function_3425b3(last, last, (short)count);
		if (energy > 0.0f)
			scores[low] = cross / energy * cross;
		else
			scores[low] = 0.0f;
		for (i = low + 1; i <= high; i++)
		{
			__asm
			{
				mov ecx, excitation
				mov ebx, i
				neg ebx
				lea eax, [ecx + ebx*4]
				mov edi, now
				mov ebx, filter
				mov edx, target
				fld dword ptr [eax]
				fst dword ptr [edi]
				fmul st(0), st
				mov esi, last
				add ebx, 4
				add edi, 4
				fld dword ptr [eax]
				fmul dword ptr [edx]
				add edx, 4
				mov ecx, count
				dec ecx
			one:
				fld dword ptr [eax]
				fmul dword ptr [ebx]
				add ebx, 4
				fadd dword ptr [esi]
				fst dword ptr [edi]
				fld st(0)
				fmul dword ptr [edx]
				add esi, 4
				add edi, 4
				faddp st(2), st
				fmul st(0), st
				add edx, 4
				dec ecx
				faddp st(2), st
				jne one
				fstp cross
				fstp energy
			}
			if (energy > 0.0f)
				scores[i] = (cross * cross) / energy;
			else
				scores[i] = 0.0f;
			swap = now;
			now = last;
			last = swap;
		}
	}
	{
		float peaks[416];
		float rising = 1.0f;
		float *start = &peaks[low];
		float *peak = start;
		const float *from = &scores[low];

		for (i = low; i < high; i++)
		{
			next = from + 1;
			if (*from > *next)
			{
				*peak = *from * rising;
				rising = 0.0f;
			}
			else
			{
				*peak = 0.0f;
				rising = 1.0f;
			}
			peak++;
			from = next;
		}
		*peak = *from * rising;
		for (i = 0; i < number; i++)
		{
			lags[i] = (float)low;
			values[i] = -1.0f;
		}
		peak = start;
		for (i = low; i <= high; i++, peak++)
		{
			if (*peak > values[number - 1])
			{
				for (k = 0; k < number - 1; k++)
				{
					if (*peak > values[k])
						break;
				}
				for (n = number - 1; n > k; n--)
				{
					values[n] = values[n - 1];
					lags[n] = lags[n - 1];
				}
				values[k] = *peak;
				lags[k] = (float)i;
			}
		}
	}
}

#define HISTORY 416

HRESULT acbglobalsearch(const float *target, const float *excitation, const float *filter, short again, word count, const float *limits, float *lag,
	short *index, float *out, word range)
{
	float phases[3][HISTORY + 160];
	float candidates[4];
	float score;
	float best_lag, from, to;
	int best, low, high, i, quarters, halves, wholes, span, phase, near_lag;
	int length;
	const float *current = excitation + HISTORY;

	if (again == 0)
	{
		length = count;
		AcbSearchMultiCandidates(target, current, filter, length, (int)limits[0], (int)limits[3], candidates, 4, &score);
		best_lag = candidates[0];
		low = (int)limits[3];
		high = 0;
		for (i = 0; i < 4; i++)
		{
			if (candidates[i] <= limits[2])
			{
				if (candidates[i] < low)
					low = (int)candidates[i];
				if (high < candidates[i] + 1.0f)
					high = (int)(candidates[i] + 1.0f);
			}
		}
		if (low <= high)
		{
			AcbInterpolation(current, &phases[0][HISTORY], length, low, high, 0);
			for (i = 0; i < 4; i++)
			{
				if (candidates[i] <= limits[2] && AcbInnerLoop(target, &phases[0][HISTORY], filter, length, low, high, &score, &best))
					best_lag = best - 0.5f;
			}
		}
		low = (int)limits[3];
		high = 0;
		for (i = 0; i < 4; i++)
		{
			if (candidates[i] <= limits[1])
			{
				if (candidates[i] < low)
					low = (int)candidates[i];
				if (high < candidates[i] + 1.0f)
					high = (int)(candidates[i] + 1.0f);
			}
		}
		if (low <= high)
		{
			AcbInterpolation(current, &phases[1][HISTORY], length, low, high, 1);
			for (i = 0; i < 4; i++)
			{
				if (candidates[i] <= limits[2] && AcbInnerLoop(target, &phases[1][HISTORY], filter, length, low, high, &score, &best))
					best_lag = best - 0.75f;
			}
			AcbInterpolation(current, &phases[2][HISTORY], length, low, high, 2);
			for (i = 0; i < 4; i++)
			{
				if (candidates[i] <= limits[2] && AcbInnerLoop(target, &phases[2][HISTORY], filter, length, low, high, &score, &best))
					best_lag = best - 0.25f;
			}
		}
	}
	else
	{
		span = range >> 1;
		quarters = (int)((limits[1] - limits[0]) * 4.0f);
		halves = (int)((limits[2] - limits[1]) * 2.0f);
		wholes = (int)(limits[3] - limits[2]);
		if (*lag < limits[0] || *lag > limits[3])
			return WMAV_FAIL;
		GenAcbIndex(*lag, limits, &best);
		low = best - span;
		if (low <= 0)
			low = 0;
		if (low < quarters)
			from = (float)(low * 0.25f + limits[0]);
		else if (low < halves + quarters)
			from = (float)((low - quarters) * 0.5f + limits[1]);
		else
			from = (float)(low - halves - quarters + limits[2]);
		high = best + span - 1;
		if (high >= wholes + halves + quarters)
			high = wholes + halves + quarters;
		if (high < quarters)
			to = high * 0.25f + limits[0];
		else if (high < halves + quarters)
			to = (high - quarters) * 0.5f + limits[1];
		else
			to = high - halves - quarters + limits[2];
		near_lag = (int)(from + 0.800000012f);
		length = count;
		score = -1.0f;
		best = near_lag;
		AcbInnerLoop(target, current, filter, length, near_lag, (int)to, &score, &best);
		best_lag = (float)best;
		if (limits[2] - 0.5f + 0.200000003f > from)
		{
			low = (int)(from + 1.29999995f);
			high = (int)(to + 0.5f);
			high = (int)MIN((float)high, limits[2]);
			AcbInterpolation(current, &phases[0][HISTORY], length, low, high, 0);
			if (AcbInnerLoop(target, &phases[0][HISTORY], filter, length, low, high, &score, &best))
				best_lag = best - 0.5f;
			if (limits[1] - 0.600000024f > from)
			{
				low = (int)(from + 1.54999995f);
				high = (int)(to + 0.75f);
				high = (int)MIN((float)high, limits[1]);
				AcbInterpolation(current, &phases[1][HISTORY], length, low, high, 1);
				if (AcbInnerLoop(target, &phases[1][HISTORY], filter, length, low, high, &score, &best))
					best_lag = best - 0.75f;
			}
			if (from < limits[1])
			{
				low = (int)(from + 1.04999995f);
				high = (int)(to + 0.25f);
				high = (int)MIN((float)high, limits[1]);
				AcbInterpolation(current, &phases[2][HISTORY], length, low, high, 2);
				if (AcbInnerLoop(target, &phases[2][HISTORY], filter, length, low, high, &score, &best))
					best_lag = best - 0.25f;
			}
		}
	}
	{
		float whole = (float)(int)(best_lag + 0.800000012f);
		const float *history;

		if (whole - 0.600000024f > best_lag)
			phase = 1;
		else if (whole - 0.400000006f > best_lag)
			phase = 0;
		else if (best_lag < whole - 0.200000003f)
			phase = 2;
		else
			phase = 3;
		if (phase == 3)
			history = current;
		else
			history = &phases[phase][HISTORY];
		SaveAcbExc(history, out, (float *)current, best_lag, length, phase);
	}
	*lag = best_lag;
	GenAcbIndex(best_lag, limits, &best);
	*index = (short)best;
	return WMAV_OK;
}
