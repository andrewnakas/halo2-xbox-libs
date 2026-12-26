// Speech codec "wmav": the table of the speech modes, the synthesis of a frame in the encoder, and its signal library:
// filters, convolution, sums and copies of vectors, moving bits.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
double fabs(double);
#pragma intrinsic(memcpy, memset, fabs)

int g_SupportSSE1(void);
float x_corr_float(const float *a, const float *b, word count);
void prvLibInterpolLSPs(float *out, const float *from, const float *to, float weight, word order);
void dspLSPtoLPC_WMSP(const float *lsp, float *filter, int order);
void apf(const float *in, float *out, const float *filter, float *state, word gain, word count, word mode, word order, word lag, word min_lag,
	word max_lag, word field_716c, int field_7168, byte field_716e, void *real_fft, void *complex_fft, word *field_7180, int field_7164,
	float field_717c);
void prvLibIirFilter(float *out, const float *in, const float *filter, float *history, short count, short order, short load, short save);

typedef struct s_speech_mode    // 0x24 bytes
{
	int field_0;                 // 0x0
	word index;                  // 0x4   into the mode tree, 0xffff none
	byte unknown_6[0x24 - 6];
} s_speech_mode;

extern const word data_42ae70[8][3];    // codes of a mode by its length
extern const word data_42aea4;          // number of modes
extern const s_speech_mode data_42aec4[];
extern const float data_4197b0[5], data_41aa84[5], data_41aa98[5], data_41b40c[5], data_41b420[5], data_41b6b4[5], data_41b6c8[5], data_41b95c[5];

void prvInsertBits(byte *to, int position, int value, int count)
{
	int index = position / 8;
	int bit = position - index * 8;
	word mask = 0xff00;
	int i;
	byte *at = to + index;

	if (bit > 0)
		mask >>= bit;
	*at &= mask;
	for (i = count - 1; i >= 0; i--)
	{
		*at |= (byte)(((1 << i) & value) >> i) << (7 - bit);
		bit++;
		if (bit >= 8)
		{
			bit = 0;
			at++;
			if (i > 0)
				*at = 0;
		}
	}
}

HRESULT prvSetModeBitTable(s_wmav_bits *table, const s_wmav_mode_bits *modes, dword samples_per_second)
{
	word counts[8];
	word codes[17];
	word first, last;
	word i;

	switch (samples_per_second)
	{
	case 8000:
		first = 0;
		last = 18;
		break;
	case 11025:
		first = 18;
		last = 26;
		break;
	case 16000:
		first = 26;
		last = 34;
		break;
	case 22050:
		first = 34;
		last = data_42aea4;
		break;
	default:
		return WMAV_BAD_FORMAT;
	}
	for (i = 0; i < first; i++)
	{
		table[i].field_6 = -1;
		table[i].field_4 = 0;
		table[i].bits = 0;
	}
	for (i = last; i < data_42aea4; i++)
	{
		table[i].field_6 = -1;
		table[i].field_4 = 0;
		table[i].bits = 0;
	}
	memset(counts, 0, sizeof(counts));
	for (i = 0; i < 17; i++)
	{
		if (modes[i].field_2 == 7)
		{
			if (counts[7] == 4)
				return WMAV_FAIL;
		}
		else if (counts[modes[i].field_2] == 3)
			return WMAV_FAIL;
		codes[i] = ((const word *)data_42ae70)[(word)(counts[modes[i].field_2] + modes[i].field_2 * 3)];
		counts[modes[i].field_2]++;
	}
	memset(counts, 0, sizeof(counts));
	for (i = first; i < last; i++)
	{
		if (i >= data_42aea4)
			return WMAV_FAIL;
		if (data_42aec4[i].index != -1 && data_42aec4[i].index < 17)
		{
			table[i].field_4 = (modes[data_42aec4[i].index].field_2 + 1) * 2;
			if (modes[data_42aec4[i].index].field_2 == 7)
			{
				if (counts[modes[data_42aec4[i].index].field_2] == 4)
					return WMAV_FAIL;
			}
			else if (counts[modes[data_42aec4[i].index].field_2] == 3)
				return WMAV_FAIL;
			table[i].field_6 = codes[data_42aec4[i].index];
			counts[modes[data_42aec4[i].index].field_2]++;
			table[i].bits = table[i].field_4 + data_42aec4[i].field_0;
		}
	}
	return WMAV_OK;
}

void dspLatticeFilterWithPoleZero(const short *in, float *out, float *state, const float *k, const float *v, int count, int order)
{
	int i, j;
	float forward, backward;
	double sum;

	for (i = 0; i < count; i++)
	{
		forward = in[i];
		forward += 1e-6f;
		sum = 0.0f;
		for (j = order - 1; j >= 0; j--)
		{
			forward -= k[j] * state[j];
			backward = forward * k[j] + state[j];
			state[j + 1] = backward;
			sum += backward * v[j + 1];
		}
		state[0] = forward;
		out[i] = forward * v[0] + sum;
	}
}

void prvUpdatePRNGSeed(word *seed)
{
	*seed = (*seed + 1) % 0xffff;
}

void prvExEBlockSynthSpch(int field_2c, s_wmav_memory *memory, void *real_fft, void *complex_fft, s_wmav_search *search, word *field_7180,
	int field_7170, short field_7176, short field_7174, float field_7178, word field_716c, int field_7164, int field_7168, byte field_716e,
	float field_717c)
{
	float filtered[16 + 0xa0];   // the filter puts its history in front
	float filter[16];
	float lsp[16];
	float *in, *out;
	const float *excitation;
	short count, i;
	word mode;

	if (search->order > 16 || search->order <= 1)
		return;
	if (field_7170)
	{
		if (field_2c)
		{
			excitation = search->excitation + search->field_c;
			in = filtered + 16;
			out = search->output;
			for (i = 0; i < search->field_1474; i++)
			{
				switch (search->field_1458s[i])
				{
				case 0:
					search->field_3a8[i] = 0;
					break;
				case 1:
					search->field_3a8[i] = 1;
					break;
				default:
					search->field_3a8[i] = 2;
					break;
				}
				search->field_4b4 = search->field_3a8[i];
				count = search->field_1978[i];
				prvLibIirFilter(in, excitation, search->field_123c[i], search->field_48c, count, search->order, 1, 1);
				if (in + count <= filtered + 16 + 0xa0)
					apf(in, out, search->field_123c[i], memory->post_filter, search->pitches[i + 1], count, search->field_3a8[i], search->order,
						(word)search->field_c, (word)search->min_lag, (word)search->max_lag, field_716c, field_7168, field_716e, real_fft,
						complex_fft, field_7180, field_7164, field_717c);
				excitation += count;
				out += count;
				in += count;
			}
		}
	}
	else if (field_2c)
	{
		const float *from = search->excitation + search->field_c;
		float *to = filtered + 16;

		for (i = 0; i < search->field_1474; i++)
		{
			count = search->field_1978[i];
			prvLibIirFilter(to, from, search->field_123c[i], search->field_48c, count, search->order, 1, 1);
			from += count;
			to += count;
		}
		excitation = filtered + 16;
		in = search->output;
		switch (search->field_1450)
		{
		case 0:
			mode = 0;
			break;
		case 1:
			mode = 1;
			break;
		default:
			mode = 2;
			break;
		}
		search->field_4b4 = mode;
		for (i = 0; i < field_7176; i++)
		{
			prvLibInterpolLSPs(lsp, search->field_3bc, search->field_3c4, (i + 1) * field_7178, search->order);
			dspLSPtoLPC_WMSP(lsp, filter, search->order);
			apf(excitation, in, filter, memory->post_filter, search->field_143c, field_7174, mode, search->order, (word)search->field_c,
				(word)search->min_lag, (word)search->max_lag, field_716c, field_7168, field_716e, real_fft, complex_fft, field_7180, field_7164,
				field_717c);
			in += field_7174;
			excitation += field_7174;
		}
	}
}

void convolve(float *to, const float *a, const float *b, short count)
{
	if (g_SupportSSE1())
	{
		int quads = count / 4;

		__asm
		{
			mov esi, a
			mov edx, b
			fld dword ptr [edx]
			fmul dword ptr [esi]
			fld dword ptr [edx]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi]
			faddp st(1), st
			fld dword ptr [edx]
			fmul dword ptr [esi + 8]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 8]
			fmul dword ptr [esi]
			faddp st(1), st
			faddp st(1), st
			fld dword ptr [edx]
			fmul dword ptr [esi + 0xc]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi + 8]
			fld dword ptr [edx + 8]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 0xc]
			fmul dword ptr [esi]
			mov edi, to
			mov ecx, 1
			add esi, 0x10
			faddp st(1), st
			faddp st(1), st
			faddp st(1), st
			fstp dword ptr [edi + 0xc]
			fstp dword ptr [edi + 8]
			fstp dword ptr [edi + 4]
			fstp dword ptr [edi]
		block:
			fld dword ptr [edx]
			fmul dword ptr [esi]
			add edi, 0x10
			fld dword ptr [edx]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi]
			faddp st(1), st
			fld dword ptr [edx]
			fmul dword ptr [esi + 8]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 8]
			fmul dword ptr [esi]
			faddp st(1), st
			faddp st(1), st
			fld dword ptr [edx]
			fmul dword ptr [esi + 0xc]
			fld dword ptr [edx + 4]
			fmul dword ptr [esi + 8]
			fld dword ptr [edx + 8]
			fmul dword ptr [esi + 4]
			fld dword ptr [edx + 0xc]
			fmul dword ptr [esi]
			add edx, 4
			mov ebx, esi
			add esi, 0x10
			faddp st(1), st
			sub ebx, 4
			faddp st(1), st
			mov eax, ecx
			faddp st(1), st
			shl eax, 2
			fstp dword ptr [edi + 0xc]
			fstp dword ptr [edi + 8]
			fstp dword ptr [edi + 4]
			fstp dword ptr [edi]
			movups xmm7, [edi]
		next:
			movups xmm0, [edx]
			movss xmm1, [ebx]
			shufps xmm1, xmm1, 0
			mulps xmm0, xmm1
			add edx, 4
			sub ebx, 4
			dec eax
			addps xmm7, xmm0
			jne next
			mov edx, b
			inc ecx
			cmp ecx, quads
			movups [edi], xmm7
			jl block
		}
	}
	else
	{
		const float *x, *y;
		float *at = to;
		short i, j;

		for (i = 0; i < count; i++, at++)
		{
			*at = 0.0f;
			y = b;
			x = a + i;
			for (j = 0; j <= i; j++)
				*at += *y++ * *x--;
		}
	}
}

void SpType_convolve_3423b6(float *out, const float *a, const float *b, short count)
{
	convolve(out, a, b, count);
}

float float_sum(const float *values, word count)
{
	float sum = 0.0f;

	while (count--)
		sum += *values++;
	return sum;
}

float SpType_max(const float *values, short count, short *index)
{
	float most = -3.402823466e+38f;
	short i;

	*index = 0;
	for (i = 0; i < count; i++, values++)
	{
		if (most <= *values)
		{
			most = *values;
			*index = i;
		}
	}
	return most;
}

float float_max(const float *values, short count, short *index)
{
	float most = values[0];
	short i;

	*index = 0;
	for (i = 1; i < count; i++)
	{
		if (most <= values[i])
		{
			most = values[i];
			*index = i;
		}
	}
	return most;
}

void float_sub(const float *a, const float *b, float *out, word count)
{
	while (count--)
		*out++ = *a++ - *b++;
}

void float_muladd(const float *a, float factor, const float *b, float *out, word count)
{
	if (factor == 0.0)
	{
		while (count--)
			*out++ = *b++;
	}
	else
	{
		while (count--)
			*out++ = factor * *a++ + *b++;
	}
}

void SpType_muladd(const float *a, float factor, const float *b, float *out, word count)
{
	if (factor == 0.0f)
	{
		while (count--)
			*out++ = *b++;
	}
	else
	{
		while (count--)
			*out++ = factor * *a++ + *b++;
	}
}

void short_copy(const short *from, short *to, word count)
{
	while (count--)
		*to++ = *from++;
}

void compute_sdev(const float *values, float *deviation, word size)
{
	int count = size;
	float scale;
	short i;

	*deviation = 0.0f;
	for (i = 0; i < count; i++)
		*deviation += (float)fabs(values[i]);
	scale = 1.0f / count;
	*deviation *= scale;
	if (*deviation < 1.0f)
		*deviation = 1.0f;
}

float SpType_x_corr_3425b3(const float *a, const float *b, word count)
{
	return x_corr_float(a, b, count);
}

void float_mul(const float *a, float factor, float *out, word count)
{
	while (count--)
		*out++ = factor * *a++;
}

void float_clear_WMSP(float *values, word count)
{
	while (count--)
		*values++ = 0.0f;
}

float fabs_SpType(float value)
{
	if (value > 0.0f)
		return value;
	return -value;
}

void prvLatticeHighPassFilter(const short *in, float *out, float *state, int count, dword samples_per_second)
{
	const float *k, *v;

	switch (samples_per_second)
	{
	case 22050:
		k = data_41aa84;
		v = data_4197b0;
		break;
	case 16000:
		k = data_41b40c;
		v = data_41aa98;
		break;
	case 11025:
		k = data_41b6b4;
		v = data_41b420;
		break;
	case 8000:
		k = data_41b95c;
		v = data_41b6c8;
		break;
	default:
		k = data_41b95c;
		v = data_41b6c8;
		break;
	}
	dspLatticeFilterWithPoleZero(in, out, state, k, v, count, 4);
}

void fast_convolve(float *out, const float *a, const float *b, short count)
{
	short i;
	short left;

	float_clear_WMSP(out, count);
	if (count > 0)
	{
		left = count;
		for (i = 0; i < count; i++)
		{
			if (b[i] != 0.0f)
				float_muladd(a, b[i], out + i, out + i, left);
			left--;
		}
	}
}

void prvMoveBits(const byte *from, int from_position, byte *to, int to_position, int count)
{
	int done;
	int from_byte, from_bit, to_byte, to_bit;
	int shift, low_shift;
	word bits, next, window;
	byte left;

	if (count < 1)
		return;
	done = 0;
	from_byte = from_position / 8;
	from_bit = from_position - from_byte * 8;
	to_byte = to_position / 8;
	to_bit = to_position - to_byte * 8;
	if (from_bit == 0)
	{
		if (to_bit == 0)
		{
			for (; done < count; done += 8)
				to[to_byte++] = from[from_byte++];
		}
		else
		{
			left = to[to_byte];
			left >>= 8 - to_bit;
			shift = 8 - to_bit;
			bits = left << shift;
			for (; done < to_bit + count - 8; done += 8)
			{
				to[to_byte] = (from[from_byte] >> to_bit) | bits;
				to_byte++;
				bits = from[from_byte++] << shift;
				to[to_byte] = (byte)bits;
			}
			if (done < count)
				to[to_byte] = (from[from_byte] >> to_bit) | bits;
		}
	}
	else
	{
		if (to_bit == 0)
		{
			next = from[from_byte++];
			for (; done < from_bit + count - 8; done += 8)
			{
				window = (next << 8) + from[from_byte++];
				to[to_byte++] = (byte)(window >> (8 - from_bit));
				next = window;
			}
			if (done < count)
				to[to_byte] = (byte)((word)(next << 8) >> (8 - from_bit));
		}
		else
		{
			left = to[to_byte];
			low_shift = 8 - to_bit;
			left >>= low_shift;
			shift = 16 - to_bit;
			bits = left << shift;
			window = from[from_byte++];
			for (; done < to_bit + count - 8; done += 8)
			{
				window = (window << 8) + from[from_byte++];
				next = window << from_bit;
				next >>= to_bit;
				next |= bits;
				to[to_byte++] = next >> 8;
				to[to_byte] = (byte)next;
				bits = next >> low_shift;
				bits = bits << shift;
			}
			if (done < count)
			{
				window = (window << 8) + from[from_byte];
				next = window << from_bit;
				next >>= to_bit;
				to[to_byte] = (next >> 8) | (bits >> 8);
			}
		}
	}
}

void prvLibLPWeight(float *out, const float *in, float weight, word order)
{
	float powers[16];
	short i;

	powers[0] = weight;
	for (i = 0; i < order - 1; i++)
		powers[i + 1] = powers[i] * weight;
	for (i = order - 1; i >= 0; i--)
		out[i] = in[i] * powers[i];
}

// @asm 0x342966
void prvLibIirFilter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save)
{
	__asm
	{
			movsx eax, word ptr order
			cmp eax, 0
			je done
			movsx eax, word ptr count
			je done
			movsx eax, word ptr load
			cmp eax, 0
			je loaded
			movsx ecx, word ptr order
			mov esi, history
			mov edi, to
		load_one:
			mov eax, [esi]
			sub edi, 4
			add esi, 4
			mov [edi], eax
			dec ecx
			jne load_one
		loaded:
	}
	if (g_SupportSSE1() && (word)order == 10)
	{
		float k3[4], value, k4[4];

		__asm
		{
			mov esi, from
			mov edi, to
			sub edi, 0x38
			mov ebx, filter
			fld dword ptr [ebx]
			fld dword ptr [ebx + 4]
			fld dword ptr [ebx + 8]
			movss xmm0, [ebx + 0xc]
			shufps xmm0, xmm0, 0
			movups k3, xmm0
			movss xmm1, [ebx + 0x10]
			shufps xmm1, xmm1, 0
			movups k4, xmm1
			movss xmm2, [ebx + 0x14]
			shufps xmm2, xmm2, 0
			movss xmm3, [ebx + 0x18]
			shufps xmm3, xmm3, 0
			movss xmm4, [ebx + 0x1c]
			shufps xmm4, xmm4, 0
			movss xmm5, [ebx + 0x20]
			shufps xmm5, xmm5, 0
			movss xmm6, [ebx + 0x24]
			shufps xmm6, xmm6, 0
			movsx ecx, word ptr count
			shr ecx, 2
		four_10:
			movups xmm7, [esi]
			add edi, 0x10
			movups xmm0, [edi]
			mulps xmm0, xmm6
			fld dword ptr [edi + 0x24]
			fmul st, st(1)
			add esi, 0x10
			subps xmm7, xmm0
			movups xmm0, [edi + 4]
			mulps xmm0, xmm5
			fld dword ptr [edi + 0x20]
			fmul st, st(2)
			subps xmm7, xmm0
			movups xmm0, [edi + 8]
			mulps xmm0, xmm4
			fld dword ptr [edi + 0x24]
			fmul st, st(4)
			subps xmm7, xmm0
			faddp st(1), st
			movups xmm0, [edi + 0xc]
			mulps xmm0, xmm3
			fld dword ptr [edi + 0x1c]
			fmul st, st(3)
			subps xmm7, xmm0
			movups xmm0, [edi + 0x10]
			mulps xmm0, xmm2
			fld dword ptr [edi + 0x20]
			fmul st, st(5)
			subps xmm7, xmm0
			faddp st(1), st
			movups xmm0, [edi + 0x14]
			movups xmm1, k4
			mulps xmm0, xmm1
			fld dword ptr [edi + 0x24]
			fmul st, st(6)
			subps xmm7, xmm0
			faddp st(1), st
			dec ecx
			movups xmm0, [edi + 0x18]
			movups xmm1, k3
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movss value, xmm7
			shufps xmm7, xmm7, 0xe5
			fld dword ptr value
			fsubrp st(1), st
			movss value, xmm7
			shufps xmm7, xmm7, 0xe6
			fld dword ptr value
			fsubrp st(2), st
			movss value, xmm7
			shufps xmm7, xmm7, 0xe7
			fld dword ptr value
			fsubrp st(3), st
			movss value, xmm7
			fst dword ptr [edi + 0x28]
			fmul st, st(5)
			fsubp st(1), st
			fst dword ptr [edi + 0x2c]
			fld dword ptr [edi + 0x28]
			fmul st, st(4)
			fsubp st(2), st
			fmul st, st(4)
			fsubp st(1), st
			fst dword ptr [edi + 0x30]
			fmul st, st(3)
			fld dword ptr value
			fsubrp st(1), st
			fld dword ptr [edi + 0x2c]
			fmul st, st(3)
			fsubp st(1), st
			fld dword ptr [edi + 0x28]
			fmul st, st(2)
			fsubp st(1), st
			fstp dword ptr [edi + 0x34]
			jne four_10
			fstp st(0)
			fstp st(0)
			fstp st(0)
		}
	}
	else if (g_SupportSSE1() && (word)order == 16)
	{
		float k10[4], k6[4], k5[4], k8[4], k3[4], value, k4[4], k7[4], k9[4];

		__asm
		{
			mov esi, from
			mov edi, to
			sub edi, 0x50
			mov ebx, filter
			fld dword ptr [ebx]
			fld dword ptr [ebx + 4]
			fld dword ptr [ebx + 8]
			movss xmm0, [ebx + 0xc]
			shufps xmm0, xmm0, 0
			movups k3, xmm0
			movss xmm1, [ebx + 0x10]
			shufps xmm1, xmm1, 0
			movups k4, xmm1
			movss xmm2, [ebx + 0x14]
			shufps xmm2, xmm2, 0
			movups k5, xmm2
			movss xmm3, [ebx + 0x18]
			shufps xmm3, xmm3, 0
			movups k6, xmm3
			movss xmm4, [ebx + 0x1c]
			shufps xmm4, xmm4, 0
			movups k7, xmm4
			movss xmm5, [ebx + 0x20]
			shufps xmm5, xmm5, 0
			movups k8, xmm5
			movss xmm6, [ebx + 0x24]
			shufps xmm6, xmm6, 0
			movups k9, xmm6
			movss xmm7, [ebx + 0x28]
			shufps xmm7, xmm7, 0
			movups k10, xmm7
			movss xmm2, [ebx + 0x2c]
			shufps xmm2, xmm2, 0
			movss xmm3, [ebx + 0x30]
			shufps xmm3, xmm3, 0
			movss xmm4, [ebx + 0x34]
			shufps xmm4, xmm4, 0
			movss xmm5, [ebx + 0x38]
			shufps xmm5, xmm5, 0
			movss xmm6, [ebx + 0x3c]
			shufps xmm6, xmm6, 0
			movsx ecx, word ptr count
			shr ecx, 2
		four_16:
			movups xmm7, [esi]
			add edi, 0x10
			movups xmm0, [edi]
			mulps xmm0, xmm6
			fld dword ptr [edi + 0x3c]
			fmul st, st(1)
			add esi, 0x10
			subps xmm7, xmm0
			movups xmm0, [edi + 4]
			mulps xmm0, xmm5
			fld dword ptr [edi + 0x38]
			fmul st, st(2)
			subps xmm7, xmm0
			movups xmm0, [edi + 8]
			mulps xmm0, xmm4
			fld dword ptr [edi + 0x3c]
			fmul st, st(4)
			subps xmm7, xmm0
			faddp st(1), st
			movups xmm0, [edi + 0xc]
			mulps xmm0, xmm3
			fld dword ptr [edi + 0x34]
			fmul st, st(3)
			subps xmm7, xmm0
			movups xmm0, [edi + 0x10]
			mulps xmm0, xmm2
			fld dword ptr [edi + 0x38]
			fmul st, st(5)
			subps xmm7, xmm0
			faddp st(1), st
			movups xmm0, [edi + 0x14]
			movups xmm1, k10
			mulps xmm0, xmm1
			fld dword ptr [edi + 0x3c]
			fmul st, st(6)
			subps xmm7, xmm0
			faddp st(1), st
			dec ecx
			movups xmm0, [edi + 0x18]
			movups xmm1, k9
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x1c]
			movups xmm1, k8
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x20]
			movups xmm1, k7
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x24]
			movups xmm1, k6
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x28]
			movups xmm1, k5
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x2c]
			movups xmm1, k4
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x30]
			movups xmm1, k3
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movss value, xmm7
			shufps xmm7, xmm7, 0xe5
			fld dword ptr value
			fsubrp st(1), st
			movss value, xmm7
			shufps xmm7, xmm7, 0xe6
			fld dword ptr value
			fsubrp st(2), st
			movss value, xmm7
			shufps xmm7, xmm7, 0xe7
			fld dword ptr value
			fsubrp st(3), st
			movss value, xmm7
			fst dword ptr [edi + 0x40]
			fmul st, st(5)
			fsubp st(1), st
			fst dword ptr [edi + 0x44]
			fld dword ptr [edi + 0x40]
			fmul st, st(4)
			fsubp st(2), st
			fmul st, st(4)
			fsubp st(1), st
			fst dword ptr [edi + 0x48]
			fmul st, st(3)
			fld dword ptr value
			fsubrp st(1), st
			fld dword ptr [edi + 0x44]
			fmul st, st(3)
			fsubp st(1), st
			fld dword ptr [edi + 0x40]
			fmul st, st(2)
			fsubp st(1), st
			fstp dword ptr [edi + 0x4c]
			jne four_16
			fstp st(0)
			fstp st(0)
			fstp st(0)
		}
	}
	else
	{
		__asm
		{
			mov edi, to
			mov ebx, from
			movsx ecx, word ptr count
		one_sample:
			fld dword ptr [ebx]
			mov edx, filter
			mov esi, edi
			sub esi, 4
			movsx eax, word ptr order
		term:
			fld dword ptr [edx]
			fmul dword ptr [esi]
			add edx, 4
			sub esi, 4
			dec eax
			fsubp st(1), st
			jne term
			add ebx, 4
			fstp dword ptr [edi]
			add edi, 4
			dec ecx
			jne one_sample
			movsx eax, word ptr save
			cmp eax, 0
			je done
			movsx ecx, word ptr order
			mov edx, to
			movsx eax, word ptr count
			lea esi, [edx + eax*4]
			mov edi, history
		save_one:
			sub esi, 4
			mov eax, [esi]
			mov [edi], eax
			add edi, 4
			dec ecx
			jne save_one
		}
	}
done:
	;
}

// @asm 0x342d86
int prvLibFirFilter(float *to, const float *from, const float *filter, float *history, word count, word order)
{
	float work[0x410];
	int samples, quads, taps;
	int i, j;

	if (g_SupportSSE1())
	{
		samples = count;
		quads = count / 4;
		taps = order;
		for (i = 0; i < taps; i++)
			work[i] = history[taps - 1 - i];
		memcpy(work + taps, from, samples * sizeof(float));
		if (order == 10)
		{
			__asm
			{
			mov esi, filter
			movss xmm0, [esi + 0x14]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 0x18]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 0x1c]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0x20]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x24]
			shufps xmm4, xmm4, 0
			lea edx, work
			movsx eax, word ptr order
			lea esi, [edx + eax*4]
			mov edi, to
			sub edi, 0x10
			mov ecx, quads
		front_10:
			movups xmm7, [esi]
			movups xmm6, [edx]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			add edi, 0x10
			add esi, 0x10
			movups xmm5, [edx + 4]
			mulps xmm5, xmm3
			addps xmm7, xmm5
			movups xmm6, [edx + 8]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm5, [edx + 0xc]
			mulps xmm5, xmm1
			addps xmm7, xmm5
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			dec ecx
			movups [edi], xmm7
			jne front_10
			mov esi, filter
			movss xmm0, [esi]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 4]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 8]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0xc]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x10]
			shufps xmm4, xmm4, 0
			lea edx, work
			add edx, 0x14
			mov edi, to
			mov ecx, quads
		back_10:
			movups xmm7, [edi]
			movups xmm6, [edx]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			movups xmm5, [edx + 4]
			mulps xmm5, xmm3
			addps xmm7, xmm5
			movups xmm6, [edx + 8]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm5, [edx + 0xc]
			mulps xmm5, xmm1
			addps xmm7, xmm5
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			movups [edi], xmm7
			add edi, 0x10
			dec ecx
			jne back_10
			}
		}
		else if (order == 16)
		{
			__asm
			{
			mov esi, filter
			movss xmm0, [esi + 0x28]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 0x2c]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 0x30]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0x34]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x38]
			shufps xmm4, xmm4, 0
			movss xmm5, [esi + 0x3c]
			shufps xmm5, xmm5, 0
			lea edx, work
			movsx eax, word ptr order
			lea esi, [edx + eax*4]
			mov edi, to
			sub edi, 0x10
			mov ecx, quads
		front_16:
			movups xmm7, [esi]
			movups xmm6, [edx]
			mulps xmm6, xmm5
			addps xmm7, xmm6
			add edi, 0x10
			add esi, 0x10
			movups xmm6, [edx + 4]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			movups xmm6, [edx + 8]
			mulps xmm6, xmm3
			addps xmm7, xmm6
			movups xmm6, [edx + 0xc]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm1
			addps xmm7, xmm6
			movups xmm6, [edx + 0x14]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			dec ecx
			movups [edi], xmm7
			jne front_16
			mov esi, filter
			movss xmm0, [esi + 0x14]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 0x18]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 0x1c]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0x20]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x24]
			shufps xmm4, xmm4, 0
			lea edx, work
			add edx, 0x18
			mov edi, to
			mov ecx, quads
		middle_16:
			movups xmm7, [edi]
			movups xmm6, [edx]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			movups xmm5, [edx + 4]
			mulps xmm5, xmm3
			addps xmm7, xmm5
			movups xmm6, [edx + 8]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm5, [edx + 0xc]
			mulps xmm5, xmm1
			addps xmm7, xmm5
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			movups [edi], xmm7
			add edi, 0x10
			dec ecx
			jne middle_16
			mov esi, filter
			movss xmm0, [esi]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 4]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 8]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0xc]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x10]
			shufps xmm4, xmm4, 0
			lea edx, work
			add edx, 0x2c
			mov edi, to
			mov ecx, quads
		back_16:
			movups xmm7, [edi]
			movups xmm6, [edx]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			movups xmm5, [edx + 4]
			mulps xmm5, xmm3
			addps xmm7, xmm5
			movups xmm6, [edx + 8]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm5, [edx + 0xc]
			mulps xmm5, xmm1
			addps xmm7, xmm5
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			movups [edi], xmm7
			add edi, 0x10
			dec ecx
			jne back_16
			}
		}
		else
		{
			__asm
			{
			movsx eax, word ptr order
			mov edx, filter
			lea ebx, [edx + eax*4 - 4]
			lea edx, work
			lea esi, [edx + eax*4]
			mov edi, to
			sub edi, 0x10
			mov ecx, quads
		two_blocks:
			movups xmm7, [esi]
			movups xmm6, [edx]
			movss xmm0, [ebx]
			shufps xmm0, xmm0, 0
			mulps xmm6, xmm0
			add edi, 0x10
			add esi, 0x10
			addps xmm7, xmm6
			sub ebx, 4
			add edx, 0x10
			dec ecx
			movups [edi], xmm7
			jne two_blocks
			}
		}
	}
	else
	{
		float sum;

		taps = order;
		for (i = 0; i < taps; i++)
			work[i] = history[taps - 1 - i];
		samples = count;
		if (taps + samples <= 0x410)
			memcpy(work + taps, from, samples * sizeof(float));
		for (i = 0; i < samples; i++)
		{
			sum = work[taps + i];
			for (j = 0; j < taps; j++)
				sum += filter[j] * work[taps + i - 1 - j];
			to[i] = sum;
		}
	}
	for (i = 0; i < taps; i++)
		history[i] = work[samples + taps - 1 - i];
	return 0;
}
