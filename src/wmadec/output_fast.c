// The same as channel_write_samples, 16 samples at a time, for a stereo stream with SSE: begin with write_samples_16 and
// stereo_write_samples_16. The window comes from a table here. As in the original the oscillators of s_channel::fade are not
// moved along: if write_samples takes over in the middle of a window, it begins that window again.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

// Rounds `value` and cuts it to 16 bits.
#define PUT_SAMPLE \
		sample = round_float(value); \
		if (sample < -32768) \
			sample = -32768; \
		else if (sample > 32767) \
			sample = 32767; \
		*out = (short)sample;

// One sample where the blocks overlap: the output upwards, up to the middle of the block ...
#define FADE_IN \
	{ \
		old = (signs >> 15) & 0xffff0000 | *overlap; \
		signs <<= 1; \
		value = *spectrum++ * *window++ + old; \
		PUT_SAMPLE \
		overlap += channels; \
		out += channels; \
	}

// ... and downwards from there on.
#define FADE_BACK \
	{ \
		old = (signs >> 15) & 0xffff0000 | *overlap; \
		signs <<= 1; \
		value = *--spectrum * *window++ + old; \
		PUT_SAMPLE \
		overlap += channels; \
		out += channels; \
	}

// The same as channel_write_samples, but with a window from a table, and only 16 samples at a time where the blocks overlap.
// Returns 1 if another number is wanted, and `count` is a multiple of 16 then; the caller begins again with write_samples. As in
// the original that is 0 if fewer than 16 are wanted, which looks as if the block had no more samples.
// @retail 0x38ddff
long __stdcall channel_write_samples_16(s_codec *codec, s_channel *channel, short *to, short *count, dword size)
{
	float *spectrum;
	const float *window;
	word *overlap;
	short *out;
	word *bits;
	long channels, half, rise_end, fall_begin, position, end;
	long done, left, signs, old, sample, n, blocks, i;
	float value;

	channels = codec->channel_count;
	half = codec->half_block;
	rise_end = codec->rise_end;
	fall_begin = codec->fall_begin;
	window = codec->rising_window;
	position = channel->position;
	overlap = (word *)channel->overlap_next;
	out = to;
	end = *count + position;
	spectrum = channel->output_next;
	*count = 0;
	// where the signs of the overlap are: 16 in each word, the first one highest
	done = ((short *)overlap - channel->overlap) >> (channels - 1);
	bits = (word *)channel->overlap_signs + ((dword)(done + 15) >> 4);
	left = 16 - (done & 15);
	if (left == 16)
		signs = *bits++;
	else
		signs = bits[-1];
	if (position < half)
	{
		n = half < end ? half : end;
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
	if (position < rise_end)
	{
		n = rise_end < end ? rise_end : end;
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
	if (position < fall_begin)
	{
		n = fall_begin < end ? fall_begin : end;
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
		codec->rising_window = window;
	channel->output_next = spectrum;
	channel->position = (short)position;
	channel->overlap_next = (short *)overlap;
	return 0;
}

// Four samples of both channels: the output times the window, plus the overlap, whose signs stand in mm0. Registers: ebx the
// window, ecx and edx the output of the channels (upwards), esi the overlap, edi the samples that come out.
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

// The same with the output of the channels downwards.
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

// The same for both channels at once, four samples at a time with SSE. If the number is no multiple of 16 where the blocks
// overlap, write_samples takes over from then on. As in the original two things would go wrong in that case: with less than 16
// samples the loop would not end, because it counts down from 0, and there is no `emms` before the floating-point code of
// write_samples.
// @asm 0x38ea85
// @retail 0x38ea85
long __stdcall stereo_write_samples_16(s_codec *codec, short *to, short *count, dword size)
{
	long half = codec->half_block;
	long rise_end = codec->rise_end;
	long fall_begin = codec->fall_begin;
	const float *window = codec->rising_window;
	float *left = codec->channels[0].output_next;
	long position = codec->channels[0].position;
	float *right = codec->channels[1].output_next;
	short *out = to;
	long channels = codec->channel_count;
	long end = *count + position;
	short *overlap = codec->channels[0].overlap_next;
	word *left_bits, *right_bits;
	dword left_signs, right_signs;
	const float *save;
	float value;
	long done, room, i, sample, n;

	*count = 0;
	done = (overlap - codec->channels[0].overlap) >> (channels - 1);
	left_bits = (word *)codec->channels[0].overlap_signs + ((dword)(done + 15) >> 4);
	room = 16 - (done & 15);
	if (room == 16)
		left_signs = *left_bits++;
	else
		left_signs = left_bits[-1];
	done = (overlap + 1 - codec->channels[1].overlap) >> (channels - 1);
	right_bits = (word *)codec->channels[1].overlap_signs + ((dword)(done + 15) >> 4);
	if (16 - (done & 15) == 16)
		right_signs = *right_bits++;
	else
		right_signs = right_bits[-1];
	if (position < half)
	{
		n = half < end ? half : end;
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
	if (position < rise_end)
	{
		n = rise_end < end ? rise_end : end;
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
				codec->write_samples = write_samples;
				return write_samples(codec, to, count, size);
			}
		}
	}
	if (position < fall_begin)
	{
		long blocks, rest;

		n = fall_begin < end ? fall_begin : end;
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
			copy:                                         // four samples of each channel, downwards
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
	codec->channels[0].output_next = left;
	codec->channels[0].position = (short)position;
	codec->channels[0].overlap_next = overlap;
	if (room != 0)
		right_bits[-1] = (word)right_signs;
	codec->channels[1].output_next = right;
	codec->channels[1].position = (short)position;
	codec->channels[1].overlap_next = overlap + 1;
	codec->rising_window = window;
	return 0;
}

// Writes the samples of all channels with channel_write_samples_16. If the number does not fit that, write_samples takes over
// from then on. Returns 0.
// @retail 0x38f400
long __stdcall write_samples_16(s_codec *codec, short *to, short *count, dword size)
{
	long result;
	long i;

	for (i = 0; i < codec->channel_count; i++)
	{
		result = channel_write_samples_16(codec, &codec->channels[i], to + i, count, size);
		if (result != 0)
		{
			codec->write_samples = write_samples;
			return write_samples(codec, to, count, size);
		}
	}
	return result;
}
