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
int GenFcbIndex(short *positions, short *signs, short size, int count, short *index);
void InsertBits(byte *to, const void *value, int from, int mask, short parts);

extern const float data_42f0b8[1000];    // noise
extern const short data_430058[0x5e];    // epochs

#define NONE ((short)0xff01)

static __forceinline float correlate(const float *a, const float *b, short count)
{
	float sum = 0.0f;
	short i;

	for (i = count; i; i--)
		sum += *a++ * *b++;
	return sum;
}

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
	int result;
	short size;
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
	for (i = 0, size = count / 5; i < 5; i++)
	{
		track_list[i] = tracks[i];
		sizes[i] = size;
		for (k = 0; k < sizes[i]; k++)
			tracks[i][k] = i + k * 5;
	}
	if (number == 5)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 1;
		result = search_tracks(target, filter, count, out, gain, track_list, sizes, 5, pulses, widths, found.positions);
		if (result != 0)
			goto done;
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
				goto done;
		}
	}
	else if (number == 7)
	{
		pulses[0] = pulses[1] = 2;
		pulses[2] = pulses[3] = pulses[4] = 1;
		result = search_tracks(target, filter, count, out, gain, track_list, sizes, 5, pulses, widths, found.positions);
		if (result != 0)
			goto done;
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
				goto done;
		}
		for (i = 2; i < 5; i++)
		{
			positions[0] = (found.positions[i + 2] - i) / 5;
			signs[0] = (short)found.signs[i + 2];
			result = GenFcbIndex(positions, signs, sizes[i], 1, &codes[i]);
			if (result != 0)
				goto done;
		}
	}
	else if (number == 10)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 2;
		result = search_tracks(target, filter, count, out, gain, track_list, sizes, 5, pulses, widths, found.positions);
		if (result != 0)
			goto done;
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
				goto done;
		}
	}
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
	{
		result = 0x80010004;
		goto done;
	}
	result = 0;
done:
	return result;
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
	float first, second, total, a, b, value, inverse;
	short mask, shift, tracks, code_count, bits, at, i, k, difference, left;
	const short *sign;
	float *to, *pitch_to;
	short code = 0;

	copy(filter, response, count);
	for (k = 1, at = pitch; k * pitch < count; k++, at += pitch)
		accumulate(filter, &response[at], count - at);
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

				second = 0.0f;
				first = 0.0f;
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
				if (positions[i] >= 0 && positions[k] >= 0)
				{
					difference = positions[i] - positions[k];
					difference = difference < 0 ? -difference : difference;
					left = count - positions[k] < count - positions[i] ? count - positions[k] : count - positions[i];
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
				at = (bits & mask) * tracks + i;
				bits >>= shift;
				picks[i] = at;
				first += with_target[at];
				second += with_pitch[at];
				total += products[at * (number + 1)];
			}
			for (i = 0; i < tracks; i++)
			{
				for (k = 0; k < i; k++)
					total += products[picks[i] * number + picks[k]];
			}
			total *= 2.0f;
			a = energy * total - second * second;
			b = cross * total - second * first;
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
