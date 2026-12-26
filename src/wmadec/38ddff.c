// Writes the samples of a block: the overlap is multiplied by a window from a table, 16 samples at a time.
// Returns 1 if the block does not fit this way, the general function takes over then.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

#define PUT_SAMPLE \
		sample = round_float(value); \
		if (sample < -32768) \
			sample = -32768; \
		else if (sample > 32767) \
			sample = 32767; \
		*out = (short)sample;

#define FADE_IN \
	{ \
		old = (signs >> 15) & 0xffff0000 | *overlap; \
		signs <<= 1; \
		value = *spectrum++ * *window++ + old; \
		PUT_SAMPLE \
		overlap += channels; \
		out += channels; \
	}

#define FADE_BACK \
	{ \
		old = (signs >> 15) & 0xffff0000 | *overlap; \
		signs <<= 1; \
		value = *--spectrum * *window++ + old; \
		PUT_SAMPLE \
		overlap += channels; \
		out += channels; \
	}

#define TIMES_16(x) x x x x x x x x x x x x x x x x

long __stdcall function_38ddff(s_codec *codec, s_channel *channel, short *to, short *count, dword size)
{
	float *spectrum;
	const float *window;
	word *overlap;
	short *out;
	word *bits;
	long channels, limit, middle, last, position, end;
	long done, left, signs, old, sample, n, blocks, i;
	float value;

	channels = codec->channel_count;
	limit = codec->field_a0;
	middle = codec->field_390;
	last = codec->field_394;
	window = codec->window;
	position = channel->position;
	overlap = (word *)channel->field_48;
	out = to;
	end = *count + position;
	spectrum = channel->spectrum_middle;
	*count = 0;
	done = ((short *)overlap - channel->samples) >> (channels - 1);
	bits = (word *)channel->overlap + ((dword)(done + 15) >> 4);
	left = 16 - (done & 15);
	if (left == 16)
		signs = *bits++;
	else
		signs = bits[-1];
	if (position < limit)
	{
		n = limit < end ? limit : end;
		if (position < n)
		{
			long rest;

			n -= position;
			blocks = n >> 4;
			rest = n & 15;
			*count = (short)(blocks * 16);
			position += blocks * 16;
			for (i = blocks; i > 0; i--)
			{
				signs <<= 16;
				TIMES_16(FADE_IN)
				signs = *bits++;
			}
			left = 16;
			if (rest != 0)
				return 1;
		}
	}
	if (position < middle)
	{
		n = middle < end ? middle : end;
		if (position < n)
		{
			long rest;

			n -= position;
			blocks = n >> 4;
			rest = n & 15;
			*count += (short)(blocks * 16);
			position += blocks * 16;
			for (i = blocks; i > 0; i--)
			{
				signs <<= 16;
				TIMES_16(FADE_BACK)
				signs = *bits++;
			}
			left = 16;
			if (rest != 0)
				return 1;
		}
	}
	if (position < last)
	{
		n = last < end ? last : end;
		if (position < n)
		{
			for (; position < n; position++)
			{
				value = *--spectrum;
				PUT_SAMPLE
				out += channels;
				(*count)++;
			}
		}
	}
	if (left != 0)
		bits[-1] = (word)signs;
	if (codec->channel_count < 2 || (codec->channel_count == 2 && channel == &codec->channels[1]))
		codec->window = window;
	channel->spectrum_middle = spectrum;
	channel->position = (short)position;
	channel->field_48 = (short *)overlap;
	return 0;
}

// four samples of both channels: the spectra times the window, plus the old samples whose top bits stand in mm0
#define FADE_IN_4(n) \
	__asm movups xmm3, xmmword ptr [ebx] \
	__asm movq mm5, mm0 \
	__asm add ebx, 0x10 \
	__asm movaps xmm0, xmm3 \
	__asm psraw mm5, 0xf \
	__asm shufps xmm0, xmm3, 0x50 \
	__asm movd mm2, dword ptr [esi + n * 16] \
	__asm movups xmm4, xmmword ptr [ecx] \
	__asm add ecx, 0x10 \
	__asm punpcklwd mm2, mm5 \
	__asm movaps xmm1, xmm4 \
	__asm pslld mm0, 1 \
	__asm movups xmm2, xmmword ptr [edx] \
	__asm add edx, 0x10 \
	__asm movq mm6, mm0 \
	__asm pslld mm0, 1 \
	__asm unpcklps xmm1, xmm2 \
	__asm psraw mm6, 0xf \
	__asm mulps xmm0, xmm1 \
	__asm movd mm4, dword ptr [esi + n * 16 + 4] \
	__asm cvtps2pi mm1, xmm0 \
	__asm punpcklwd mm4, mm6 \
	__asm shufps xmm0, xmm0, 0xe \
	__asm movq mm7, mm0 \
	__asm pslld mm0, 1 \
	__asm cvtps2pi mm3, xmm0 \
	__asm psraw mm7, 0xf \
	__asm movaps xmm0, xmm3 \
	__asm paddd mm1, mm2 \
	__asm paddd mm3, mm4 \
	__asm shufps xmm0, xmm3, 0xfa \
	__asm packssdw mm1, mm3 \
	__asm movq mm5, mm0 \
	__asm movaps xmm1, xmm4 \
	__asm movq qword ptr [edi + n * 16], mm1 \
	__asm unpckhps xmm1, xmm2 \
	__asm movd mm2, dword ptr [esi + n * 16 + 8] \
	__asm pslld mm0, 1 \
	__asm mulps xmm0, xmm1 \
	__asm movd mm4, dword ptr [esi + n * 16 + 0xc] \
	__asm psraw mm5, 0xf \
	__asm cvtps2pi mm1, xmm0 \
	__asm punpcklwd mm2, mm7 \
	__asm shufps xmm0, xmm0, 0xe \
	__asm punpcklwd mm4, mm5 \
	__asm paddd mm1, mm2 \
	__asm cvtps2pi mm3, xmm0 \
	__asm paddd mm3, mm4 \
	__asm packssdw mm1, mm3 \
	__asm movq qword ptr [edi + n * 16 + 8], mm1

#define FADE_BACK_4(n) \
	__asm movups xmm3, xmmword ptr [ebx] \
	__asm movq mm5, mm0 \
	__asm add ebx, 0x10 \
	__asm movaps xmm0, xmm3 \
	__asm psraw mm5, 0xf \
	__asm shufps xmm0, xmm3, 0x50 \
	__asm movd mm2, dword ptr [esi + n * 16] \
	__asm sub ecx, 0x10 \
	__asm movups xmm4, xmmword ptr [ecx] \
	__asm shufps xmm4, xmm4, 0x1b \
	__asm punpcklwd mm2, mm5 \
	__asm movaps xmm1, xmm4 \
	__asm pslld mm0, 1 \
	__asm sub edx, 0x10 \
	__asm movups xmm2, xmmword ptr [edx] \
	__asm shufps xmm2, xmm2, 0x1b \
	__asm movq mm6, mm0 \
	__asm pslld mm0, 1 \
	__asm unpcklps xmm1, xmm2 \
	__asm psraw mm6, 0xf \
	__asm mulps xmm0, xmm1 \
	__asm movd mm4, dword ptr [esi + n * 16 + 4] \
	__asm cvtps2pi mm1, xmm0 \
	__asm punpcklwd mm4, mm6 \
	__asm shufps xmm0, xmm0, 0xe \
	__asm movq mm7, mm0 \
	__asm pslld mm0, 1 \
	__asm cvtps2pi mm3, xmm0 \
	__asm psraw mm7, 0xf \
	__asm movaps xmm0, xmm3 \
	__asm paddd mm1, mm2 \
	__asm paddd mm3, mm4 \
	__asm shufps xmm0, xmm3, 0xfa \
	__asm packssdw mm1, mm3 \
	__asm movq mm5, mm0 \
	__asm movaps xmm1, xmm4 \
	__asm movq qword ptr [edi + n * 16], mm1 \
	__asm unpckhps xmm1, xmm2 \
	__asm movd mm2, dword ptr [esi + n * 16 + 8] \
	__asm pslld mm0, 1 \
	__asm mulps xmm0, xmm1 \
	__asm movd mm4, dword ptr [esi + n * 16 + 0xc] \
	__asm psraw mm5, 0xf \
	__asm cvtps2pi mm1, xmm0 \
	__asm punpcklwd mm2, mm7 \
	__asm shufps xmm0, xmm0, 0xe \
	__asm punpcklwd mm4, mm5 \
	__asm paddd mm1, mm2 \
	__asm cvtps2pi mm3, xmm0 \
	__asm paddd mm3, mm4 \
	__asm packssdw mm1, mm3 \
	__asm movq qword ptr [edi + n * 16 + 8], mm1

// the same for two channels at once; the loops over 16 samples are SSE in inline assembly, the rest is C.
// What does not fit is left to the general function.
// @asm 0x38ea85
long __stdcall function_38ea85(s_codec *codec, short *to, short *count, dword size)
{
	long limit = codec->field_a0;
	long middle = codec->field_390;
	long last = codec->field_394;
	const float *window = codec->window;
	float *left = codec->channels[0].spectrum_middle;
	long position = codec->channels[0].position;
	float *right = codec->channels[1].spectrum_middle;
	short *out = to;
	long channels = codec->channel_count;
	long end = *count + position;
	short *overlap = codec->channels[0].field_48;
	word *left_bits, *right_bits;
	dword left_signs, right_signs;
	const float *save;
	float value;
	long done, room, i, sample, n;

	*count = 0;
	done = (overlap - codec->channels[0].samples) >> (channels - 1);
	left_bits = (word *)codec->channels[0].overlap + ((dword)(done + 15) >> 4);
	room = 16 - (done & 15);
	if (room == 16)
		left_signs = *left_bits++;
	else
		left_signs = left_bits[-1];
	done = (overlap + 1 - codec->channels[1].samples) >> (channels - 1);
	right_bits = (word *)codec->channels[1].overlap + ((dword)(done + 15) >> 4);
	if (16 - (done & 15) == 16)
		right_signs = *right_bits++;
	else
		right_signs = right_bits[-1];
	if (position < limit)
	{
		n = limit < end ? limit : end;
		if (position < n)
		{
			long blocks, rest;

			blocks = (n - position) >> 4;
			rest = (n - position) & 15;
			*count = (short)(blocks * 16);
			position += blocks * 16;
			__asm
			{
				mov ebx, window
				mov ecx, left
				mov edx, right
				mov esi, overlap
				mov edi, out
				movd mm0, left_signs
				movd mm1, right_signs
				mov eax, blocks
			fade_in:
				punpcklwd mm0, mm1
			}
			FADE_IN_4(0)
			FADE_IN_4(1)
			FADE_IN_4(2)
			FADE_IN_4(3)
			__asm
			{
				add esi, 64
				add edi, 64
				mov save, ebx
				mov ebx, left_bits
				movd mm0, [ebx]
				pslld mm0, 16
				psrld mm0, 16
				add ebx, 2
				mov left_bits, ebx
				mov ebx, right_bits
				movd mm1, [ebx]
				pslld mm1, 16
				psrld mm1, 16
				add ebx, 2
				mov right_bits, ebx
				mov ebx, save
				dec eax
				jne fade_in
				mov overlap, esi
				mov out, edi
				mov window, ebx
				mov left, ecx
				mov right, edx
				movd left_signs, mm0
				movd right_signs, mm1
			}
			room = 16;
			if (rest != 0)
				goto general;
		}
	}
	if (position < middle)
	{
		n = middle < end ? middle : end;
		if (position < n)
		{
			long blocks, rest;

			blocks = (n - position) >> 4;
			rest = (n - position) & 15;
			*count += (short)(blocks * 16);
			position += blocks * 16;
			__asm
			{
				mov ebx, window
				mov ecx, left
				mov edx, right
				mov esi, overlap
				mov edi, out
				movd mm0, left_signs
				movd mm1, right_signs
				mov eax, blocks
			fade_back:
				punpcklwd mm0, mm1
			}
			FADE_BACK_4(0)
			FADE_BACK_4(1)
			FADE_BACK_4(2)
			FADE_BACK_4(3)
			__asm
			{
				add esi, 64
				add edi, 64
				mov save, ebx
				mov ebx, left_bits
				movd mm0, [ebx]
				pslld mm0, 16
				psrld mm0, 16
				add ebx, 2
				mov left_bits, ebx
				mov ebx, right_bits
				movd mm1, [ebx]
				pslld mm1, 16
				psrld mm1, 16
				add ebx, 2
				mov right_bits, ebx
				mov ebx, save
				dec eax
				jne fade_back
				mov overlap, esi
				mov out, edi
				mov window, ebx
				mov left, ecx
				mov right, edx
				movd left_signs, mm0
				movd right_signs, mm1
			}
			room = 16;
			if (rest != 0)
			{
			general:
				codec->field_3f8 = function_38ca0c;
				return function_38ca0c(codec, to, count, size);
			}
		}
	}
	if (position < last)
	{
		long blocks, rest;

		n = last < end ? last : end;
		blocks = (n - position) >> 2;
		*count += (short)(blocks * 4);
		rest = (n - position) & 3;
		position += blocks * 4;
		if (blocks != 0)
		{
			__asm
			{
				mov eax, blocks
				mov ecx, left
				mov edx, right
				mov edi, out
			copy:
				sub ecx, 16
				movups xmm4, xmmword ptr [ecx]
				sub edx, 16
				movups xmm2, xmmword ptr [edx]
				cvtps2pi mm0, xmm4
				cvtps2pi mm1, xmm2
				shufps xmm4, xmm4, 0x0e
				shufps xmm2, xmm2, 0x0e
				cvtps2pi mm2, xmm4
				cvtps2pi mm3, xmm2
				packssdw mm2, mm3
				pshufw mm2, mm2, 0x8d
				packssdw mm0, mm1
				pshufw mm0, mm0, 0x8d
				movq qword ptr [edi], mm2
				movq qword ptr [edi + 8], mm0
				add edi, 16
				dec eax
				jne copy
				mov left, ecx
				mov right, edx
				mov out, edi
			}
		}
		if (rest != 0)
		{
			__asm emms
			for (i = rest; i > 0; i--)
			{
				value = *--left;
				sample = round_float(value);
				if (sample < -32768)
					sample = -32768;
				else if (sample > 32767)
					sample = 32767;
				out[0] = (short)sample;
				value = *--right;
				sample = round_float(value);
				if (sample < -32768)
					sample = -32768;
				else if (sample > 32767)
					sample = 32767;
				out[1] = (short)sample;
				out += channels;
				(*count)++;
				position++;
			}
		}
	}
	__asm emms
	if (room != 0)
		left_bits[-1] = (word)left_signs;
	codec->channels[0].spectrum_middle = left;
	codec->channels[0].position = (short)position;
	codec->channels[0].field_48 = overlap;
	if (room != 0)
		right_bits[-1] = (word)right_signs;
	codec->channels[1].spectrum_middle = right;
	codec->channels[1].position = (short)position;
	codec->channels[1].field_48 = overlap + 1;
	codec->window = window;
	return 0;
}
