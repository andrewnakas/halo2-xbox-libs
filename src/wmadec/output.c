// Hands out the samples of a block, and lets it overlap with the block before: begin with block_finish, then codec_take_samples
// and channel_save_overlap.
// @flags /O1 /Oi /Ob1
// @symbol _memmove 0x320890
#include "wmadec_lib.h"

void *__cdecl memmove(void *, const void *, unsigned int);

// Decides how much is not heard at the beginning of a stream: the first block, or two frames if all channels are coded in it
// but have only zeros. A block that takes over old exponents or filters does not count as silent.
// @retail 0x38c440
void __stdcall codec_drop_first_samples(s_codec *codec)
{
	long is_silent = 1;
	long i;

	if (codec->this_frame.has_exponents[0] == 0)
		is_silent = 0;
	for (i = 0; i < codec->channel_count; i++)
	{
		if (codec->channels[i].is_coded == 0)
			is_silent = 0;
	}
	if (is_silent)
	{
		for (i = 0; i < codec->channel_count; i++)
		{
			if (codec->channels[i].has_values != 0)
				is_silent = 0;
		}
	}
	codec->field_4c = 0;
	if (is_silent)
		codec->samples_to_drop = codec->double_frame;
	else
	{
		codec->samples_to_drop = codec->block_size;
		codec->field_4c = 1;
	}
}

// Takes samples that are not to be heard off the beginning of the output. As in the original it moves half as much as it
// should: the caller gives the number of channels for `size`, but a sample has two bytes.
// @retail 0x38c4c0
void __stdcall drop_samples(s_codec *codec, word *count, word size, byte *to)
{
	if (*count > codec->samples_to_drop)
	{
		memmove(to, to + codec->samples_to_drop * size, (*count - codec->samples_to_drop) * size);
		*count -= (word)codec->samples_to_drop;
		codec->samples_to_drop = 0;
	}
	else
	{
		codec->samples_to_drop -= *count;
		*count = 0;
	}
}

// Notes in has_values whether one of the values is not 0. Only at the beginning of a stream (k_codec_first_block), else it notes
// 0.
// @retail 0x38c519
void __stdcall channel_look_for_values(short *values, long count, s_channel *channel, dword status)
{
	long i;

	channel->has_values = 0;
	if (status == k_codec_first_block && channel->is_coded && values != 0)
	{
		for (i = 0; i < count; i++)
		{
			if (values[i] != 0)
			{
				channel->has_values = 1;
				break;
			}
		}
	}
}

// The same for the spectrum.
// @retail 0x38c557
void __stdcall channel_look_for_lines(float *spectrum, long count, s_channel *channel, dword status)
{
	long *values = (long *)spectrum;
	long i;

	channel->has_values = 0;
	if (status == k_codec_first_block && channel->is_coded && values != 0)
	{
		for (i = 0; i < count; i++)
		{
			if (values[i] != 0)
			{
				channel->has_values = 1;
				break;
			}
		}
	}
}

// Makes the samples of a decoded block ready to be taken; `count` gets their number for each channel. Moves on past those that
// are not to be heard, and turns the oscillators of the window by as much: by the whole window or half of it, other parts do
// not come up.
// @retail 0x38c773
void __stdcall block_finish(s_codec *codec, word *count)
{
	s_channel *channel;
	short i;
	long n, position, end, limit, moved;
	word dropped, left;
	long is_partial;
	float a, b, sine, cosine, x, y;

	for (i = 0; i < codec->channel_count; i++)
	{
		channel = &codec->channels[i];
		channel->output_next = channel->output + codec->block_samples / 2;
		channel->position = 0;
		channel->overlap_next = channel->overlap;
	}
	*count = (word)codec->block_size;
	n = codec->size - codec->previous_size;
	if (n > 0)
	{
		*count -= (word)(n >> 1);
		for (i = 0; i < codec->channel_count; i++)
		{
			channel = &codec->channels[i];
			channel->output_next += n >> 1;
			channel->position += (short)(n >> 1);
		}
	}
	n = codec->size - codec->next_size;
	if (n > 0)
		*count += (word)(n >> 1);
	if (codec->status == k_codec_first_block)
		codec_drop_first_samples(codec);
	else if (codec->drops_next_block == 1)
		codec->samples_to_drop = codec->block_size;
	codec->drops_next_block = 0;
	if (codec->samples_to_drop == 0)
		return;
	if (codec->samples_to_drop >= *count)
	{
		dropped = *count;
		*count = 0;
		is_partial = 0;
	}
	else
	{
		dropped = (word)codec->samples_to_drop;
		is_partial = 1;
		*count -= dropped;
	}
	// up to half_block the output is read upwards, then down again: see channel_write_samples
	for (i = 0; i < codec->channel_count; i++)
	{
		channel = &codec->channels[i];
		position = channel->position;
		left = (word)MIN(codec->rise_end - position, dropped);
		end = dropped + position;
		moved = 0;
		if (position < codec->half_block)
		{
			limit = MIN(end, codec->half_block);
			moved = limit - position;
			position += moved;
		}
		if (position < codec->rise_end)
		{
			limit = MIN(end, codec->rise_end);
			limit -= position;
			moved -= limit;
			position += limit;
		}
		if (position < codec->fall_begin)
		{
			limit = MIN(end, codec->fall_begin);
			moved += position - limit;
		}
		channel->output_next += moved;
		channel->overlap_next += left * codec->channel_count;
		channel->position += dropped;
		if (is_partial)
		{
			n = MIN(codec->previous_size, codec->size);
			sine = channel->fade.sine;
			cosine = channel->fade.cosine;
			switch (n / left)                         // the whole window or half of it; for anything else a and b are not set
			{
			case 1:
				a = 1.0f;
				b = 0.0f;
				break;
			case 2:
				a = 0.707106769f;
				b = 0.707106769f;
				break;
			}
			x = a * cosine;
			y = b * sine;
			channel->fade.sine = x + y;
			channel->fade.cosine = b * cosine - a * sine;
			channel->fade.old_sine = x - y;
			channel->fade.old_cosine = b * cosine + a * sine;
		}
	}
	if (is_partial)
	{
		position = codec->channels[0].position;
		if (position < codec->rise_end)
		{
			left = (word)MIN(codec->rise_end - position, dropped);
			codec->rising_window += left;
		}
	}
	codec->samples_to_drop -= dropped;
	if (codec->status == k_codec_first_block)
		codec->status = k_codec_running;
}

// Writes up to `count` samples of one channel, which may be any number: the block fades in over the overlap of the block
// before, with a window from an oscillator, and the rest is copied. `count` gets their number. Returns 0.
// @retail 0x38baf0
long __stdcall channel_write_samples(s_codec *codec, s_channel *channel, short *to, short *count, long unused)
{
	long channels = codec->channel_count;
	long is_changed = 0;
	long half = codec->half_block;
	long rise_end = codec->rise_end;
	long fall_begin = codec->fall_begin;
	float sine = channel->fade.sine;
	float cosine = channel->fade.cosine;
	float old_sine = channel->fade.old_sine;
	float old_cosine = channel->fade.old_cosine;
	float step = channel->fade.step;
	float *spectrum = channel->output_next;
	word *overlap = (word *)channel->overlap_next;
	long position = channel->position;
	short *out = to;
	long end = position + *count;
	float next_sine, next_cosine, value;
	double wide;
	long done, left, signs, high, sample, n;
	short *bits;

	// where the signs of the overlap are: 16 in each word, the first one highest
	*count = 0;
	done = ((short *)overlap - channel->overlap) >> (channels - 1);
	bits = channel->overlap_signs + ((dword)(done + 15) >> 4);
	left = 16 - (done & 15);
	if (left == 16)
		signs = *bits++;
	else
		signs = bits[-1];
	if (position < half)
	{
		n = half < end ? half : end;
		for (; position < n; position++)
		{
			is_changed = 1;
			if (left == 0)
			{
				signs = *bits++;
				left = 16;
			}
			high = signs & 0x8000 ? 0xffff0000 : 0;
			signs <<= 1;
			left--;
			wide = -sine;                         // over a double only for the compiler
			value = (float)wide * *spectrum++ + (*overlap | high);
			sample = round_float(value);
			if (sample < -32768)
				sample = -32768;
			else if (sample > 32767)
				sample = 32767;
			*out = (short)sample;
			overlap += channels;
			out += channels;
			(*count)++;
			next_sine = cosine * step;
			next_sine += old_sine;
			next_cosine = (float)(step * (double)sine);
			next_cosine = old_cosine - next_cosine;
			old_sine = sine;
			sine = next_sine;
			old_cosine = cosine;
			cosine = next_cosine;
		}
	}
	if (position < rise_end)
	{
		n = rise_end < end ? rise_end : end;
		for (; position < n; position++)
		{
			is_changed = 1;
			if (left == 0)
			{
				signs = *bits++;
				left = 16;
			}
			high = signs & 0x8000 ? 0xffff0000 : 0;
			signs <<= 1;
			left--;
			value = (*overlap | high) + sine * *--spectrum;
			sample = round_float(value);
			if (sample < -32768)
				sample = -32768;
			else if (sample > 32767)
				sample = 32767;
			*out = (short)sample;
			overlap += channels;
			out += channels;
			(*count)++;
			next_sine = cosine * step;
			next_sine += old_sine;
			next_cosine = (float)(step * (double)sine);
			next_cosine = old_cosine - next_cosine;
			old_sine = sine;
			sine = next_sine;
			old_cosine = cosine;
			cosine = next_cosine;
		}
	}
	if (position < fall_begin)
	{
		n = fall_begin < end ? fall_begin : end;
		for (; position < n; position++)
		{
			value = *--spectrum;
			sample = round_float(value);
			if (sample < -32768)
				sample = -32768;
			else if (sample > 32767)
				sample = 32767;
			*out = (short)sample;
			out += channels;
			(*count)++;
		}
	}
	if (left != 0)
		bits[-1] = (short)signs;
	if (is_changed)
	{
		channel->fade.sine = sine;
		channel->fade.cosine = cosine;
		channel->fade.old_sine = old_sine;
		channel->fade.old_cosine = old_cosine;
	}
	channel->output_next = spectrum;
	channel->position = (short)position;
	channel->overlap_next = (short *)overlap;
	return 0;
}

// Writes the samples of all channels with channel_write_samples, which can do any number of them. `count` is for each channel, as
// there. Returns 0.
// @retail 0x38ca0c
long __stdcall write_samples(s_codec *codec, short *to, short *count, dword size)
{
	long result;
	long i;

	for (i = 0; i < codec->channel_count; i++)
		result = channel_write_samples(codec, &codec->channels[i], to + i, count, size);
	return result;
}

// Writes up to `count` samples for each channel, as many as fit into `size` bytes and at most 32,767, with the channels
// alternating. `count` gets their number, 0 if the block has no more. Returns 0.
// @retail 0x38ca58
long __stdcall codec_take_samples(s_codec *codec, word *count, short *to, dword size)
{
	dword left = *count;
	dword n;
	short done;

	do
	{
		n = size / 2 / codec->channel_count;
		if (left < n)
			n = left;
		done = (short)n;
		if (n >= 0x7fff)
			done = 0x7fff;
		codec->write_samples(codec, to, &done, 0);
		left -= done;
		if (done == 0)
			break;
		if (codec->samples_to_drop != 0)
			drop_samples(codec, (word *)&done, codec->channel_count, (byte *)to);
	} while (done == 0 && left != 0);
	if (codec->status == k_codec_first_block)
		codec->status = k_codec_running;
	*count = done;
	return 0;
}

// One sample of the overlap: the first half of them runs down through the output, the second half up again. The detour over `wide`
// is only for the compiler.
#define SAVE_1 \
	{ \
		value = *--window; \
		value = (float)(value * (double)*--spectrum); \
		wide = value; \
		value = (float)wide; \
		sample = round_float(value); \
		if (sample < -65536) \
			sample = -65536; \
		else if (sample > 65535) \
			sample = 65535; \
		*to = (short)sample; \
		to += channels; \
		signs = (signs << 1) | ((sample >> 31) & 1); \
	}

#define SAVE_2 \
	{ \
		wide = -*--window; \
		value = (float)wide; \
		value *= *spectrum++; \
		sample = round_float(value); \
		if (sample < -65536) \
			sample = -65536; \
		else if (sample > 65535) \
			sample = 65535; \
		*to = (short)sample; \
		to += channels; \
		signs = (signs << 1) | ((sample >> 31) & 1); \
	}

// Lets the second half of a block fade out and keeps it, for the next block to fade in over it. A value has 17 bits: the lower
// 16 go to `overlap`, the sign to `overlap_signs`. Returns 0.
// @retail 0x38d3c3
long __stdcall channel_save_overlap(s_codec *codec, s_channel *channel, long unused)
{
	long channels = codec->channel_count;
	long signs = 0;                               // the last 16 signs, the newest one lowest
	dword sign_count = 0;
	long end = codec->fall_end;
	long position = channel->position;
	float *spectrum = channel->output_next;
	const float *window = codec->falling_window;
	short *signs_to = channel->overlap_signs;
	short *to = channel->overlap;
	long n = codec->half_block * 3 - position;
	long i, rest, sample;
	float value;
	double wide;

	if (n < 0)
		n = 0;
	rest = n & 15;
	n >>= 4;
	for (i = 0; i < n; i++)
	{
		TIMES_16(SAVE_1)
		position += 16;
		sign_count = 0;
		*signs_to++ = (short)signs;
	}
	// As in the original `rest` grows, so that this would not end. It is always 0 here, because all blocks are multiples of 64.
	for (; rest > 0; rest++, position++)
	{
		SAVE_1
		sign_count++;
		if (sign_count >= 16)
		{
			*signs_to++ = (short)signs;
			sign_count = 0;
		}
	}
	n = end - position;
	if (n < 0)
		n = 0;
	rest = n & 15;
	n >>= 4;
	for (i = n; i > 0; i--)
	{
		TIMES_16(SAVE_2)
		position++;                               // not 16, as in the original; block_finish sets it anew anyway
		sign_count = 0;
		*signs_to++ = (short)signs;
	}
	for (i = rest; i > 0; i--)
	{
		SAVE_2
		sign_count++;
		if (sign_count >= 16)
		{
			*signs_to++ = (short)signs;
			sign_count = 0;
		}
		position++;
	}
	channel->position = (short)position;
	return 0;
}
