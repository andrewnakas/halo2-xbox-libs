// Turns packets into samples: begin with speech_decoder_decode, at the end, then speech_decoder_get_samples. The first one
// reads the stream until a superframe is complete and tells how many samples it gives; the second one decodes the speech and
// copies it out. decoder_decode_next goes through the superframe in steps (k_step_...), as far as the packet allows.
// Superframes of music go to a music decoder through a table of functions. This build has none, so they fail.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);

#define k_access_violation 0xc0000005
#define MIN(a, b) ((a) < (b) ? (a) : (b))

void decoder_waiting_samples(s_wmav_decoder *decoder, dword *count);
unsigned long _exception_code(void);
HRESULT decoder_take_speech(s_wmav_decoder *decoder, dword samples, short *out, dword *written);
HRESULT decoder_blend_speech_into_music(s_wmav_decoder *decoder, short *in, short *out, int count);
HRESULT decoder_note_music_tail(s_wmav_decoder *decoder, word end, word start);
HRESULT decoder_note_history(s_wmav_decoder *decoder, short *samples, word count);
HRESULT decoder_collect_superframe(s_wmav_decoder *decoder, byte *data, dword *position, int size, dword *samples);
HRESULT stream_fetch_bits(s_wmav_stream *stream, dword *added);
HRESULT stream_skip_to(s_wmav_stream *stream, dword *used);
HRESULT decoder_begin_packet(s_wmav_decoder *decoder, byte *data, dword size, int new_packet, dword *used);
HRESULT decoder_read_superframe_kind(s_wmav_decoder *decoder, int *stop);
void decoder_take_packet_time(s_wmav_decoder *decoder);
HRESULT __stdcall speech_decoder_reset(s_wmav_decoder *decoder);

// Copies decoded samples to the caller, speech or music, as many as fit into `size` bytes. `samples` is how many are wanted;
// for music it becomes how many were copied, for speech only `written`, in bytes, tells that. `time`, which may be null, gets
// the time of the first sample in units of 100 ns. As in the original the time goes on by `samples` for speech, too, also if
// fewer were copied, so it is right only if the caller never asks for more than there are.
// If all music is copied, the music decoder is asked for more. k_wmav_fail if it is missing or has nothing. Other errors come
// from the steps.
// @retail 0x33a289
HRESULT speech_take_samples(s_wmav_decoder *decoder, dword *samples, short *out, dword size, dword *written, int64 *time)
{
	HRESULT result = k_wmav_ok;

	*written = 0;
	if (*samples * decoder->sample_bytes > size)
		*samples = size / decoder->sample_bytes;
	if (decoder->music == 0)
	{
		result = decoder_take_speech(decoder, *samples, out, written);
		if (result < 0)
			goto done;
	}
	else
	{
		dword count = *samples;

		if (decoder->sample_read >= decoder->sample_count)
		{
			int produced, unused;
			word length;

			if (decoder->functions.get_pcm == 0)
				goto fail;
			result = decoder->functions.get_pcm(decoder->music_decoder, decoder->music_samples, &produced, decoder->samples,
				decoder->sample_bytes * decoder->sample_capacity, &unused, &decoder->field_f60, &decoder->field_f64);
			if (result < 0)
				goto done;
			if (produced != decoder->music_samples)
				goto fail;
			decoder->sample_read = 0;
			decoder->sample_count = produced;
			// The first music after speech is blended with it
			if (decoder->music_begins != 0 || decoder->after_speech == 1)
			{
				decoder->blend_blocks = 0;
				decoder->blend_weight = 0.0f;
				decoder->is_blending = 1;
			}
			if (decoder->is_blending != 0)
				result = decoder_blend_speech_into_music(decoder, decoder->samples, decoder->samples, produced);
			if (result < 0)
				goto done;
			length = decoder->music_length;
			// Of the last superframe of music only the first samples may count; the others are kept for the fade to speech
			if (length > 0)
			{
				if (decoder->sample_count < length)
				{
					result = k_wmav_fail;
					goto done;
				}
				result = decoder_note_music_tail(decoder, (word)decoder->sample_count, length);
				if (result < 0)
					goto done;
				decoder->sample_count = decoder->music_length;
			}
			result = decoder_note_history(decoder, decoder->samples, (word)decoder->sample_count);
			if (result < 0)
				goto done;
		}
		if (decoder->sample_read < decoder->sample_count)
		{
			if (count >= (dword)(decoder->sample_count - decoder->sample_read))
				count = decoder->sample_count - decoder->sample_read;
			memcpy(out, decoder->samples + decoder->sample_read, decoder->sample_bytes * count);
			*samples = (word)count;
			*written = decoder->sample_bytes * (word)count;
			decoder->sample_read += count;
			decoder->after_speech = 0;
		}
		else
			goto fail;
	}
	if (time)
		*time = decoder->samples_since_time * k_time_units_per_second / decoder->samples_per_second + decoder->time;
	decoder->samples_since_time += *samples;
	goto done;
fail:
	result = k_wmav_fail;
done:
	return result;
}

// Copies decoded samples to the caller, as speech_take_samples does; ask for the count that speech_decoder_decode gave.
// k_wmav_bad_argument without a decoder; an access violation is caught and gives k_wmav_fail.
// @retail 0x33ab15
HRESULT __stdcall speech_decoder_get_samples(s_wmav_decoder *decoder, dword *samples, short *out, dword size, dword *written, int64 *time)
{
	if (decoder == 0)
		return k_wmav_bad_argument;
	__try
	{
		return speech_take_samples(decoder, samples, out, size, written, time);
	}
	__except (_exception_code() == k_access_violation)
	{
		return k_wmav_fail;
	}
}

// Tells the decoder that no packet follows. k_wmav_need_data if speech_decoder_decode must be called further, because samples
// wait or superframes are not decoded yet; k_wmav_nothing_left if everything is out. k_wmav_fail if bits are left without a
// superframe, or the reverse; k_wmav_bad_argument without a decoder.
// @retail 0x33ab7a
HRESULT __stdcall speech_decoder_begin_flush(s_wmav_decoder *decoder)
{
	dword count = 0;

	if (decoder == 0)
		return k_wmav_bad_argument;
	if (decoder->stream.bit_count == 0 && decoder->superframes == 0)
	{
		decoder_waiting_samples(decoder, &count);
		if (count > 0)
		{
			decoder->state = k_decoder_needs_data;
			return k_wmav_need_data;
		}
		decoder->state = k_decoder_finished;
		return k_wmav_nothing_left;
	}
	if (decoder->stream.bit_count > 0 && decoder->superframes > 0)
	{
		decoder->stream.is_last = 1;
		decoder->state = k_decoder_needs_data;
		return k_wmav_need_data;
	}
	decoder->state = k_decoder_finished;
	return k_wmav_fail;
}

// Collects a superframe of speech, first from the bits that were already taken from the packet, then from the packet itself;
// it is decoded later, when the caller asks for samples. `samples` tells how many it will give, 0 as long as it is not
// complete.
// `stop` is 1 if the caller has to end its round of steps, which is so after every superframe of speech, but as in the
// original it stays 0 if the bits make no sense (k_wmav_fail). k_wmav_need_data if the superframe goes on in the next packet;
// else the error of stream_skip_to.
// @retail 0x33b6a4
HRESULT decoder_step_speech(s_wmav_decoder *decoder, int *stop, dword *samples)
{
	dword *used = &decoder->bits_used;
	HRESULT result, error;

	*stop = 0;
	// 1. The bits that wait in the stream, as bytes
	if (decoder->stream.bit_count > 0)
	{
		dword position = 0;
		dword bits;
		byte data[4];

		if (decoder->stream.bit_count > 32)
			return k_wmav_fail;
		bits = decoder->stream.bits << (32 - decoder->stream.bit_count);
		data[0] = (byte)(bits >> 24);
		data[1] = (byte)(bits >> 16);
		data[2] = (byte)(bits >> 8);
		data[3] = (byte)bits;
		result = decoder_collect_superframe(decoder, data, &position, decoder->stream.bit_count, samples);
		if (result == k_wmav_fail)
			return k_wmav_fail;
		decoder->stream.bit_count -= position;
		*used = (decoder->stream.size - decoder->stream.left) * 8;
		if (*samples != 0)
			goto done;
	}
	// 2. The packet itself; then the stream moves past the superframe
	result = decoder_collect_superframe(decoder, decoder->stream.data, used, decoder->stream.size * 8, samples);
	if (result == k_wmav_fail)
		return k_wmav_fail;
	error = stream_skip_to(&decoder->stream, used);
	if (error != 0)
	{
		*stop = 1;
		return error;
	}
done:
	if (*used == decoder->stream.size * 8 && *samples == 0)
	{
		*stop = 1;
		return k_wmav_need_data;
	}
	if (result == 0)
	{
		decoder->next_step = k_step_kind;
		*stop = 1;
		return result;
	}
	if (result == k_wmav_need_data)
	{
		*stop = 1;
		return k_wmav_need_data;
	}
	*stop = 1;
	return result;
}

// Reads how many samples count in the last superframe of music before speech; the packet has the number in units of 32.
// `stop` is 1 on any failure. k_wmav_need_data at the end of the packet.
// @retail 0x33b7a7
HRESULT decoder_step_last_music(s_wmav_decoder *decoder, int *stop)
{
	dword *used = &decoder->bits_used;
	HRESULT result;
	dword added;

	*stop = 0;
	if (decoder->stream.bit_count < decoder->music_length_width)
	{
		result = stream_fetch_bits(&decoder->stream, &added);
		if (result != 0)
		{
			*stop = 1;
			return result;
		}
		if (added == 0)
		{
			*stop = 1;
			return k_wmav_need_data;
		}
		*used += added;
	}
	if (decoder->stream.bit_count >= decoder->music_length_width)
	{
		// times k_music_length_unit
		decoder->music_length = (word)(decoder->stream.bits << (32 - decoder->stream.bit_count) >> (32 - decoder->music_length_width) << 5);
		decoder->stream.bit_count -= decoder->music_length_width;
		*stop = 0;
		return k_wmav_ok;
	}
	*stop = 1;
	return k_wmav_fail;
}

// Reads the bit that marks the last superframe of music before speech, and counts the bits that it takes from the packet in
// `used`. k_wmav_need_data at the end of the packet.
// @retail 0x33b82e
HRESULT decoder_read_last_music_bit(s_wmav_decoder *decoder, dword *used)
{
	s_wmav_stream *stream = &decoder->stream;
	dword added;
	HRESULT result;

	if (stream->bit_count == 0)
	{
		result = stream_fetch_bits(stream, &added);
		if (result != 0)
			return result;
		if (added == 0)
			return k_wmav_need_data;
		*used += added;
	}
	if (stream->bit_count > 0)
	{
		decoder->is_last_music = stream->bits << (32 - stream->bit_count) >> 31;
		stream->bit_count--;
		return k_wmav_ok;
	}
	return k_wmav_fail;
}

// Counts down the superframes that began in an earlier packet, while the music decoder uses up its bits (music_flush); it is
// called after each of them. When there are none left the bits of the new packet, which waited in next_bits, are next.
// k_wmav_fail if the count is below 0 already, or if bits_used is not at the start of a byte, which cannot happen after
// decoder_begin_packet.
// @retail 0x33b88c
HRESULT decoder_check_music_flush(s_wmav_decoder *decoder)
{
	s_wmav_stream stream;
	dword used;

	if (decoder->old_superframes >= 0)
	{
		used = decoder->bits_used;
		stream = decoder->stream;
		if (stream_skip_to(&stream, &used) != 0)
			return k_wmav_fail;
		if (used == decoder->bits_used)
		{
			decoder->stream.left = stream.left;
			if (decoder->old_superframes > 0)
				decoder->old_superframes--;
			else
			{
				decoder->music_flush = 0;
				decoder->stream.is_last = 0;
				decoder->stream.bits = decoder->next_bits;
				decoder->stream.bit_count = decoder->next_bit_count;
				decoder->time_pending = 1;
			}
			return k_wmav_ok;
		}
		if (used > decoder->bits_used)          // changes nothing, stands here for the compiler only
			return k_wmav_fail;
	}
	return k_wmav_fail;
}

// Begins a superframe of music: reads whether it is the last one before speech, and tells the music decoder. k_wmav_fail
// without a music decoder; else the error of that step.
// @retail 0x33babe
HRESULT decoder_step_music(s_wmav_decoder *decoder, int *stop)
{
	HRESULT result;

	*stop = 0;
	result = decoder_read_last_music_bit(decoder, &decoder->bits_used);
	if (result < 0)
	{
		*stop = 1;
		return result;
	}
	decoder->next_step = decoder->is_last_music ? k_step_last_music : k_step_music_data;
	if (decoder->functions.start_superframe)
		return decoder->functions.start_superframe(decoder->music_decoder);
	return k_wmav_fail;
}

// Goes through the steps of the stream until a superframe is complete or the data ends, and tells in `samples` how many
// samples the caller can have. If decoded samples still wait, it only gives their count. k_wmav_bad_argument for a null
// pointer, k_wmav_fail for music without a music decoder; else what the steps return.
// @retail 0x33bb13
HRESULT decoder_decode_next(s_wmav_decoder *decoder, dword *samples)
{
	HRESULT result = k_wmav_ok;
	int done;
	word produced;

	if (decoder == 0 || samples == 0)
	{
		result = k_wmav_bad_argument;
		goto done;
	}
	*samples = 0;
	decoder_waiting_samples(decoder, samples);
	if (*samples > 0)
		goto done;
	for (;;)
	{
		int stop;

		switch (decoder->next_step)
		{
		case k_step_kind:
			if (decoder->time_pending)
				decoder_take_packet_time(decoder);
			result = decoder_read_superframe_kind(decoder, &stop);
			if (result < 0)
				goto done;
			if (stop == 1)
				goto done;
			break;
		case k_step_speech:
			result = decoder_step_speech(decoder, &stop, samples);
			if (result < 0)
				goto done;
			// The superframe began in an earlier packet, so the time of this packet is that of its end: count back to its start
			if (decoder->has_packet_time && decoder->begins_inside && *samples > 0)
			{
				decoder->samples_since_time = -(int)*samples;
				decoder->begins_inside = 0;
			}
			if (stop == 1)
				goto done;
			break;
		case k_step_music:
			result = decoder_step_music(decoder, &stop);
			if (result < 0)
				goto done;
			if (stop == 1)
				goto done;
			break;
		case k_step_last_music:
			result = decoder_step_last_music(decoder, &stop);
			if (result < 0)
				goto done;
			if (stop == 1)
				goto done;
			decoder->next_step = k_step_music_data;
			break;
		case k_step_music_data:
			goto decode;
		}
	}
decode:
	{
		// The music decoder reads the stream by itself. After a packet was lost, it tells with its first superframe how many samples it left
		// out, which gives the time again. If only a part of the last superframe counts (music_length), the caller hears only of that part
		short skipped;

		if (decoder->functions.decode)
		{
			result = decoder->functions.decode(decoder->music_decoder, &produced, decoder->state == k_decoder_music_begins, &done, &skipped,
				&decoder->field_f60, &decoder->field_f64, &decoder->stream.read, &decoder->stream.data, &decoder->stream.left,
				&decoder->stream.size, &decoder->stream.bits, &decoder->stream.field_18, &decoder->stream.bit_count,
				&decoder->stream.field_1c, decoder->stream.is_last);
			*samples = produced;
			if (done)
			{
				decoder->next_step = k_step_kind;
				if (decoder->after_loss)
				{
					if (decoder->begins_inside)
					{
						result = k_wmav_fail;
						goto done;
					}
					decoder->samples_since_time = skipped;
					decoder->after_loss = 0;
				}
			}
			decoder->music_samples = *samples;
			if (decoder->music_length > 0 && *samples > 0)
				*samples = decoder->music_length;
			if (decoder->has_packet_time && decoder->begins_inside && *samples > 0)
			{
				if (decoder->after_loss)
				{
					result = k_wmav_fail;
					goto done;
				}
				decoder->samples_since_time = -(int)*samples;
				decoder->begins_inside = 0;
			}
		}
		else
			result = k_wmav_fail;
	}
	if (result < 0)
		goto done;
	if (decoder->music_flush)
		result = decoder_check_music_flush(decoder);
	else
		decoder->bits_used = (decoder->stream.size - decoder->stream.left) * 8;
done:
	return result;
}

// Takes bytes of the stream and reads the next superframe from them. `new_packet` says that a packet begins with these bytes,
// `time` is then its time in units of 100 ns. `used` tells how many bytes were taken and `samples` how many samples
// speech_decoder_get_samples can give.
// k_wmav_need_data if the superframe goes on in the next packet, k_wmav_nothing_left if this one has no more,
// k_wmav_bad_argument if `decoder`, `samples` or `used` is null. After k_wmav_lost, which only the music decoder may return,
// the decoder is reset and the call succeeds; other errors go to the caller.
// @retail 0x33bd5f
HRESULT __stdcall speech_decoder_decode(s_wmav_decoder *decoder, byte *data, dword size, dword *used, int new_packet, int64 time, dword *samples)
{
	HRESULT result = k_wmav_ok;

	if (decoder == 0 || samples == 0 || used == 0)
		return k_wmav_bad_argument;
	*samples = 0;
	if (new_packet)
	{
		if (decoder->state != k_decoder_new_packet && decoder->state != k_decoder_new && decoder->state != k_decoder_unused_6)
			decoder->state = k_decoder_new_packet;
		if (time > decoder->time)
		{
			decoder->has_packet_time = 1;
			decoder->packet_time = time;
		}
		else
			decoder->has_packet_time = 0;
		decoder->packets++;
		// as in the original: this is never true
		if (decoder->packets > 0xffffffff)
			decoder->packets = 0xffffffff;
	}
	decoder->stream.data = data;
	decoder->stream.size = size;
	decoder->stream.read = data;
	decoder->stream.left = size;
	decoder->bits_used = 0;
	*used = 0;
	// The rest of a superframe whose start was lost
	if (decoder->skip_bits != 0)
	{
		dword count = MIN(decoder->skip_bits, (dword)(decoder->stream.size * 8));

		decoder->bits_used += count;
		decoder->skip_bits -= count;
		result = stream_skip_to(&decoder->stream, &decoder->bits_used);
		if (result != 0)
			goto done;
	}
	// A new packet begins with its head; then all states go on to the next superframe
	switch (decoder->state)
	{
	case k_decoder_new_packet:
	case k_decoder_new:
	case k_decoder_unused_6:
		result = decoder_begin_packet(decoder, data, size, new_packet, &decoder->bits_used);
		if (result < 0)
			goto done;
		if (decoder->music_begin_pending)
		{
			decoder->music_begin_pending = 0;
			decoder->state = k_decoder_music_begins;
		}
	case k_decoder_needs_data:
	case k_decoder_decoded:
	case k_decoder_music_begins:
		result = decoder_decode_next(decoder, samples);
		decoder->music_begin_pending = 0;
		if (result == k_wmav_need_data)
		{
			if (decoder->state == k_decoder_music_begins)
				decoder->music_begin_pending = 1;
			decoder->state = k_decoder_needs_data;
		}
		else if (result == k_wmav_lost)
		{
			speech_decoder_reset(decoder);
			result = k_wmav_ok;
		}
		else if (result == k_wmav_nothing_left)
		{
			if (decoder->state == k_decoder_music_begins)
				decoder->music_begin_pending = 1;
		}
		else
			decoder->state = k_decoder_decoded;
	}
done:
	*used = decoder->stream.size - decoder->stream.left;
	return result;
}
