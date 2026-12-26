// Speech codec "wmav": autocorrelation and linear prediction of the encoder, and what the decoder needs to rebuild line spectral
// frequencies, fixed and adaptive code book from their indices.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);
double fabs(double);
#pragma intrinsic(memset, fabs)

int g_SupportSSE1(void);
void short_preset(short *to, short value, short count);
void float_clear_WMSP(float *to, short count);
void prvExtractVectorBits(const byte *data, int *position, int start, word *to, short minimum, short maximum, int count);

extern const float data_430c60[3][16];      // interpolation filters of the adaptive code book

// scale, offset and code book of the interpolation between two superframes
extern const float data_42d54c, data_42d550, data_42d554, data_42d558, data_42d55c, data_42d560, data_42d564, data_42d568;
extern const word data_42d6b8[], data_42deb8[], data_42e6b8[], data_42ebb8[];
extern const word data_42d490;
extern const int data_42d494;
extern const int data_42d498, data_42d49c, data_42d4a0, data_42d4a4, data_42d4a8, data_42d4ac, data_42d4b0, data_42d4dc, data_42d4e0, data_42d4e4;

// multi-stage code books: bits of the indices, stages, entries of each stage, gains and offsets, vectors
// (a, b, c: the parts of 16 coefficients; d, e, f: of the residual of two frames; the linker folded those with equal contents)
extern const word data_c_42d4b4[], data_d_42d4b4[], data_e_42d4b4[], data_f_42d4b4[], data_b_42d4c0[], data_a_42d4cc[], data_42d4e8[], data_42d500[];
extern const int data_c_42d4bc, data_d_42d4bc, data_e_42d4bc, data_f_42d4bc, data_a_42d4d8, data_b_42d4d8, data_42d4fc, data_42d518;
extern const int data_c_42d4b8[], data_d_42d4b8[], data_e_42d4b8[], data_f_42d4b8[], data_b_42d4c4[], data_a_42d4d0[], data_42d4f0[], data_42d508[];
extern const float data_42d51c[], data_42d520[], data_42d524[], data_42d528[], data_42d52c[], data_42d530[], data_42d534[], data_42d540[];
extern const float data_42d56c[], data_42d570[], data_42d574[], data_42d57c[], data_42d584[], data_42d58c[], data_42d594[], data_42d5a4[];
extern const byte data_4365c0[], data_4368c0[], data_436c80[], data_4372c0[], data_4381c0[], data_4387c0[], data_438cc0[], data_4391c0[];

void dspDeqntMSVQ8(float *out, const byte *codebook, int stages, const int *sizes, const word *indices, int order, const float *gains,
	const float *offsets);
void prvDecodeFcbIndex(short code, short tracks, short pulses, short *positions, short *signs);

void dspAutocorrelation(const float *samples, float *correlation, int count, int total, const float *lag_window, const float *window)
{
	float work[0x404];

	if (g_SupportSSE1())
	{
		__asm
		{
			mov ecx, total
			cmp ecx, 0
			jle done
			shr ecx, 2
			mov esi, samples
			lea edi, work
			mov edx, window
			sub edi, 0x10
		window_four:
			movups xmm0, xmmword ptr [esi]
			movups xmm1, xmmword ptr [edx]
			add edi, 0x10
			mulps xmm0, xmm1
			add esi, 0x10
			add edx, 0x10
			dec ecx
			movups xmmword ptr [edi], xmm0
			jne window_four
			fldz
			fst dword ptr [edi + 0x10]
			fst dword ptr [edi + 0x14]
			fstp dword ptr [edi + 0x18]
		}
	}
	else
	{
		__asm
		{
			mov ecx, total
			cmp ecx, 0
			jle done
			dec ecx
			mov esi, samples
			mov edi, window
			lea edx, work
			jmp next_product
		store_product:
			fstp dword ptr [edx + ecx*4 + 4]
		next_product:
			fld dword ptr [esi + ecx*4]
			fmul dword ptr [edi + ecx*4]
			dec ecx
			jge store_product
			fstp dword ptr [edx + ecx*4 + 4]
		}
		work[total] = 0.0f;
		work[total + 1] = 0.0f;
		work[total + 2] = 0.0f;
	}
	if (g_SupportSSE1())
	{
		__asm
		{
			mov eax, count
			mov ecx, eax
			shr ecx, 2
			test eax, 3
			je whole
			add ecx, 1
		whole:
			xor ebx, ebx
			mov edi, correlation
		four_lags:
			xorps xmm7, xmm7
			lea esi, work
			lea edx, [esi + ebx*4]
			mov eax, total
			sub eax, ebx
		next_sample:
			movups xmm0, xmmword ptr [edx]
			movss xmm1, [esi]
			shufps xmm1, xmm1, 0
			mulps xmm0, xmm1
			add edx, 4
			add esi, 4
			dec eax
			addps xmm7, xmm0
			jne next_sample
			movups xmmword ptr [edi], xmm7
			add edi, 0x10
			add ebx, 4
			dec ecx
			jne four_lags
		}
	}
	else
	{
		__asm
		{
			xor ecx, ecx
			mov ebx, total
			dec ebx
			mov edx, correlation
			lea esi, work
			lea edi, work
		one_lag:
			cmp ecx, count
			jge ready
			mov eax, ebx
			fldz
			jmp next_product_x87
		add_product:
			faddp st(1), st
		next_product_x87:
			fld dword ptr [esi + eax*4]
			fmul dword ptr [edi + eax*4]
			dec eax
			jge add_product
			faddp st(1), st
			dec ebx
			add edi, 4
			fstp dword ptr [edx + ecx*4]
			inc ecx
			jmp one_lag
		ready:
		}
	}
	__asm
	{
		mov ecx, count
		cmp ecx, 0
		jle done
		dec ecx
		mov esi, correlation
		mov edi, lag_window
		jmp next_lag
	store_lag:
		fstp dword ptr [esi + ecx*4 + 4]
	next_lag:
		fld dword ptr [esi + ecx*4]
		fmul dword ptr [edi + ecx*4]
		dec ecx
		jge store_lag
		fstp dword ptr [esi + ecx*4 + 4]
	done:
	}
}

float dspDurbin(const float *correlation, float *filter, float *reflection, float *work, int order)
{
	float r[17];
	float products[16];
	float error[17];
	float sum;
	int i, j;

	memset(r, 0, sizeof(r));
	for (i = 0; i < order + 1; i++)
		r[i] = correlation[i];
	error[0] = correlation[0];
	if (error[0] <= 1.0f)
	{
		for (i = 0; i < order; i++)
		{
			filter[i] = work[i];
			reflection[i] = 0.0f;
		}
		return 0.0f;
	}
	reflection[0] = -(correlation[1] / error[0]);
	if (fabs(reflection[0]) >= 1.0)
	{
		for (i = 0; i < order; i++)
		{
			filter[i] = work[i];
			reflection[i] = 0.0f;
		}
		return 0.0f;
	}
	filter[0] = reflection[0];
	error[1] = (float)((1.0f - reflection[0] * reflection[0]) * error[0]);
	for (i = 1; i < order; i++)
	{
		reflection[i] = correlation[i + 1];
		for (j = 0; j < i; j++)
			reflection[i] += filter[i - 1 - j] * correlation[j + 1];
		reflection[i] = -(reflection[i] / error[i]);
		if (fabs(reflection[i]) >= 1.0)
		{
			for (i = 0; i < order; i++)
			{
				filter[i] = work[i];
				reflection[i] = 0.0f;
			}
			return 0.0f;
		}
		filter[i] = reflection[i];
		for (j = 0; j < i; j++)
			products[j] = filter[i - 1 - j] * reflection[i];
		for (j = 0; j < i; j++)
			filter[j] = products[j] + filter[j];
		error[i + 1] = (1.0f - (float)(reflection[i] * reflection[i])) * error[i];
	}
	for (i = 0; i < order; i++)
		work[i] = filter[i];
	sum = r[0];
	for (i = 1; i <= order; i++)
		sum += filter[i - 1] * r[i];
	return sum;
}

HRESULT prvDequantLSP10Indep(const byte *data, int *position, float *lsp)
{
	word indices[4];
	int at = *position;
	short i;

	if (data_42d518 != 4)
		return WMAV_FAIL;
	for (i = 0; i < data_42d518; i++)
	{
		at += data_42d500[i];
		prvExtractVectorBits(data, position, at, &indices[i], 0, (short)(data_42d508[i] - 1), 1);
	}
	dspDeqntMSVQ8(lsp, data_4372c0, data_42d518, data_42d508, indices, 10, data_42d5a4, data_42d594);
	return WMAV_OK;
}

HRESULT prvDequantLSP16Indep(const byte *data, int *position, float *lsp)
{
	word indices[6];
	int at = *position;
	short i;
	int n;

	if (data_a_42d4d8 + data_b_42d4d8 + data_c_42d4bc > 5)
		return WMAV_FAIL;
	for (i = 0; i < data_a_42d4d8; i++)
	{
		at += data_a_42d4cc[i];
		prvExtractVectorBits(data, position, at, &indices[i], 0, (short)(data_a_42d4d0[i] - 1), 1);
	}
	n = data_a_42d4d8;
	for (i = 0; i < data_b_42d4d8; i++)
	{
		at += data_b_42d4c0[i];
		prvExtractVectorBits(data, position, at, &indices[n + i], 0, (short)(data_b_42d4c4[i] - 1), 1);
	}
	n += data_b_42d4d8;
	for (i = 0; i < data_c_42d4bc; i++)
	{
		at += data_c_42d4b4[i];
		prvExtractVectorBits(data, position, at, &indices[n + i], 0, (short)(data_c_42d4b8[i] - 1), 1);
	}
	dspDeqntMSVQ8(lsp, data_436c80, data_a_42d4d8, data_a_42d4d0, indices, data_42d4dc, data_42d58c, data_42d584);
	n = data_a_42d4d8;
	dspDeqntMSVQ8(lsp + data_42d4ac, data_4368c0, data_b_42d4d8, data_b_42d4c4, &indices[n], data_42d4e0, data_42d57c, data_42d574);
	n += data_b_42d4d8;
	dspDeqntMSVQ8(lsp + data_42d4b0, data_4365c0, data_c_42d4bc, data_c_42d4b8, &indices[n], data_42d4e4, data_42d570, data_42d56c);
	return WMAV_OK;
}

HRESULT prvDequantLSP10Resid(const byte *data, int *position, const float *lsp, const float *previous, float *out, float *residual, short kind)
{
	word indices[4];
	int at = *position;
	short i;
	float a, b;

	if (data_42d4fc + 1 != 4)
		return WMAV_FAIL;
	at += data_42d490;
	prvExtractVectorBits(data, position, at, &indices[0], 0, (short)(data_42d494 - 1), 1);
	for (i = 0; i < data_42d4fc; i++)
	{
		at += data_42d4e8[i];
		prvExtractVectorBits(data, position, at, &indices[i + 1], 0, (short)(data_42d4f0[i] - 1), 1);
	}
	for (i = 0; i < 10; i++)
	{
		if (kind == 0)
		{
			a = data_42ebb8[(short)indices[0] * 20 + i] * data_42d564 + (double)data_42d568;
			b = data_42ebb8[(short)indices[0] * 20 + 10 + i] * data_42d564 + (double)data_42d568;
		}
		else
		{
			a = data_42e6b8[(short)indices[0] * 20 + i] * data_42d55c + (double)data_42d560;
			b = data_42e6b8[(short)indices[0] * 20 + 10 + i] * data_42d55c + (double)data_42d560;
		}
		out[i] = (1.0f - a) * lsp[i] + a * previous[i];
		out[i + 10] = (1.0f - b) * lsp[i] + b * previous[i];
	}
	dspDeqntMSVQ8(residual, data_4391c0, data_42d4fc, data_42d4f0, &indices[1], 20, data_42d540, data_42d534);
	return WMAV_OK;
}

HRESULT prvDequantLSP16Resid(const byte *data, int *position, const float *lsp, const float *previous, float *out, float *residual, short kind)
{
	word indices[4];
	int at = *position;
	short i;
	int n;
	float a, b;

	if (data_d_42d4bc + data_e_42d4bc + data_f_42d4bc > 4)
		return WMAV_FAIL;
	n = 1;
	at += data_42d490;
	prvExtractVectorBits(data, position, at, &indices[0], 0, (short)(data_42d494 - 1), 1);
	for (i = 0; i < data_d_42d4bc; i++)
	{
		at += data_d_42d4b4[i];
		prvExtractVectorBits(data, position, at, &indices[n + i], 0, (short)(data_d_42d4b8[i] - 1), 1);
	}
	n += data_d_42d4bc;
	for (i = 0; i < data_e_42d4bc; i++)
	{
		at += data_e_42d4b4[i];
		prvExtractVectorBits(data, position, at, &indices[n + i], 0, (short)(data_e_42d4b8[i] - 1), 1);
	}
	n += data_e_42d4bc;
	for (i = 0; i < data_f_42d4bc; i++)
	{
		at += data_f_42d4b4[i];
		prvExtractVectorBits(data, position, at, &indices[n + i], 0, (short)(data_f_42d4b8[i] - 1), 1);
	}
	for (i = 0; i < 16; i++)
	{
		if (kind == 0)
		{
			a = data_42deb8[(short)indices[0] * 32 + i] * data_42d554 + (double)data_42d558;
			b = data_42deb8[(short)indices[0] * 32 + 16 + i] * data_42d554 + (double)data_42d558;
		}
		else
		{
			a = data_42d6b8[(short)indices[0] * 32 + i] * data_42d54c + (double)data_42d550;
			b = data_42d6b8[(short)indices[0] * 32 + 16 + i] * data_42d54c + (double)data_42d550;
		}
		out[i] = (1.0f - a) * lsp[i] + a * previous[i];
		out[i + 16] = (1.0f - b) * lsp[i] + b * previous[i];
	}
	n = 1;
	dspDeqntMSVQ8(residual, data_438cc0, data_d_42d4bc, data_d_42d4b8, &indices[n], data_42d4a0, data_42d530, data_42d52c);
	n += data_d_42d4bc;
	dspDeqntMSVQ8(residual + data_42d498, data_4387c0, data_e_42d4bc, data_e_42d4b8, &indices[n], data_42d4a4, data_42d528, data_42d524);
	n += data_e_42d4bc;
	dspDeqntMSVQ8(residual + data_42d49c, data_4381c0, data_f_42d4bc, data_f_42d4b8, &indices[n], data_42d4a8, data_42d520, data_42d51c);
	return WMAV_OK;
}

void prvAWExtraPulseFCBDec(short kind, short width, float *out, short index, short start, short pitch, short size, short *next, short fixed)
{
	short used[80];
	short positions[32];
	short count, value, first, i, j, k, tries, at;
	float sign;

	if (start != -255)
		while (start + width - 1 < 0)
			start += pitch;
	if (fixed == 0 && kind == 0)
	{
		count = 32;
		value = 0;
		if (start != -255)
			first = start - 16;
		else
			first = 0;
	}
	else if (fixed == 0 && kind == 1)
	{
		count = 8;
		value = 1;
		if (start != -255)
			first = *next - 4;
		else
			first = 0;
	}
	else
	{
		count = 16;
		value = 0;
		if (start != -255)
			first = start - 8;
		else
			first = 0;
	}
	short_preset(used, 1, size);
	if (start != -255)
	{
		for (i = 0; i < 10; i++)
		{
			for (j = 0; j < width; j++)
				if (start + j >= 0 && start + j < size)
					used[start + j] = value;
			start += pitch;
		}
	}
	memset(positions, 0, sizeof(positions));
	k = 0;
	tries = 0;
	while (k < count && tries < 500)
	{
		tries++;
		at = first;
		while (at < 0)
			at += pitch;
		if (at >= size)
		{
			for (i = 0; i < size && used[i] == 0; i++)
				;
			at = i;
		}
		if (at < size && used[at] != 0)
		{
			positions[k] = at;
			used[at] = 0;
			k++;
		}
		first++;
	}
	at = positions[index / 2];
	sign = index % 2 == 0 ? 1.0f : -1.0f;
	for (; at < size; at += pitch)
		out[at] += sign;
	*next = at - size;
}

void prvAWWinlessFCBDec(short code, short size, float *out)
{
	short a, b, step, sign, count, n;

	float_clear_WMSP(out, size);
	sign = code & 0x200 ? -1 : 1;
	count = code & 0x1ff;
	a = 0;
	b = 1;
	step = 1;
	for (n = 0; n < count;)
	{
		n++;
		if (n % 2 == 0)
		{
			a++;
			b++;
			if (b >= size)
			{
				a = 0;
				step += 2;
				b = step;
				if (b >= size)
				{
					a = 0;
					step = 2;
					b = 2;
				}
			}
		}
	}
	out[a] = sign;
	out[b] = (short)((count % 2 ? -1 : 1) * sign);
}

void prvPulseFCBDec(word pulses, word size, float *out, const short *codes)
{
	short positions[2];
	short signs[2];
	short i;
	short tracks = size / 5;

	float_clear_WMSP(out, size);
	for (i = 0; i < pulses - 5; i++)
	{
		prvDecodeFcbIndex(codes[i], tracks, 2, positions, signs);
		out[i + positions[0] * 5] += signs[0];
		out[i + positions[1] * 5] += signs[1];
	}
	for (i = pulses - 5; i < 5; i++)
	{
		prvDecodeFcbIndex(codes[i], tracks, 1, positions, signs);
		out[i + positions[0] * 5] += signs[0];
	}
}

short prvGenerateRandomNum(word seed, word step, word used)
{
	word x = (seed + step * 1879) % 65535;
	word n = x % 9 * 5 + 6;
	word y = x * 49995 / n;

	return y % (1000 - used);
}

void prvAWFCBDec(short kind, short window, short width, float *out, const short *codes, int extra, short start, short size, short pitch,
	short *next, short fixed)
{
	short i, at, code, sign_bit;
	float sign;

	float_clear_WMSP(out, size);
	if (window != 0)
	{
		code = codes[0];
		if (width == 24)
		{
			for (i = 0; i < 3; i++)
			{
				at = (code & 7) * 3 - i + start + 2;
				code >>= 3;
				sign_bit = code & 1;
				code >>= 1;
				sign = sign_bit == 1 ? -1.0f : 1.0f;
				for (; at < size; at += pitch)
					if (at >= 0)
						out[at] = sign;
			}
		}
		else
		{
			for (i = 0; i < 4; i++)
			{
				at = (code & 3) * 4 - i + start + 3;
				code >>= 2;
				sign_bit = code & 1;
				code >>= 1;
				sign = sign_bit == 1 ? -1.0f : 1.0f;
				for (; at < size; at += pitch)
					if (at >= 0)
						out[at] = sign;
			}
		}
	}
	else
		prvAWWinlessFCBDec(codes[0], size, out);
	if (extra)
		prvAWExtraPulseFCBDec(kind, width, out, codes[1], start, pitch, size, next, fixed);
}

void prvAcbDecoder(float *excitation, word count, float *output, float lag)
{
	short whole = (short)(lag + 0.8f);
	const float *filter;
	short row, i, j, n;

	if (lag < whole - 0.6f)
		row = 1;
	else if (lag < whole - 0.4f)
		row = 0;
	else if (lag < whole - 0.2f)
		row = 2;
	else
	{
		row = -1;
		n = whole < count ? whole : count;
		for (i = 0; i < n; i++)
			output[i] = excitation[i - whole];
		for (; i < count; i++)
			output[i] = output[i - whole];
	}
	if (row != -1)
	{
		filter = data_430c60[row];
		if (g_SupportSSE1())
		{
			__asm
			{
				mov ebx, excitation
				mov ecx, output
				lea edi, [ebx - 4]
				lea edx, [ecx - 4]
				mov esi, filter
				movups xmm0, xmmword ptr [esi]
				movups xmm1, xmmword ptr [esi + 0x10]
				movups xmm2, xmmword ptr [esi + 0x20]
				movups xmm3, xmmword ptr [esi + 0x30]
				mov eax, 0xfffffff9
				movsx ecx, whole
				sub eax, ecx
				lea esi, [ebx + eax*4]
				movsx ecx, count
			next_sample:
				xorps xmm7, xmm7
				movups xmm4, xmmword ptr [esi]
				mulps xmm4, xmm0
				movups xmm5, xmmword ptr [esi + 0x10]
				mulps xmm5, xmm1
				addps xmm7, xmm4
				movups xmm6, xmmword ptr [esi + 0x20]
				mulps xmm6, xmm2
				addps xmm7, xmm5
				add edi, 4
				add edx, 4
				movups xmm4, xmmword ptr [esi + 0x30]
				mulps xmm4, xmm3
				addps xmm7, xmm6
				add esi, 4
				dec ecx
				addps xmm7, xmm4
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 0xe
				addps xmm7, xmm5
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 1
				addps xmm7, xmm5
				movss [edi], xmm7
				movss [edx], xmm7
				jne next_sample
			}
		}
		else
		{
			for (i = 0; i < count; i++)
			{
				excitation[i] = 0.0f;
				for (j = 0; j < 16; j++)
					excitation[i] = (filter[j] * excitation[i - whole - 7 + j]) + excitation[i];
				output[i] = excitation[i];
			}
		}
	}
}

int prvDecodeAcbIndex(short code, const short *limits, float *lag)
{
	int found = 1;
	short quarters = (limits[1] - limits[0]) * 4;
	short halves = (limits[2] - limits[1]) * 2;
	short wholes = limits[3] - limits[2] + 1;

	if (code < quarters)
		*lag = code * 0.25f + limits[0];
	else
	{
		code -= quarters;
		if (code < halves)
			*lag = code * 0.5f + limits[1];
		else
		{
			code -= halves;
			if (code < wholes)
				*lag = (float)(limits[2] + code);
			else
			{
				*lag = limits[3];
				found = 0;
			}
		}
	}
	return found;
}

void prvDecodeFcbIndex(short code, short tracks, short pulses, short *positions, short *signs)
{
	short bits = 0;
	short n = 1;
	short a, b, sign;

	while (n < tracks)
	{
		n *= 2;
		bits++;
	}
	if (pulses == 2)
	{
		b = code & (tracks - 1);
		positions[1] = b;
		a = (code >> bits) & (tracks - 1);
		positions[0] = a;
		sign = code >> (bits * 2) == 1 ? 1 : -1;
		if (a < b)
		{
			signs[0] = sign;
			signs[1] = -sign;
		}
		else
		{
			signs[0] = sign;
			signs[1] = sign;
		}
	}
	else
	{
		positions[0] = code & (tracks - 1);
		signs[0] = code >> bits == 1 ? 1 : -1;
	}
}

void dspDeqntMSVQ8(float *out, const byte *codebook, int stages, const int *sizes, const word *indices, int order, const float *gains,
	const float *offsets)
{
	const byte *vectors;
	short i, j;

	for (i = 0; i < order; i++)
		out[i] = 0.0f;
	vectors = codebook;
	for (i = 0; i < stages; i++)
	{
		if (i > 0)
			vectors += sizes[i - 1] * order;
		for (j = 0; j < order; j++)
			out[j] += vectors[indices[i] * order + j] * gains[i] + offsets[i];
	}
}
