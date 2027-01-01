// Hands out the samples of a block and lets it overlap with its neighbors. Begin with block_finish, which is called when a block has been
// decoded, then codec_take_samples, and channel_save_overlap, which keeps the end of the block for the next one. In which order the
// samples are read from s_channel::output is said at s_channel (wmadec_lib.h).
// @flags /O1 /Oi /Ob1
// @symbol _memmove 0x320890
#include "wmadec_lib.h"

void *__cdecl memmove(void *, const void *, unsigned int);

// Decides how many samples are not heard at the beginning of a stream. It drops two frames if the first block has its own
// weights, all channels count as coded after stereo restoration and none has values. Otherwise it drops one block's worth.
// @retail 0x38c440
void __stdcall codec_drop_first_samples(s_codec *codec)
{
	long is_silent = 1;
	long i;

	if (codec->this_frame.has_own_weights[0] == 0)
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
	codec->single_block_drop = 0;
	if (is_silent)
		codec->samples_to_drop = codec->double_frame;
	else
	{
		codec->samples_to_drop = codec->block_size;
		codec->single_block_drop = 1;
	}
}

// Takes samples that are not to be heard off the beginning of those just written at `to`; `count` is their number for each channel and gets
// what is left. `size` should be the bytes of one sample of all channels. As in the original the only caller gives the number of channels
// for `size` and not the bytes, so that this would move half as many bytes as it should, from half as far; but it is never called, because
// block_finish has passed over such samples already.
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

// Notes in has_values whether one of the values is not 0. It only looks if the channel is coded and `status` is k_codec_first_block,
// else it notes 0.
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

// Notes in has_values whether one of the lines of the spectrum is not 0; -0.0 counts as not 0 too. It only looks if the channel is
// coded and `status` is k_codec_first_block, else it notes 0.
// @retail 0x38c557
void __stdcall channel_look_for_lines(float *spectrum, long count, s_channel *channel, dword status)
{
	long *values = (long *)spectrum;              // compared as integers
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

// Makes the samples of a decoded block ready to be taken: those from rise_begin to before fall_begin, where the block begins to fade out.
// `count` gets their number for each channel. Samples that are not to be heard are dropped first, at the beginning of the stream and after a
// loss: it moves on past them, and if others are left it moves the window on by as much. As in the original the samples that are left can
// get wrong weights if the dropped ones end inside the window: the table (rising_window) is right for up to half of the window, and the
// oscillator (s_channel::fade), which only write_samples uses, for exactly half of it; for a third or less it is turned by two numbers that
// were never set.
// @retail 0x38c773
void __stdcall block_finish(s_codec *codec, word *count)
{
	s_channel *channel;
	short i;
	long n, position, end, limit, moved;
	word dropped, skipped;
	long is_partial;
	float turn_sine, turn_cosine, sine, cosine, x, y;

	// where the samples begin, and how many there are
	for (i = 0; i < codec->channel_count; i++)
	{
		channel = &codec->channels[i];
		channel->output_next = channel->output + codec->block_samples / 2;
		channel->position = 0;
		channel->overlap_next = channel->overlap;
	}
	*count = (word)codec->block_size;
	n = codec->size - codec->previous_size;       // if the block before is smaller this one begins later, by half the difference ...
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
	n = codec->size - codec->next_size;           // ... and if the next one is smaller it lasts longer
	if (n > 0)
		*count += (word)(n >> 1);
	// how many of them are dropped; if the block has fewer than it should drop, the next one drops the rest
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
	// Moves on past `dropped` samples. Up to half_block output_next goes upward, then down again.
	for (i = 0; i < codec->channel_count; i++)
	{
		channel = &codec->channels[i];
		position = channel->position;
		skipped = (word)MIN(codec->rise_end - position, dropped);     // samples of the window among them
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
		channel->overlap_next += skipped * codec->channel_count;
		channel->position += dropped;
		if (is_partial)
		{
			// The oscillator of the window is turned by as much; the whole window is a quarter of a circle. There are only two
			// cases: more than half of the window counts as all of it, more than a third as half of it. For a third or less the
			// sine and the cosine of the turn are not set.
			n = MIN(codec->previous_size, codec->size);
			sine = channel->fade.sine;
			cosine = channel->fade.cosine;
			switch (n / skipped)
			{
			case 1:
				turn_sine = 1.0f;
				turn_cosine = 0.0f;
				break;
			case 2:
				turn_sine = 0.707106769f;
				turn_cosine = 0.707106769f;
				break;
			}
			x = turn_sine * cosine;
			y = turn_cosine * sine;
			channel->fade.sine = x + y;
			channel->fade.cosine = turn_cosine * cosine - turn_sine * sine;
			channel->fade.old_sine = x - y;
			channel->fade.old_cosine = turn_cosine * cosine + turn_sine * sine;
		}
	}
	// The table of the window, which the functions in output_fast.c use. The position is past the dropped samples already: so the table moves
	// on by no more than what is left of the window, and stays where it is if nothing is.
	if (is_partial)
	{
		position = codec->channels[0].position;
		if (position < codec->rise_end)
		{
			skipped = (word)MIN(codec->rise_end - position, dropped);
			codec->rising_window += skipped;
		}
	}
	codec->samples_to_drop -= dropped;
	if (codec->status == k_codec_first_block)
		codec->status = k_codec_running;
}

// Two steps of channel_write_samples, on its variables.
//
// Takes the sign of the next value of the overlap: `high` gets the upper 16 bits of the value, all ones if it is negative.
#define GET_SIGN \
	if (left == 0) \
	{ \
		signs = *bits++; \
		left = 16; \
	} \
	high = signs & 0x8000 ? 0xffff0000 : 0; \
	signs <<= 1; \
	left--;

// Moves the window on by one value (see s_oscillator).
#define ADVANCE_WINDOW \
	next_sine = TIMES(cosine, step) + old_sine; \
	next_cosine = old_cosine - TIMES(step, sine); \
	old_sine = sine; \
	sine = next_sine; \
	old_cosine = cosine; \
	cosine = next_cosine;

// Writes up to `count` samples of one channel, which may be any number, at every channel_count-th place from `to` on; `count` gets how
// many were written. The block fades in, with a window from an oscillator, over the end of the block before, which has faded out
// already; what comes after that up to fall_begin is copied. The next call goes on at the same place. Returns 0.
// @retail 0x38baf0
long __stdcall channel_write_samples(s_codec *codec, s_channel *channel, short *to, short *count, long unused)
{
	long channels = codec->channel_count;
	long has_faded = 0;
	long half = codec->half_block;
	long rise_end = codec->rise_end;
	long fall_begin = codec->fall_begin;
	float sine = channel->fade.sine;
	float cosine = channel->fade.cosine;
	float old_sine = channel->fade.old_sine;
	float old_cosine = channel->fade.old_cosine;
	float step = channel->fade.step;
	float *output = channel->output_next;
	word *overlap = (word *)channel->overlap_next;
	long position = channel->position;
	short *out = to;
	long end = position + *count;
	float next_sine, next_cosine, value;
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
	// fading in, the upper half of the output upward, with the opposite sign
	if (position < half)
	{
		n = half < end ? half : end;
		for (; position < n; position++)
		{
			has_faded = 1;
			GET_SIGN
			value = TIMES(-sine, *output++) + (*overlap | high);
			PUT_SAMPLE
			overlap += channels;
			out += channels;
			(*count)++;
			ADVANCE_WINDOW
		}
	}
	// fading in, the output downward
	if (position < rise_end)
	{
		n = rise_end < end ? rise_end : end;
		for (; position < n; position++)
		{
			has_faded = 1;
			GET_SIGN
			value = (*overlap | high) + TIMES(sine, *--output);
			PUT_SAMPLE
			overlap += channels;
			out += channels;
			(*count)++;
			ADVANCE_WINDOW
		}
	}
	// without overlap, the output downward
	if (position < fall_begin)
	{
		n = fall_begin < end ? fall_begin : end;
		for (; position < n; position++)
		{
			value = *--output;
			PUT_SAMPLE
			out += channels;
			(*count)++;
		}
	}
	if (left != 0)
		bits[-1] = (short)signs;                  // without those that were used, for the next call
	// where the next call goes on
	if (has_faded)                                // only then the oscillator has moved
	{
		channel->fade.sine = sine;
		channel->fade.cosine = cosine;
		channel->fade.old_sine = old_sine;
		channel->fade.old_cosine = old_cosine;
	}
	channel->output_next = output;
	channel->position = (short)position;
	channel->overlap_next = (short *)overlap;
	return 0;
}

// Writes up to `count` samples of each channel to `to`, with the channels alternating; `count` gets their number. Unlike the functions in
// output_fast.c it can do any number of them. Returns 0.
// @retail 0x38ca0c
long __stdcall write_samples(s_codec *codec, short *to, short *count, dword unused)
{
	long result;
	long i;

	for (i = 0; i < codec->channel_count; i++)
		result = channel_write_samples(codec, &codec->channels[i], to + i, count, unused);
	return result;
}

// Writes up to `count` samples for each channel, as many as fit into `size` bytes and at most 32,767, with the channels alternating. `count`
// gets their number. That is 0 if the block has no more, but also if there is no room for one, or, only the first time, if a stream with one
// channel is in an overlap and fewer than 16 samples of that are wanted (channel_write_samples_16). Returns 0.
// @retail 0x38ca58
long __stdcall codec_take_samples(s_codec *codec, word *count, short *to, dword size)
{
	dword left = *count;
	dword n;
	short done;

	do
	{
		n = size / k_bytes_per_sample / codec->channel_count;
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

// Keeps one sample of the end of the block for channel_save_overlap, on its variables: `product` is a value of the window times one of
// the output. For the first half of the samples the output is read downward, for the second half upward. The window is read backward from
// its end; its first half is negative, hence the minus.
#define SAVE_SAMPLE(product) \
	{ \
		value = (product); \
		ROUND_SAMPLE(-65536, 65535) \
		*to = (short)sample; \
		to += channels; \
		signs = (signs << 1) | ((sample >> 31) & 1); \
	}
#define SAVE_BACKWARD SAVE_SAMPLE(TIMES(*--window, *--output))
#define SAVE_FORWARD  SAVE_SAMPLE(TIMES(-*--window, *output++))

// Fades out the end of a block, from fall_begin to fall_end, and keeps it; the next block will fade in over it. All samples before that
// must have been taken. A value has 17 bits, because the sum of the two blocks is cut off to 16 bits only later: the lower 16 go to
// `overlap`, the sign to `overlap_signs`. Returns 0.
// @retail 0x38d3c3
long __stdcall channel_save_overlap(s_codec *codec, s_channel *channel, long unused)
{
	long channels = codec->channel_count;
	long signs = 0;                               // the last 16 signs, the newest one lowest
	dword sign_count = 0;
	long end = codec->fall_end;
	long position = channel->position;
	float *output = channel->output_next;
	const float *window = codec->falling_window;
	short *signs_to = channel->overlap_signs;
	short *to = channel->overlap;
	long n = codec->half_block * 3 - position;    // samples for which the output is read downward
	long i, groups, rest, sample;
	float value;

	// the first half: 16 samples at a time, so that their signs fill a word, then those that are left
	if (n < 0)
		n = 0;
	rest = n & 15;
	groups = n >> 4;
	for (i = 0; i < groups; i++)
	{
		TIMES_16(SAVE_BACKWARD)
		position += 16;
		sign_count = 0;
		*signs_to++ = (short)signs;
	}
	// As in the original this loop counts `rest` up instead of down and would not end; but `rest` is always 0 here, because these samples
	// are half of the overlap, whose length is a power of two from 128 on.
	for (; rest > 0; rest++, position++)
	{
		SAVE_BACKWARD
		sign_count++;
		if (sign_count >= 16)
		{
			*signs_to++ = (short)signs;
			sign_count = 0;
		}
	}
	// the second half, in the same way
	n = end - position;
	if (n < 0)
		n = 0;
	rest = n & 15;
	groups = n >> 4;
	for (i = groups; i > 0; i--)
	{
		TIMES_16(SAVE_FORWARD)
		position++;                               // as in the original 1, not 16; the caller sets the position anew at once
		sign_count = 0;
		*signs_to++ = (short)signs;
	}
	for (i = rest; i > 0; i--)
	{
		SAVE_FORWARD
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
