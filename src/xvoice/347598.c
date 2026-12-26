// Speech codec "wmav": decoding a superframe without playing it, synthesis of a superframe, vector helpers, and reading numbers from the bit stream.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);

HRESULT prvFakeExcDecSpSuperframe(s_wmav_decoder *decoder, const byte *data, int position, dword size, dword *end, dword *left, dword *samples);
HRESULT prvExcDecSpSuperframe(s_wmav_decoder *decoder);
HRESULT prvGetSpeechPCM(s_wmav_decoder *decoder, short *out, dword size, dword *written);

// takes the bits of a superframe from the packet and finds out how many it has
HRESULT prvFakeSpeechDecoder(s_wmav_decoder *decoder, const byte *data, dword *position, int size, dword *samples)
{
	int count = size - *position;
	int start = decoder->field_94;
	HRESULT result;
	dword end, left;

	if (count >= (int)(decoder->field_90 * 8 - start))
		count = decoder->field_90 * 8 - start;
	prvMoveBits(data, *position, decoder->field_8c, decoder->field_94, count);
	decoder->field_94 += count;
	result = prvFakeExcDecSpSuperframe(decoder, decoder->field_8c, 0, decoder->field_94, &end, &left, samples);
	decoder->field_268 = 0;
	if (result == WMAV_OK)
	{
		*position += end - start;
		decoder->field_94 = left;
		decoder->field_268 = 1;
		return WMAV_OK;
	}
	if (result == WMAV_NEED_DATA)
	{
		*samples = 0;
		*position = size;
		return WMAV_NEED_DATA;
	}
	return WMAV_FAIL;
}

HRESULT prvSpSuperframeSynthesis(s_wmav_decoder *decoder, short *out, dword size, dword *written)
{
	if (decoder == 0 || out == 0 || written == 0)
		return WMAV_FAIL;
	*written = 0;
	if (decoder->field_26c == 0)
	{
		if (decoder->field_268 == 1)
		{
			decoder->field_98 = 0;
			if (prvExcDecSpSuperframe(decoder) != WMAV_OK)
				return WMAV_FAIL;
			decoder->field_94 -= decoder->field_98;
		}
	}
	if (decoder->field_26c > 0)
	{
		if (prvGetSpeechPCM(decoder, out, size, written) == WMAV_FAIL)
			return WMAV_FAIL;
	}
	return WMAV_OK;
}

HRESULT prvGetSpeechPCMOutput(s_wmav_decoder *decoder, dword samples, short *out, dword *written)
{
	return prvSpSuperframeSynthesis(decoder, out, decoder->field_8 * samples, written);
}

// sum of products
// @asm 0x3476eb
float x_corr_float(const float *a, const float *b, short count)
{
	__asm
	{
		movsx ecx, count
		cmp ecx, 4
		mov esi, a
		mov edi, b
		jg many
		fldz
		jmp rest
	many:
		fld dword ptr [esi + ecx*4 - 4]
		fmul dword ptr [edi + ecx*4 - 4]
		fld dword ptr [esi + ecx*4 - 8]
		fmul dword ptr [edi + ecx*4 - 8]
		fld dword ptr [esi + ecx*4 - 12]
		fmul dword ptr [edi + ecx*4 - 12]
		fld dword ptr [esi + ecx*4 - 16]
		fmul dword ptr [edi + ecx*4 - 16]
		fld dword ptr [esi + ecx*4 - 20]
		fmul dword ptr [edi + ecx*4 - 20]
		sub ecx, 5
		cmp ecx, 2
		jle sums
	three:
		fld dword ptr [esi + ecx*4 - 4]
		fxch st(2)
		faddp st(5), st
		fxch st(1)
		fmul dword ptr [edi + ecx*4 - 4]
		fld dword ptr [esi + ecx*4 - 8]
		fxch st(2)
		faddp st(4), st
		fxch st(1)
		fmul dword ptr [edi + ecx*4 - 8]
		fld dword ptr [esi + ecx*4 - 12]
		fxch st(2)
		faddp st(3), st
		fxch st(1)
		fmul dword ptr [edi + ecx*4 - 12]
		sub ecx, 3
		cmp ecx, 2
		jg three
	sums:
		fxch st(3)
		faddp st(4), st
		faddp st(1), st
		fxch st(1)
		faddp st(2), st
		faddp st(1), st
	rest:
		cmp ecx, 0
		jle done
		jmp first
	one:
		faddp st(1), st
	first:
		fld dword ptr [esi + ecx*4 - 4]
		fmul dword ptr [edi + ecx*4 - 4]
		dec ecx
		jne one
		faddp st(1), st
	done:
	}
}

void float_copy_WMSP(const float *from, float *to, short count)
{
	memcpy(to, from, count * sizeof(float));
}

void float_add(const float *a, const float *b, float *out, word count)
{
	word i;

	for (i = count; i != 0; i--)
		*out++ = *a++ + *b++;
}

void short_preset(short *to, short value, word count)
{
	word i;

	for (i = count; i != 0; i--)
		*to++ = value;
}

void float_preset(float *to, float value, word count)
{
	word i;

	for (i = count; i != 0; i--)
		*to++ = value;
}

// how many bits a number below the value needs
word prvIntLog2(dword value)
{
	word bits = 1;
	dword power;

	if (value <= 1)
		return 0;
	power = 1;
	do
	{
		power <<= 1;
		if (power >= value)
			break;
		bits++;
	} while (bits < 32);
	return bits;
}

float _Stof(const float *a, const float *b, short count)
{
	float sum = x_corr_float(a, b, count);

	return sum;
}

dword prvExtractBits(const byte *from, int position, int count)
{
	const byte *at;
	int bit, i;
	dword value;

	if (count > 32)
		count = 32;
	bit = position & 7;
	at = from + (position >> 3);
	value = 0;
	for (i = count - 1; i >= 0; i--)
	{
		value = value << 1 | ((1 << (7 - bit)) & *at) >> (7 - bit);
		bit++;
		if (bit >= 8)
		{
			bit = 0;
			at++;
		}
	}
	return value;
}

// follows a code tree: a leaf has its top bit set, a node the width of the next step and the distance to its children
HRESULT prvVarBitModeDec(const word *tree, short depth, word *out, const byte *data, int *position, int size)
{
	short width = 2;
	const word *node = tree;
	short left = depth;
	word value;

	do
	{
		int next = *position + width;

		if (size >= next)
		{
			node += (short)prvExtractBits(data, *position, width);
			*position = next;
			value = *node;
			if (value & 0x8000)
				break;
			width = (value >> 12) & 7;
			node += value & 0xfff;
			left--;
		}
		else
			return WMAV_NEED_DATA;
	} while (left > 0);
	*out = value & 0xfff;
	return WMAV_OK;
}

HRESULT prvExtractVectorBits(const byte *data, int *position, int size, short *out, int low, int high, short count)
{
	short range = high - low + 1;
	short power = 1;
	short width = 0;
	short i;

	while (power < range)
	{
		power += power;
		width++;
	}
	if (*position + count * width > size)
		return WMAV_NEED_DATA;
	for (i = 0; i < count; i++)
	{
		*out++ = (short)(prvExtractBits(data, *position, width) + low);
		*position += width;
	}
	return WMAV_OK;
}
