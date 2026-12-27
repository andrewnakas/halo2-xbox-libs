// The decoder from bytes to samples: begin with speech_decoder_decode, at the end, then speech_decoder_get_samples. decoder_decode_next goes
// on by steps (STEP_...), as far as the packet allows.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);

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

// Copies decoded samples to the caller, speech or music, as many as fit, and works out the time of the first one.
// @retail 0x33a289
HRESULT speech_take_samples(s_wmav_decoder *decoder, dword *samples, short *out, dword size, dword *written, int64 *time)
{
	HRESULT result = WMAV_OK;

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
			word used;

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
			used = decoder->music_length;
			if (used > 0)
			{
				if (decoder->sample_count < used)
				{
					result = WMAV_FAIL;
					goto done;
				}
				result = decoder_note_music_tail(decoder, (word)decoder->sample_count, used);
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
		*time = decoder->samples_since_time * 10000000 / decoder->samples_per_second + decoder->time;
	decoder->samples_since_time += *samples;
	goto done;
fail:
	result = WMAV_FAIL;
done:
	return result;
}

// Copies decoded samples to the caller. WMAV_BAD_ARGUMENT without a decoder; an access violation is caught and gives WMAV_FAIL.
// @retail 0x33ab15
HRESULT __stdcall speech_decoder_get_samples(s_wmav_decoder *decoder, dword *samples, short *out, dword size, dword *written, int64 *time)
{
	if (decoder == 0)
		return WMAV_BAD_ARGUMENT;
	__try
	{
		return speech_take_samples(decoder, samples, out, size, written, time);
	}
	__except (_exception_code() == 0xc0000005)
	{
		return WMAV_FAIL;
	}
}

// The packets are at their end: WMAV_NEED_DATA if speech_decoder_decode shall be called once more, because samples wait or a
// superframe is not done, WMAV_NOTHING_LEFT if all is out. WMAV_FAIL for bits without a superframe or the reverse.
// @retail 0x33ab7a
HRESULT __stdcall speech_decoder_begin_flush(s_wmav_decoder *decoder)
{
	dword count = 0;

	if (decoder == 0)
		return WMAV_BAD_ARGUMENT;
	if (decoder->stream.bit_count == 0 && decoder->superframes == 0)
	{
		decoder_waiting_samples(decoder, &count);
		if (count > 0)
		{
			decoder->state = DECODER_NEEDS_DATA;
			return WMAV_NEED_DATA;
		}
		decoder->state = DECODER_FINISHED;
		return WMAV_NOTHING_LEFT;
	}
	if (decoder->stream.bit_count > 0 && decoder->superframes > 0)
	{
		decoder->stream.is_last = 1;
		decoder->state = DECODER_NEEDS_DATA;
		return WMAV_NEED_DATA;
	}
	decoder->state = DECODER_FINISHED;
	return WMAV_FAIL;
}

// Decodes a superframe of speech: first from the bits left over, then from the packet. WMAV_NEED_DATA if the superframe goes on
// in the next packet.
// @retail 0x33b6a4
HRESULT decoder_step_speech(s_wmav_decoder *decoder, int *stop, dword *samples)
{
	dword *used = &decoder->bits_used;
	HRESULT result, error;

	*stop = 0;
	if (decoder->stream.bit_count > 0)
	{
		dword position = 0;
		dword bits;
		byte data[4];

		if (decoder->stream.bit_count > 32)
			return WMAV_FAIL;
		bits = decoder->stream.bits << (32 - decoder->stream.bit_count);
		data[0] = (byte)(bits >> 24);
		data[1] = (byte)(bits >> 16);
		data[2] = (byte)(bits >> 8);
		data[3] = (byte)bits;
		result = decoder_collect_superframe(decoder, data, &position, decoder->stream.bit_count, samples);
		if (result == WMAV_FAIL)
			return WMAV_FAIL;
		decoder->stream.bit_count -= position;
		*used = (decoder->stream.size - decoder->stream.left) * 8;
		if (*samples != 0)
			goto done;
	}
	result = decoder_collect_superframe(decoder, decoder->stream.data, used, decoder->stream.size * 8, samples);
	if (result == WMAV_FAIL)
		return WMAV_FAIL;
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
		return WMAV_NEED_DATA;
	}
	if (result == 0)
	{
		decoder->next_step = STEP_KIND;
		*stop = 1;
		return result;
	}
	if (result == WMAV_NEED_DATA)
	{
		*stop = 1;
		return WMAV_NEED_DATA;
	}
	*stop = 1;
	return result;
}

// Reads how many samples count in a last superframe of music, coded in units of 32. WMAV_NEED_DATA at the end of the packet.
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
			return WMAV_NEED_DATA;
		}
		*used += added;
	}
	if (decoder->stream.bit_count >= decoder->music_length_width)
	{
		decoder->music_length = (word)(decoder->stream.bits << (32 - decoder->stream.bit_count) >> (32 - decoder->music_length_width) << 5);
		decoder->stream.bit_count -= decoder->music_length_width;
		*stop = 0;
		return WMAV_OK;
	}
	*stop = 1;
	return WMAV_FAIL;
}

// Reads the bit that marks the last superframe of music before speech. WMAV_NEED_DATA at the end of the packet.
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
			return WMAV_NEED_DATA;
		*used += added;
	}
	if (stream->bit_count > 0)
	{
		decoder->is_last_music = stream->bits << (32 - stream->bit_count) >> 31;
		stream->bit_count--;
		return WMAV_OK;
	}
	return WMAV_FAIL;
}

// Counts off the superframes of music that began in the packet before; after the last one the bits of the new packet are next.
// WMAV_FAIL if the music decoder read farther than that.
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
			return WMAV_FAIL;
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
			return WMAV_OK;
		}
		if (used > decoder->bits_used)          // changes nothing, stands here for the compiler only
			return WMAV_FAIL;
	}
	return WMAV_FAIL;
}

// Begins a superframe of music. WMAV_FAIL without a music decoder.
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
	decoder->next_step = decoder->is_last_music ? STEP_LAST_MUSIC : STEP_MUSIC_DATA;
	if (decoder->functions.start_superframe)
		return decoder->functions.start_superframe(decoder->music_decoder);
	return WMAV_FAIL;
}

// Goes through the steps of the bit stream until a superframe is decoded or the data ends. If samples still wait, it only tells
// their count.
// @retail 0x33bb13
HRESULT decoder_decode_next(s_wmav_decoder *decoder, dword *samples)
{
	HRESULT result = WMAV_OK;
	int done;
	word produced;

	if (decoder == 0 || samples == 0)
	{
		result = WMAV_BAD_ARGUMENT;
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
		case STEP_KIND:
			if (decoder->time_pending)
				decoder_take_packet_time(decoder);
			result = decoder_read_superframe_kind(decoder, &stop);
			if (result < 0)
				goto done;
			if (stop == 1)
				goto done;
			break;
		case STEP_SPEECH:
			result = decoder_step_speech(decoder, &stop, samples);
			if (result < 0)
				goto done;
			if (decoder->has_packet_time && decoder->begins_inside && *samples > 0)
			{
				decoder->samples_since_time = -(int)*samples;
				decoder->begins_inside = 0;
			}
			if (stop == 1)
				goto done;
			break;
		case STEP_MUSIC:
			result = decoder_step_music(decoder, &stop);
			if (result < 0)
				goto done;
			if (stop == 1)
				goto done;
			break;
		case STEP_LAST_MUSIC:
			result = decoder_step_last_music(decoder, &stop);
			if (result < 0)
				goto done;
			if (stop == 1)
				goto done;
			decoder->next_step = STEP_MUSIC_DATA;
			break;
		case STEP_MUSIC_DATA:
			goto decode;
		}
	}
decode:
	{
		short skipped;

		if (decoder->functions.decode)
		{
			result = decoder->functions.decode(decoder->music_decoder, &produced, decoder->state == DECODER_MUSIC_BEGINS, &done, &skipped,
				&decoder->field_f60, &decoder->field_f64, &decoder->stream.read, &decoder->stream.data, &decoder->stream.left,
				&decoder->stream.size, &decoder->stream.bits, &decoder->stream.field_18, &decoder->stream.bit_count,
				&decoder->stream.field_1c, decoder->stream.is_last);
			*samples = produced;
			if (done)
			{
				decoder->next_step = STEP_KIND;
				if (decoder->after_loss)
				{
					if (decoder->begins_inside)
					{
						result = WMAV_FAIL;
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
					result = WMAV_FAIL;
					goto done;
				}
				decoder->samples_since_time = -(int)*samples;
				decoder->begins_inside = 0;
			}
		}
		else
			result = WMAV_FAIL;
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

// Takes bytes of the stream and decodes the next superframe. Gives back how many bytes it used and how many samples wait.
// WMAV_NEED_DATA if the superframe goes on in the next packet, WMAV_NOTHING_LEFT if none is left in this one.
// @retail 0x33bd5f
HRESULT __stdcall speech_decoder_decode(s_wmav_decoder *decoder, byte *data, dword size, dword *used, int new_packet, int64 time, dword *samples)
{
	HRESULT result = WMAV_OK;

	if (decoder == 0 || samples == 0 || used == 0)
		return WMAV_BAD_ARGUMENT;
	*samples = 0;
	if (new_packet)
	{
		if (decoder->state != DECODER_NEW_PACKET && decoder->state != DECODER_NEW && decoder->state != 6)
			decoder->state = DECODER_NEW_PACKET;
		if (time > decoder->time)
		{
			decoder->has_packet_time = 1;
			decoder->packet_time = time;
		}
		else
			decoder->has_packet_time = 0;
		decoder->packets++;
		if (decoder->packets > 0xffffffff)
			decoder->packets = 0xffffffff;
	}
	decoder->stream.data = data;
	decoder->stream.size = size;
	decoder->stream.read = data;
	decoder->stream.left = size;
	decoder->bits_used = 0;
	*used = 0;
	if (decoder->skip_bits != 0)
	{
		dword count = MIN(decoder->skip_bits, (dword)(decoder->stream.size * 8));

		decoder->bits_used += count;
		decoder->skip_bits -= count;
		result = stream_skip_to(&decoder->stream, &decoder->bits_used);
		if (result != 0)
			goto done;
	}
	switch (decoder->state)
	{
	case DECODER_NEW_PACKET:
	case DECODER_NEW:
	case 6:         // never set
		result = decoder_begin_packet(decoder, data, size, new_packet, &decoder->bits_used);
		if (result < 0)
			goto done;
		if (decoder->music_begin_pending)
		{
			decoder->music_begin_pending = 0;
			decoder->state = DECODER_MUSIC_BEGINS;
		}
	case DECODER_NEEDS_DATA:
	case DECODER_DECODED:
	case DECODER_MUSIC_BEGINS:
		result = decoder_decode_next(decoder, samples);
		decoder->music_begin_pending = 0;
		if (result == WMAV_NEED_DATA)
		{
			if (decoder->state == DECODER_MUSIC_BEGINS)
				decoder->music_begin_pending = 1;
			decoder->state = DECODER_NEEDS_DATA;
		}
		else if (result == WMAV_LOST)
		{
			speech_decoder_reset(decoder);
			result = WMAV_OK;
		}
		else if (result == WMAV_NOTHING_LEFT)
		{
			if (decoder->state == DECODER_MUSIC_BEGINS)
				decoder->music_begin_pending = 1;
		}
		else
			decoder->state = DECODER_DECODED;
	}
done:
	*used = decoder->stream.size - decoder->stream.left;
	return result;
}
