// Faster versions of write_samples and channel_write_samples (output.c). Where blocks overlap they do 16 samples at a time and take the
// window from a table. Begin with write_samples_16, for one channel, and stereo_write_samples_16, for two, with SSE. The number of samples
// that is wanted there should be a multiple of 16, as it always is in the game. With another one they hand over to write_samples for the
// rest of the stream, but not without damage: the comments on the three functions say what goes wrong.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

// One sample where the blocks overlap: the value kept from the block before, whose sign is bit 31 of `signs`, plus the output times the
// window. FADE_FORWARD reads the output upward, FADE_BACKWARD downward (see s_channel). The first half of the window is negative.
#define FADE_SAMPLE(output_sample) \
	{ \
		old = (signs >> 15) & 0xffff0000 | *overlap; \
		signs <<= 1; \
		value = output_sample * *window++ + old; \
		PUT_SAMPLE \
		overlap += channels; \
		out += channels; \
	}
#define FADE_FORWARD  FADE_SAMPLE(*output++)
#define FADE_BACKWARD FADE_SAMPLE(*--output)

// Writes up to `count` samples of one channel like channel_write_samples; `count` gets how many were written. Returns 0, or 1 if it cannot
// go on because the number that is wanted of an overlap is no multiple of 16. Then `count` is the number before that place, and nothing is
// noted in `channel`: the caller has to begin again with write_samples, for as many. As in the original this loses sound if a buffer ends
// in an overlap and does not hold a multiple of 16 samples, as those of the game do: the caller gets fewer than it wanted,
// audio_file_decode takes that for the end of the block and asks for the next one, and the decoder, which still has samples of this one,
// takes the stream for damaged and gives up the rest of the payload.
// @retail 0x38ddff
long __stdcall channel_write_samples_16(s_codec *codec, s_channel *channel, short *to, short *count, dword unused)
{
	float *output;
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
	output = channel->output_next;
	*count = 0;
	// where the signs of the overlap are: 16 in each word, the first one highest
	done = ((short *)overlap - channel->overlap) >> (channels - 1);
	bits = (word *)channel->overlap_signs + ((dword)(done + 15) >> 4);
	left = 16 - (done & 15);
	if (left == 16)
		signs = *bits++;
	else
		signs = bits[-1];
	// fading in, the output upward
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
				TIMES_16(FADE_FORWARD)
				signs = *bits++;
			}
			left = 16;
			if (rest != 0)
				return 1;
		}
	}
	// fading in, the output downward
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
				TIMES_16(FADE_BACKWARD)
				signs = *bits++;
			}
			left = 16;
			if (rest != 0)
				return 1;
		}
	}
	// without overlap, the output downward
	if (position < fall_begin)
	{
		n = fall_begin < end ? fall_begin : end;
		if (position < n)
		{
			for (; position < n; position++)
			{
				value = *--output;
				PUT_SAMPLE
				out += channels;
				(*count)++;
			}
		}
	}
	// changes nothing: the loops above use up whole words, so this one is as it was fetched, unlike in channel_write_samples
	if (left != 0)
		bits[-1] = (word)signs;
	// the last channel moves the window on
	if (codec->channel_count < 2 || (codec->channel_count == 2 && channel == &codec->channels[1]))
		codec->rising_window = window;
	channel->output_next = output;
	channel->position = (short)position;
	channel->overlap_next = (short *)overlap;
	return 0;
}

// Load the next four values of one channel's output, read upward or downward (see s_channel). Reading downward also turns their order.
#define LOAD_FORWARD(to, from) \
	__asm movups to, xmmword ptr [from] \
	__asm add from, 0x10
#define LOAD_BACKWARD(to, from) \
	__asm sub from, 0x10 \
	__asm movups to, xmmword ptr [from] \
	__asm shufps to, to, 0x1b

// Four samples of both channels where the blocks overlap: the output times the window, rounded, plus the overlap. LOAD is one of the two above.
// Registers: ebx the window, ecx and edx the output of the left and the right channel, esi the overlap, edi the samples that come out. mm0
// has the signs of the overlap: those of the left channel in its lowest word, those of the right one in the word above it, in each the next
// one highest.
#define FADE_4(n, LOAD) \
	__asm movups xmm3, xmmword ptr [ebx] \
	__asm movq mm5, mm0 \
	__asm add ebx, 0x10 \
	__asm movaps xmm0, xmm3 \
	__asm psraw mm5, 0xf \
	__asm shufps xmm0, xmm3, 0x50 \
	__asm movd mm2, dword ptr [esi + n * 16] \
	LOAD(xmm4, ecx) \
	__asm punpcklwd mm2, mm5 \
	__asm movaps xmm1, xmm4 \
	__asm pslld mm0, 1 \
	LOAD(xmm2, edx) \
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

// The whole loop: 16 samples of both channels, `blocks` times, which must not be 0. First the variables of the function go into the
// registers, and at the end back again. After each round the next 16 signs of each channel are fetched. `label` must be another name for
// each use.
#define FADE_BLOCKS(label, LOAD) \
	__asm mov ebx, window \
	__asm mov ecx, left \
	__asm mov edx, right \
	__asm mov esi, overlap \
	__asm mov edi, out \
	__asm movd mm0, left_signs \
	__asm movd mm1, right_signs \
	__asm mov eax, blocks \
	__asm label: \
	__asm punpcklwd mm0, mm1 \
	FADE_4(0, LOAD) \
	FADE_4(1, LOAD) \
	FADE_4(2, LOAD) \
	FADE_4(3, LOAD) \
	__asm add esi, 64 \
	__asm add edi, 64 \
	__asm mov save, ebx \
	__asm mov ebx, left_bits \
	__asm movd mm0, [ebx] \
	__asm pslld mm0, 16 \
	__asm psrld mm0, 16 \
	__asm add ebx, 2 \
	__asm mov left_bits, ebx \
	__asm mov ebx, right_bits \
	__asm movd mm1, [ebx] \
	__asm pslld mm1, 16 \
	__asm psrld mm1, 16 \
	__asm add ebx, 2 \
	__asm mov right_bits, ebx \
	__asm mov ebx, save \
	__asm dec eax \
	__asm jne label \
	__asm mov overlap, esi \
	__asm mov out, edi \
	__asm mov window, ebx \
	__asm mov left, ecx \
	__asm mov right, edx \
	__asm movd left_signs, mm0 \
	__asm movd right_signs, mm1

// The samples without overlap: four of each channel at a time, `blocks` times, which must not be 0. The output is read downward, so the last of four
// comes first.
#define COPY_FOURS_BACKWARD \
	__asm mov eax, blocks \
	__asm mov ecx, left \
	__asm mov edx, right \
	__asm mov edi, out \
	__asm copy: \
	__asm sub ecx, 16 \
	__asm movups xmm4, xmmword ptr [ecx] \
	__asm sub edx, 16 \
	__asm movups xmm2, xmmword ptr [edx] \
	__asm cvtps2pi mm0, xmm4                  /* mm0: the lower two of the left channel, mm1: of the right one */ \
	__asm cvtps2pi mm1, xmm2 \
	__asm shufps xmm4, xmm4, 0x0e \
	__asm shufps xmm2, xmm2, 0x0e \
	__asm cvtps2pi mm2, xmm4                  /* mm2, mm3: the upper two, which come first in the output */ \
	__asm cvtps2pi mm3, xmm2 \
	__asm packssdw mm2, mm3 \
	__asm pshufw mm2, mm2, 0x8d               /* left, right, left, right, the later two in memory first */ \
	__asm packssdw mm0, mm1 \
	__asm pshufw mm0, mm0, 0x8d \
	__asm movq qword ptr [edi], mm2 \
	__asm movq qword ptr [edi + 8], mm0 \
	__asm add edi, 16 \
	__asm dec eax \
	__asm jne copy \
	__asm mov left, ecx \
	__asm mov right, edx \
	__asm mov out, edi

// Leaves all later calls to write_samples, and has it write the `count` samples of this call once more.
__forceinline long hand_over(s_codec *codec, short *to, short *count, dword unused)
{
	codec->write_samples = write_samples;
	return write_samples(codec, to, count, unused);
}

// Writes up to `count` samples of both channels of a stereo stream to `to`, left and right alternating; `count` gets the number for each.
// SSE does four of each channel at once. If the number that is wanted of an overlap is no multiple of 16, write_samples does the samples
// before that place once more and all later calls. Returns 0. As in the original its loop counts down from 0 if fewer than 16 samples are
// wanted of one half of an overlap, which the game never does, so that it goes on past the end of the buffer until the program crashes.
// As in the original write_samples begins without the `emms` that it needs after the MMX code here: its first loads fail, the window of
// the left channel is not a number then, and the samples of that channel in the overlap come out as -32,768.
// @asm 0x38ea85
// @retail 0x38ea85
long __stdcall stereo_write_samples_16(s_codec *codec, short *to, short *count, dword unused)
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
	long done, room, i, sample, stop;

	// 1. Where the signs of the overlap are, for each channel: 16 in each word, the first one highest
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
	// 2. Fading in: the first half with the output upward, then the second half downward. A rest of fewer than 16 cannot be done here
	if (position < half)
	{
		stop = half < end ? half : end;
		if (position < stop)
		{
			long blocks, rest;

			blocks = (stop - position) >> 4;
			rest = (stop - position) & 15;
			*count = (short)(blocks * 16);
			position += blocks * 16;
			FADE_BLOCKS(fade_in, LOAD_FORWARD)
			room = 16;
			if (rest != 0)
				return hand_over(codec, to, count, unused);
		}
	}
	if (position < rise_end)
	{
		stop = rise_end < end ? rise_end : end;
		if (position < stop)
		{
			long blocks, rest;

			blocks = (stop - position) >> 4;
			rest = (stop - position) & 15;
			*count += (short)(blocks * 16);
			position += blocks * 16;
			FADE_BLOCKS(fade_back, LOAD_BACKWARD)
			room = 16;
			if (rest != 0)
				return hand_over(codec, to, count, unused);
		}
	}
	// 3. Without overlap, the output downward: four samples of each channel at a time, then the rest one by one
	if (position < fall_begin)
	{
		long blocks, rest;

		stop = fall_begin < end ? fall_begin : end;
		blocks = (stop - position) >> 2;
		*count += (short)(blocks * 4);
		rest = (stop - position) & 3;
		position += blocks * 4;
		if (blocks != 0)
		{
			COPY_FOURS_BACKWARD
		}
		if (rest != 0)
		{
			__asm emms
			for (i = rest; i > 0; i--)
			{
				value = *--left;
				ROUND_SAMPLE(-32768, 32767)
				out[0] = (short)sample;
				value = *--right;
				ROUND_SAMPLE(-32768, 32767)
				out[1] = (short)sample;
				out += channels;
				(*count)++;
				position++;
			}
		}
	}
	// 4. Notes how far both channels are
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

// Writes up to `count` samples of each channel to `to`, with the channels alternating; `count` gets their number. If
// channel_write_samples_16 stops before a rest of fewer than 16, write_samples writes the samples up to there once more. `count` then has
// only these; the rest is left for the later calls, which all go to write_samples. Returns 0. As in the original this handover, which the
// game never causes, goes wrong here and in stereo_write_samples_16 if an earlier call has taken a part of the same overlap:
// write_samples has its own place in the window (s_channel::fade), which was not moved along, so that the window begins again in the
// middle of the overlap.
// @retail 0x38f400
long __stdcall write_samples_16(s_codec *codec, short *to, short *count, dword unused)
{
	long result;
	long i;

	for (i = 0; i < codec->channel_count; i++)
	{
		result = channel_write_samples_16(codec, &codec->channels[i], to + i, count, unused);
		if (result != 0)
		{
			codec->write_samples = write_samples;
			return write_samples(codec, to, count, unused);
		}
	}
	return result;
}
