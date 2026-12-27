// The parser of the file while it plays: finds the superframes of the audio stream in the packets and feeds the decoder with
// them. Begin with asf_open and asf_decode_block.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

#define PIECE_SIZE 0x80                       // the most that the decoder gets at once

// Moves on to the next superframe of the audio stream: through the packets of the file and the payloads in them, past those of
// other streams. Returns 0 when there is one, ASF_END behind the last packet, ASF_WAIT if the packet is not there yet (the same
// packet is tried again next time), else an error.
// @retail 0x387e3a
static dword asf_next_payload(s_stream *stream)
{
	dword error;

	for (;;)
	{
		switch (stream->state)
		{
		case STREAM_PACKET:
			if (stream->next_packet > stream->last_packet)
				return ASF_END;
			stream->packet = stream->next_packet;
			stream->next_packet = stream->packet + stream->packet_size;
			error = asf_read_packet_header(stream);
			if (error == ASF_READ_FAILED)
			{
				stream->next_packet = stream->packet;
				return ASF_WAIT;
			}
			if (error != 0)
				return ASF_BAD_HEADER;
			if (!stream->header.has_correction || !stream->header.has_opaque_data)
			{
				stream->state = STREAM_PAYLOAD_HEAD;
				stream->payload_index = 0;
			}
			break;
		case STREAM_COMPRESSED_PAYLOAD:
			if (stream->payload.payload_stream != stream->stream_number)
			{
				stream->state = STREAM_PAYLOAD_DONE;
				break;
			}
			stream->payload.sub_payload_used = 0;
			stream->read_position = stream->data_offset + stream->packet;
			stream->payload.sub_payload_state = SUB_PAYLOAD_FIRST;
			stream->is_new_superframe = 1;
			stream->superframe_left = stream->superframe_size;
			if (stream->is_protected)
				return ASF_PROTECTED;
			stream->state = STREAM_SUPERFRAME;
			return 0;
		case STREAM_PAYLOAD_HEAD:
			if (stream->payload_index >= stream->header.payload_count)
			{
				stream->state = STREAM_PACKET;
				break;
			}
			if (asf_read_payload_header(stream) != 0)
			{
				stream->state = STREAM_PAYLOAD_DONE;
				break;
			}
			// payload_header_size counts the data too
			stream->data_offset = stream->payload.payload_header_size - stream->payload.payload_size + stream->payload.payload_offset;
			if (stream->payload.replicated_size != 1)
			{
				stream->state = STREAM_PAYLOAD;
				stream->payload.is_compressed = 0;
			}
			else
			{
				stream->state = STREAM_COMPRESSED_PAYLOAD;
				stream->payload.is_compressed = 1;
			}
			break;
		case STREAM_PAYLOAD:
			if (stream->payload.payload_stream != stream->stream_number)
			{
				stream->state = STREAM_PAYLOAD_DONE;
				break;
			}
			stream->read_position = stream->data_offset + stream->packet;
			stream->object_left = stream->payload.payload_size - stream->superframe_size;
			stream->is_new_superframe = 1;
			stream->superframe_left = stream->superframe_size;
			if (stream->is_protected)
				return ASF_PROTECTED;
			stream->state = STREAM_SUPERFRAME;
			return 0;
		case STREAM_PAYLOAD_DONE:
			stream->payload_index++;
			stream->state = STREAM_PAYLOAD_HEAD;
			break;
		default:
			return ASF_BAD_STATE;
		}
	}
}

// Closes the parser and its decoder, frees everything and sets the pointer to null. Null is allowed. Returns 0.
// @retail 0x387ff7
dword __stdcall asf_close(s_stream **out)
{
	s_stream *stream = *out;
	dword i;

	if (stream != 0)
	{
		decoder_close(&stream->decoder);
		if (stream->extra != 0)
		{
			free(stream->extra);
			stream->extra = 0;
		}
		if (stream->attributes != 0)
		{
			if (stream->attributes->count > 0)
			{
				for (i = 0; i < (dword)stream->attributes->count; i++)
				{
					free(stream->attributes->items[i].value);
					free(stream->attributes->items[i].name);
					stream->attributes->items[i].value = 0;
					stream->attributes->items[i].name = 0;
				}
				free(stream->attributes->items);
				stream->attributes->items = 0;
			}
			free(stream->attributes);
			stream->attributes = 0;
		}
		free(stream);
		*out = 0;
	}
	return 0;
}

// Closes what `out` points to and makes a new parser, which gets its data from `reader`. ASF_FAILED if there is no memory.
// asf_open comes next.
// @retail 0x3880de
dword __stdcall asf_create(s_stream **out, void *reader)
{
	s_stream *stream;

	asf_close(out);
	stream = (s_stream *)malloc(sizeof(s_stream));
	if (stream == 0)
		return ASF_FAILED;
	memset(stream, 0, sizeof(s_stream));
	stream->packet_reader = reader;
	stream->header_reader = reader;
	stream->state = STREAM_CREATED;
	*out = stream;
	return 0;
}

// Copies what the file object wants to know of the header. ASF_UNSUPPORTED if the sample rate is not one of the seven usual
// ones.
// @retail 0x38812a
dword __stdcall asf_get_info(s_stream *stream, s_stream_info *info)
{
	if (stream == 0 || info == 0)
		return ASF_BAD_ARGUMENT;
	info->version = stream->version;
	info->channels = stream->channels;
	switch (stream->sample_rate)
	{
	case 48000: info->rate_index = 0; break;
	case 44100: info->rate_index = 1; break;
	case 32000: info->rate_index = 2; break;
	case 22050: info->rate_index = 3; break;
	case 16000: info->rate_index = 4; break;
	case 11025: info->rate_index = 5; break;
	case 8000: info->rate_index = 6; break;
	default: return ASF_UNSUPPORTED;
	}
	info->duration = stream->duration;
	info->packet_size = stream->packet_size;
	info->first_packet = stream->data_start;
	info->last_packet = stream->last_packet;
	info->is_protected = stream->is_protected;
	info->extra_size = stream->extra_size;
	info->bit_rate = stream->byte_rate * 8;
	return 0;
}

// Continues at the packet for a time in milliseconds, calculated as if all packets were equally long. Returns the time at which
// that packet begins, or the whole duration if that cannot be found out. As in the original the errors ASF_FAILED and
// ASF_BAD_ARGUMENT (1 and 2) look like times.
// @retail 0x388463
dword __stdcall asf_seek(s_stream *stream, dword time)
{
	dword index, result;

	if (stream == 0 || stream->decoder == 0)
		return ASF_BAD_ARGUMENT;
	index = 0;
	if (stream->duration > 0)
	{
		index = time / (stream->duration / stream->packet_count);     // ms for each packet
		if (index != 0 && (index & 0xf) == 0)            // never a multiple of 16; the reason is not known
			index++;
	}
	if (index < stream->packet_count)
	{
		stream->packet = stream->packet_size * index + stream->first_packet;
		if (asf_read_packet_header(stream) != 0)
			result = stream->duration;
		else if (stream->header.has_correction && stream->header.has_opaque_data)
			result = stream->duration;
		else
		{
			stream->payload_index = 0;
			if (asf_read_payload_header(stream) != 0)
				result = stream->duration;
			else if (stream->payload.replicated_size == 1)
				result = stream->duration;
			else
				result = stream->payload.object_time - stream->preroll;
		}
	}
	else
	{
		index = stream->packet_count;
		result = stream->duration;
	}
	if (decoder_reset(stream->decoder) != 0)
		return ASF_FAILED;
	stream->state = STREAM_PACKET;
	stream->next_packet = stream->packet_size * index + stream->first_packet;
	return result;
}

// Has the decoder decode the next block, whose samples asf_take_samples then hands out. Returns 0 also when the data has run
// out for the moment: then there are no samples, and the next call goes on at the same place. ASF_END at the end of the stream,
// else an error.
// @retail 0x388533
dword __stdcall asf_decode_block(s_stream *stream)
{
	long result;

	if (stream == 0 || stream->decoder == 0)
		return ASF_BAD_ARGUMENT;
	for (;;)
	{
		switch (stream->state)
		{
		case STREAM_BLOCK:
			if (stream->waits_for == WAITS_FOR_BLOCK)
			{
				stream->state = STREAM_SUPERFRAME;
				stream->waits_for = WAITS_FOR_NOTHING;
			}
			result = decoder_decode_block(stream->decoder);
			if (result == SUPERFRAME_DONE)
				stream->is_superframe_done = 1;
			if (result == DECODER_SUPERFRAME_LOST)
			{
				result = 0;
				stream->is_superframe_done = 1;
				stream->state = STREAM_SUPERFRAME;
			}
			if (result == DECODER_BAD_DATA)
			{
				decoder_reset(stream->decoder);
				stream->is_superframe_done = 1;
				stream->state = STREAM_PAYLOAD_DONE;
				break;
			}
			if (result == DECODER_NO_DATA)
			{
				if (stream->next_packet > stream->last_packet)
					goto end_of_stream;
				stream->waits_for = WAITS_FOR_BLOCK;
			}
			else if (result != 0)
			{
				if (result == 5)                                 // the decoder never returns it
				{
end_of_stream:
					return ASF_END;
				}
				if (result != DECODER_SUPERFRAME_LOST)
				{
					if (result < 0)
						decoder_reset(stream->decoder);
					stream->state = STREAM_SUPERFRAME;
				}
			}
			return 0;
		case STREAM_SUPERFRAME:
			if (stream->waits_for == WAITS_FOR_BLOCK)
			{
				stream->state = STREAM_BLOCK;
				break;
			}
			if (stream->is_superframe_done != 1 && stream->waits_for != WAITS_FOR_SUPERFRAME && stream->has_superframe)
			{
				stream->state = STREAM_BLOCK;
				break;
			}
			if (stream->waits_for == WAITS_FOR_SUPERFRAME)
				stream->waits_for = WAITS_FOR_NOTHING;
			else if (stream->is_superframe_done == 1)
				stream->is_superframe_done = 0;
			stream->has_superframe = 1;
			result = decoder_begin_superframe(stream->decoder);
			if (result == DECODER_NO_DATA)
			{
				if (stream->next_packet > stream->last_packet)
					return ASF_END;
				stream->waits_for = WAITS_FOR_SUPERFRAME;
				return 0;
			}
			if (result == DECODER_SUPERFRAME_LOST)
				result = 0;
			if (result < 0)
				return ASF_FAILED;
			stream->state = STREAM_BLOCK;
			break;
		default:
			result = asf_next_payload(stream);
			if (result != 0)
				return result;
			break;
		}
	}
}

// Hands out up to `count` samples for each channel. With a `right` of its own a stereo stream is taken apart into two buffers,
// half the number at a time; else the channels alternate in `left`. Returns the number for each channel.
// @retail 0x3886b0
dword __stdcall asf_take_samples(s_stream *stream, short *left, short *right, dword count)
{
	word got = (word)count;
	short *to_left, *to_right;
	dword i;

	if (stream == 0 || stream->decoder == 0 || left == 0)
		return 0;
	if (right != 0 && right != left + 1 && stream->channels > 1)
	{
		to_right = right;
		to_left = left;
		got = (word)count >> 1;
		if (decoder_take_samples(stream->decoder, &got, left, stream->channels * count * 2) == 0 && got > 0)
		{
			i = got;
			do
			{
				*to_left++ = *left++;
				*to_right++ = *left++;
			} while (--i != 0);
		}
	}
	else
		decoder_take_samples(stream->decoder, &got, left, stream->channels * count * 2);
	stream->samples_done += got;
	return got;
}

// The decoder's reader: copies up to 128 bytes of the superframe to `copy`. Returns DATA_NEW_SUPERFRAME for its first piece, 0
// for the others and also, with a size of 0, while the next packet is not there yet. DATA_NEW_SUPERFRAME with a size of 0 is
// the end of the stream.
// @retail 0x388777
long __stdcall asf_feed_decoder(byte **out, dword *size, void *context, byte *copy)
{
	s_stream *stream = (s_stream *)context;
	dword wanted = PIECE_SIZE;
	byte *data = 0;
	dword state, error;

	if (stream == 0 || out == 0 || size == 0)
	{
		if (out != 0)
			*out = 0;
		if (size != 0)
			*size = 0;
		return E_INVALIDARG;
	}
	*out = 0;
	*size = 0;
	for (;;)
	{
		switch (stream->payload.is_compressed)
		{
		case 1:
			for (;;)
			{
				switch (stream->payload.sub_payload_state)
				{
				case SUB_PAYLOAD_FIRST:
					READ_PACKET(stream->read_position, 1);
					stream->read_position++;
					stream->superframe_left = stream->superframe_size;
					stream->is_new_superframe = 1;
					stream->payload.sub_payload_size = *data;
					stream->payload.sub_payload_left = stream->payload.sub_payload_size;
					if (stream->payload.sub_payload_left > 0)
						stream->payload.sub_payload_left -= (word)stream->superframe_left;
					if (stream->payload.sub_payload_total > stream->payload.sub_payload_size)
						stream->payload.sub_payload_used = stream->payload.sub_payload_size + 1;
					else if (stream->payload.sub_payload_total == stream->payload.sub_payload_size)
						stream->payload.sub_payload_used = stream->payload.sub_payload_size;
					stream->payload.sub_payload_state = SUB_PAYLOAD_DATA;
					break;
				case SUB_PAYLOAD_DATA:
					if (stream->superframe_left == 0)
					{
						if (stream->payload.sub_payload_left == 0)
						{
							stream->payload.sub_payload_state = SUB_PAYLOAD_NEXT;
							break;
						}
						if (stream->superframe_left == 0)            // again, as in the original
						{
							if (stream->payload.sub_payload_left == 0)
								return DATA_NEW_SUPERFRAME;
							if (stream->payload.sub_payload_left > 0)
								stream->payload.sub_payload_left -= (word)stream->superframe_size;
							stream->superframe_left = stream->superframe_size;
							stream->is_new_superframe = 1;
						}
					}
					if (stream->superframe_left < PIECE_SIZE)
						wanted = stream->superframe_left;
					*size = asf_read(stream, stream->packet_reader, stream->read_position, wanted, out);
					memcpy(copy, *out, *size);
					*out = copy;
					stream->read_position += *size;
					stream->superframe_left -= *size;
					if (stream->is_protected)
						return DATA_NEW_SUPERFRAME;
					if (stream->is_new_superframe != 0)
					{
						stream->is_new_superframe = 0;
						return DATA_NEW_SUPERFRAME;
					}
					return 0;
				case SUB_PAYLOAD_NEXT:
					if (stream->payload.sub_payload_total > stream->payload.sub_payload_used)
					{
						READ_PACKET(stream->read_position, 1);
						stream->read_position++;
						stream->superframe_left = stream->superframe_size;
						stream->is_new_superframe = 1;
						stream->payload.sub_payload_size = *data;
						stream->payload.sub_payload_left = stream->payload.sub_payload_size;
						if (stream->payload.sub_payload_left > 0)
							stream->payload.sub_payload_left -= (word)stream->superframe_left;
						stream->payload.sub_payload_used += stream->payload.sub_payload_size + 1;
						stream->payload.sub_payload_state = SUB_PAYLOAD_DATA;
						break;
					}
					stream->payload.sub_payload_state = SUB_PAYLOADS_DONE;
					break;
				case SUB_PAYLOADS_DONE:
					state = stream->state;
					stream->object_left = 0;
					stream->payload.sub_payload_state = 0;
					stream->payload.is_compressed = 0;
					stream->state = STREAM_PAYLOAD_DONE;
					error = asf_next_payload(stream);
					if (error == ASF_WAIT)
					{
						*size = 0;
						return 0;
					}
					stream->state = state;
					if (error != 0)
						return DATA_NEW_SUPERFRAME;
					break;
				default:
					return DATA_NEW_SUPERFRAME;
				}
			}
		default:
			if (stream->superframe_left == 0)
			{
				if (stream->object_left == 0)
				{
					state = stream->state;
					stream->state = STREAM_PAYLOAD_DONE;
					error = asf_next_payload(stream);
					if (error == ASF_WAIT)
					{
						*size = 0;
						return 0;
					}
					stream->state = state;
					if (stream->payload.is_compressed == 1)
						continue;
					if (error != 0)
						return DATA_NEW_SUPERFRAME;
				}
				if (stream->superframe_left == 0)
				{
					if (stream->object_left == 0)
						return DATA_NEW_SUPERFRAME;
					stream->object_left -= stream->superframe_size;
					stream->superframe_left = stream->superframe_size;
					stream->is_new_superframe = 1;
				}
			}
			if (stream->superframe_left < PIECE_SIZE)
				wanted = stream->superframe_left;
			*size = asf_read(stream, stream->packet_reader, stream->read_position, wanted, out);
			memcpy(copy, *out, *size);
			*out = copy;
			stream->read_position += *size;
			stream->superframe_left -= *size;
			if (stream->is_protected)
				return DATA_NEW_SUPERFRAME;
			if (stream->is_new_superframe != 0)
			{
				stream->is_new_superframe = 0;
				return DATA_NEW_SUPERFRAME;
			}
			return 0;
		}
	}
	return 0;
}

// Reads the header of the file and opens a decoder for its audio stream; the first packet comes next. ASF_READ_FAILED for any
// trouble with the header, ASF_UNSUPPORTED for a format that the decoder does not know, ASF_BAD_PROTECTION if the stream is
// protected by something else than "DRM", ASF_FAILED if the decoder fails for another reason.
// @retail 0x388aa9
dword __stdcall asf_open(s_stream *stream)
{
	long result;

	if (asf_read_header(stream, 1) != 0)
		return ASF_READ_FAILED;
	result = decoder_open(&stream->decoder, stream, asf_feed_decoder, stream->version, (word)stream->superframe_samples,
		(word)stream->sample_rate, stream->channels, (word)stream->byte_rate, (word)stream->superframe_size, stream->options, 0);
	if (result == DECODER_UNSUPPORTED)
		return ASF_UNSUPPORTED;
	if (result != 0)
		return ASF_FAILED;
	stream->is_protected = 0;
	if (stream->secret_size > 0)
	{
		if (stream->protection[0] != 'D' || stream->protection[1] != 'R' || stream->protection[2] != 'M' || stream->protection[3] != 0)
			return ASF_BAD_PROTECTION;
		stream->is_protected = 1;
	}
	stream->last_packet = stream->data_start;
	if (stream->packet_count > 0)
		stream->last_packet = (stream->packet_count - 1) * stream->packet_size + stream->data_start;
	stream->packet = stream->first_packet;
	stream->next_packet = stream->first_packet;
	stream->state = STREAM_PACKET;
	return 0;
}
