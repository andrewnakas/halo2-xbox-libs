// The parser of the file while it plays: finds the superframes of the audio stream in the packets and gives them to the decoder.
// Begin with asf_open, then asf_decode_block. The decoder fetches its data itself, by calling asf_feed_decoder.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

#define k_piece_size 0x80                       // bytes: the most that the decoder gets at once

// Prepares the first superframe of a payload and leaves asf_next_payload.
#define BEGIN_PAYLOAD \
	stream->is_new_superframe = 1; \
	stream->superframe_left = stream->superframe_size; \
	if (stream->is_protected) \
		return k_asf_protected; \
	stream->state = _stream_superframe; \
	return 0;

// Moves on to the next payload of the audio stream and prepares its first superframe. The other superframes of the payload are
// asf_feed_decoder's business. Packets with opaque data, payloads of other streams and payloads with a bad header are passed over. If the
// header of a payload cannot be read at all, the next payload of the packet is looked for at the same place.
// Returns 0 when there is a payload, k_asf_end after the last packet, k_asf_wait if the next packet is not there yet (it is tried again
// the next time), k_asf_bad_header for a packet with a bad header, k_asf_protected if the stream is protected, and k_asf_bad_state if
// something else than a packet or payload comes next.
// @retail 0x387e3a
static dword asf_next_payload(s_stream *stream)
{
	dword error;
	// Follow the saved state to the next audio payload. A missing packet pauses the search.
	for (;;)
	{
		switch (stream->state)
		{
		case _stream_packet:
			if (stream->next_packet > stream->last_packet)
				return k_asf_end;
			stream->packet = stream->next_packet;
			stream->next_packet = stream->packet + stream->packet_size;
			error = asf_read_packet_header(stream);
			if (error == k_asf_read_failed)
			{
				stream->next_packet = stream->packet;      // Retry this same packet when more input arrives.
				return k_asf_wait;
			}
			if (error != 0)
				return k_asf_bad_header;
			// a packet with opaque data is passed over: the state stays, and the next packet comes
			if (!stream->header.has_correction || !stream->header.has_opaque_data)
			{
				stream->state = _stream_payload_header;
				stream->payload_index = 0;
			}
			break;
		case _stream_compressed_payload:
			if (stream->payload.payload_stream != stream->stream_number)
			{
				stream->state = _stream_payload_done;
				break;
			}
			stream->payload.sub_payload_used = 0;      // The first byte of compressed data gives the size of the first sub-payload.
			stream->read_position = stream->data_offset + stream->packet;
			stream->payload.sub_payload_state = _sub_payload_first;
			BEGIN_PAYLOAD
		case _stream_payload_header:
			if (stream->payload_index >= stream->header.payload_count)
			{
				stream->state = _stream_packet;
				break;
			}
			if (asf_read_payload_header(stream) != 0)
			{
				stream->state = _stream_payload_done;
				break;
			}
			// where the data begins: after the header, whose size is the total without the data
			stream->data_offset = stream->payload.payload_total_size - stream->payload.payload_size + stream->payload.payload_offset;
			if (stream->payload.replicated_size != k_compressed_payload)
			{
				stream->state = _stream_payload;
				stream->payload.is_compressed = 0;
			}
			else
			{
				stream->state = _stream_compressed_payload;
				stream->payload.is_compressed = 1;
			}
			break;
		case _stream_payload:
			if (stream->payload.payload_stream != stream->stream_number)
			{
				stream->state = _stream_payload_done;
				break;
			}
			stream->read_position = stream->data_offset + stream->packet;      // Set aside the first superframe for the decoder.
			stream->payload_left = stream->payload.payload_size - stream->superframe_size;   // nothing checks that it holds whole superframes
			BEGIN_PAYLOAD
		case _stream_payload_done:
			stream->payload_index++;
			stream->state = _stream_payload_header;
			break;
		default:
			return k_asf_bad_state;
		}
	}
}

// Closes the parser and its decoder, frees everything and sets `*out` to null, which it may be already. Returns 0.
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

// Closes the parser in `*out`, if there is one, and makes a new one, which gets its data from `reader` (see asf_read). asf_open comes
// next. Returns 0, or k_asf_failed if there is no memory.
// @retail 0x3880de
dword __stdcall asf_create(s_stream **out, void *reader)
{
	s_stream *stream;

	asf_close(out);
	stream = (s_stream *)malloc(sizeof(s_stream));
	if (stream == 0)
		return k_asf_failed;
	memset(stream, 0, sizeof(s_stream));
	stream->packet_reader = reader;
	stream->header_reader = reader;
	stream->state = _stream_created;
	*out = stream;
	return 0;
}

// Copies the stream format and packet range. An unknown sample rate leaves only the version and channel count
// in the output and returns k_asf_unsupported. A null argument returns k_asf_bad_argument.
// @retail 0x38812a
dword __stdcall asf_get_info(s_stream *stream, s_stream_info *info)
{
	if (stream == 0 || info == 0)
		return k_asf_bad_argument;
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
	default: return k_asf_unsupported;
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

// Goes to the packet for a time in milliseconds, calculated as if all packets lasted equally long; a time after the end goes to the end. In
// place of a packet whose number is a multiple of 16, other than 0, it takes the one after it. Returns the time that was reached: that of
// the object in the packet's first payload, of whatever stream it is, less the preroll. At the end, on a read failure,
// with opaque correction data or with a compressed first payload, the result is the duration of the stream.
// As in the original a payload with an unknown object time can give k_asf_unknown_time less the preroll, about 49 days.
// The calculation uses whole milliseconds per packet.
// Errors look like times, see c_audio_file::seek.
// @retail 0x388463
dword __stdcall asf_seek(s_stream *stream, dword time)
{
	dword index, result;

	if (stream == 0 || stream->decoder == 0)
		return k_asf_bad_argument;
	// the packet for this time
	index = 0;
	if (stream->duration > 0)
	{
		index = time / (stream->duration / stream->packet_count);     // ms for each packet
		if (index != 0 && (index & 0xf) == 0)            // skip positive multiples of 16 for an unknown reason
			index++;
	}
	// the time that it tells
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
			else if (stream->payload.replicated_size == k_compressed_payload)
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
	// playing goes on with this packet
	if (decoder_reset(stream->decoder) != 0)
		return k_asf_failed;
	stream->state = _stream_packet;
	stream->next_packet = stream->packet_size * index + stream->first_packet;
	return result;
}

// Has the decoder decode the next block; asf_take_samples then hands out its samples. Those of the block before must have been taken,
// else the decoder takes the stream for damaged. After bad data the decoder is reset, the rest of the payload is given up, and the same
// call goes on with the next one.
//
// Returns 0 even if there are no samples. If data runs out the next call can resume at the same place. A lost
// superframe is skipped without a reset. Other block decoding errors reset the decoder. Returns k_asf_end at
// the end of the stream, k_asf_failed if a superframe cannot be begun, else what asf_next_payload returns.
// If the data runs out in the last packet, that counts as the end of the stream, even if it would still come.
//
// So a packet that is not there has two results. If the decoder misses it while it fetches data the call returns 0, and the next call looks
// for the packet itself. A call that looks for it itself, also after asf_open, asf_seek and bad data, returns k_asf_wait.
// @retail 0x388533
dword __stdcall asf_decode_block(s_stream *stream)
{
	long result;

	if (stream == 0 || stream->decoder == 0)
		return k_asf_bad_argument;
	for (;;)      // Resume the saved step and stop after one block or when input runs out.
	{
		switch (stream->state)
		{
		case _stream_block:
			if (stream->waits_for == _waits_for_block)
			{
				// the block goes on; what comes after it is decided at _stream_superframe
				stream->state = _stream_superframe;
				stream->waits_for = _waits_for_nothing;
			}
			result = decoder_decode_block(stream->decoder);
			if (result == k_superframe_done)
				stream->is_superframe_done = 1;
			if (result == k_decoder_superframe_lost)      // Leave the next superframe for the next call.
			{
				result = 0;
				stream->is_superframe_done = 1;
				stream->state = _stream_superframe;
			}
			if (result == k_decoder_bad_data)      // Bad block data skips the rest of the payload.
			{
				decoder_reset(stream->decoder);
				stream->is_superframe_done = 1;
				stream->state = _stream_payload_done;
				break;
			}
			if (result == k_decoder_no_data)
			{
				if (stream->next_packet > stream->last_packet)
					goto end_of_stream;
				stream->waits_for = _waits_for_block;
			}
			else if (result != 0)
			{
				if (result == k_decoder_end)                     // the decoder never returns it
				{
end_of_stream:      // The block reader ran out of data past the last packet.
					return k_asf_end;
				}
				if (result != k_decoder_superframe_lost)             // always true, because it has become 0 above
				{
					if (result < 0)
						decoder_reset(stream->decoder);
					stream->state = _stream_superframe;
				}
			}
			return 0;
		case _stream_superframe:
			if (stream->waits_for == _waits_for_block)
			{
				stream->state = _stream_block;
				break;
			}
			// the present superframe has more blocks
			if (stream->is_superframe_done != 1 && stream->waits_for != _waits_for_superframe && stream->has_superframe)
			{
				stream->state = _stream_block;
				break;
			}
			// the next one begins, or its header is tried again
			if (stream->waits_for == _waits_for_superframe)
				stream->waits_for = _waits_for_nothing;
			else if (stream->is_superframe_done == 1)
				stream->is_superframe_done = 0;
			stream->has_superframe = 1;
			result = decoder_begin_superframe(stream->decoder);
			if (result == k_decoder_no_data)
			{
				if (stream->next_packet > stream->last_packet)
					return k_asf_end;
				stream->waits_for = _waits_for_superframe;
				return 0;
			}
			if (result == k_decoder_superframe_lost)
				result = 0;
			if (result < 0)
				return k_asf_failed;
			stream->state = _stream_block;
			break;
		default:      // Packet and payload states must find audio before the decoder can proceed.
			result = asf_next_payload(stream);
			if (result != 0)
				return result;
			break;
		}
	}
}

// Hands out samples of the block and returns their number for each channel, or 0 if there are none or if the stream, its decoder or `left`
// is null. `count` is the number that is wanted for each channel, up to 65,535: of a larger one only the lower 16 bits limit the samples,
// but the size of the buffer is calculated from all of it. The channels alternate in `left`. But if a stereo stream gets a `right` that is
// neither null nor left + 1, it hands out at most half of `count` and takes the channels apart into the two buffers; `left` must have room
// for both anyway, because the samples come there first.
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
		if (decoder_take_samples(stream->decoder, &got, left, stream->channels * count * k_bytes_per_sample) == 0 && got > 0)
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
		decoder_take_samples(stream->decoder, &got, left, stream->channels * count * k_bytes_per_sample);
	stream->samples_done += got;
	return got;
}

// Three parts of asf_feed_decoder that are in it twice. Macros, because they leave the function or work on its variables.

// Begins the next sub-payload: reads the byte with its size and prepares its first superframe. Does not check whether the byte is there,
// see asf_feed_decoder.
#define BEGIN_SUB_PAYLOAD \
	READ_PACKET(stream->read_position, 1); \
	stream->read_position++; \
	stream->superframe_left = stream->superframe_size; \
	stream->is_new_superframe = 1; \
	stream->payload.sub_payload_size = *data; \
	stream->payload.sub_payload_left = stream->payload.sub_payload_size; \
	if (stream->payload.sub_payload_left > 0) \
		stream->payload.sub_payload_left -= (word)stream->superframe_left;

// Looks for the next payload of the stream and puts stream->state back to `state`. Leaves the function if its packet is not there yet.
#define GO_TO_NEXT_PAYLOAD \
	stream->state = _stream_payload_done; \
	error = asf_next_payload(stream); \
	if (error == k_asf_wait) \
	{ \
		*size = 0; \
		return 0; \
	} \
	stream->state = state;

// Hands out the next piece of the current superframe and leaves the function.
#define RETURN_PIECE \
	if (stream->superframe_left < k_piece_size) \
		wanted = stream->superframe_left; \
	*size = asf_read(stream, stream->packet_reader, stream->read_position, wanted, out); \
	memcpy(copy, *out, *size); \
	*out = copy; \
	stream->read_position += *size; \
	stream->superframe_left -= *size; \
	if (stream->is_protected) \
		return k_data_new_superframe; \
	if (stream->is_new_superframe != 0) \
	{ \
		stream->is_new_superframe = 0; \
		return k_data_new_superframe; \
	} \
	return 0;

// The data_callback of the decoder: copies the next piece of the current superframe to `copy`, at most 128 bytes, points `out` to it
// and sets `size` to its bytes. Returns k_data_new_superframe for the first piece of a superframe and 0 for the others, or E_INVALIDARG
// if one of the first three parameters is null. `size` is 0 if there is nothing: the data is not there yet, the stream has ended or has an
// error, or an ordinary payload follows on a compressed one (see below). The result can be either of the first two then and means nothing.
//
// The two arms of the outer switch do the same for the two kinds of payloads. superframe_left counts what is left of the superframe;
// after it there may be more superframes in the payload (payload_left) or in the sub-payload (sub_payload_left). When these are used up
// asf_next_payload looks for the next payload. It moves stream->state on, which belongs to asf_decode_block during this call, so the
// state is put back afterward; but not if the packet is not there yet, so that asf_decode_block looks for it the next time.
//
// Three things go wrong. As in the original the first piece of a superframe counts as handed out even if its data was not there yet: when
// it comes the result is 0 instead of k_data_new_superframe, so that the decoder does not learn that a superframe begins, and loses it or
// takes its header for sound. As in the original an ordinary payload that follows on a compressed one is only found and brings nothing in
// this call; the next call brings its data, but if it is in the last packet asf_decode_block takes the empty call for the end of the
// stream, and that sound is not heard. As in the original the reader takes the
// size byte of each sub-payload without checking whether the read succeeded.
// @retail 0x388777
long __stdcall asf_feed_decoder(byte **out, dword *size, void *context, byte *copy)
{
	s_stream *stream = (s_stream *)context;
	dword wanted = k_piece_size;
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
	// Return one piece per call. Start over here if an ordinary payload gives way to a compressed one.
	for (;;)
	{
		switch (stream->payload.is_compressed)
		{
		case 1:
			// Follow the sub-payload state until a piece is ready, an ordinary payload appears or input fails.
			for (;;)
			{
				switch (stream->payload.sub_payload_state)
				{
				case _sub_payload_first:
					BEGIN_SUB_PAYLOAD
					// a total that is equal to the size does not count the byte with the size
					if (stream->payload.sub_payload_total > stream->payload.sub_payload_size)
						stream->payload.sub_payload_used = stream->payload.sub_payload_size + 1;
					else if (stream->payload.sub_payload_total == stream->payload.sub_payload_size)
						stream->payload.sub_payload_used = stream->payload.sub_payload_size;
					stream->payload.sub_payload_state = _sub_payload_data;
					break;
				case _sub_payload_data:
					// Finish the current superframe before looking for the next size byte.
					if (stream->superframe_left == 0)
					{
						if (stream->payload.sub_payload_left == 0)
						{
							stream->payload.sub_payload_state = _sub_payload_next;
							break;
						}
						if (stream->superframe_left == 0)            // as in the original asked twice: the next `return` is never reached
						{
							if (stream->payload.sub_payload_left == 0)
								return k_data_new_superframe;
							if (stream->payload.sub_payload_left > 0)
								stream->payload.sub_payload_left -= (word)stream->superframe_size;
							stream->superframe_left = stream->superframe_size;
							stream->is_new_superframe = 1;
						}
					}
					RETURN_PIECE
				case _sub_payload_next:
					if (stream->payload.sub_payload_total > stream->payload.sub_payload_used)
					{
						BEGIN_SUB_PAYLOAD
						stream->payload.sub_payload_used += stream->payload.sub_payload_size + 1;
						stream->payload.sub_payload_state = _sub_payload_data;
						break;
					}
					stream->payload.sub_payload_state = _sub_payloads_done;
					break;
				case _sub_payloads_done:
					// Save the block decoder's place while looking for another payload.
					state = stream->state;
					stream->payload_left = 0;
					stream->payload.sub_payload_state = _sub_payload_none;
					stream->payload.is_compressed = 0;
					GO_TO_NEXT_PAYLOAD
					if (error != 0)
						return k_data_new_superframe;
					break;
				default:                                 // _sub_payload_none: the payload found above is an ordinary one
					return k_data_new_superframe;
				}
			}
		default:
			// An ordinary payload holds superframes directly. Fetch another payload only when both counts run out.
			if (stream->superframe_left == 0)
			{
				if (stream->payload_left == 0)
				{
					state = stream->state;
					GO_TO_NEXT_PAYLOAD
					if (stream->payload.is_compressed == 1)
						continue;
					if (error != 0)
						return k_data_new_superframe;
				}
				if (stream->superframe_left == 0)
				{
					if (stream->payload_left == 0)
						return k_data_new_superframe;
					stream->payload_left -= stream->superframe_size;
					stream->superframe_left = stream->superframe_size;
					stream->is_new_superframe = 1;
				}
			}
			RETURN_PIECE
		}
	}
	return 0;
}

// Reads the header of the file and opens a decoder for its audio stream; the first packet comes next. Returns 0, k_asf_read_failed for
// any trouble with the header, k_asf_unsupported for a format that the decoder does not know, k_asf_failed if the decoder fails for
// another reason, and k_asf_bad_protection if the stream is protected by something else than "DRM". A stream protected by "DRM" can be
// opened, but gives no data (k_asf_protected).
// @retail 0x388aa9
dword __stdcall asf_open(s_stream *stream)
{
	long result;

	if (asf_read_header(stream, 1) != 0)
		return k_asf_read_failed;
	result = decoder_open(&stream->decoder, stream, asf_feed_decoder, stream->version, (word)stream->superframe_samples,
		(word)stream->sample_rate, stream->channels, (word)stream->byte_rate, (word)stream->superframe_size, stream->options, 0);
	if (result == k_decoder_unsupported)
		return k_asf_unsupported;
	if (result != 0)
		return k_asf_failed;
	stream->is_protected = 0;
	if (stream->secret_size > 0)
	{
		if (stream->protection[0] != 'D' || stream->protection[1] != 'R' || stream->protection[2] != 'M' || stream->protection[3] != 0)
			return k_asf_bad_protection;
		stream->is_protected = 1;
	}

	stream->last_packet = stream->data_start;
	if (stream->packet_count > 0)
		stream->last_packet = (stream->packet_count - 1) * stream->packet_size + stream->data_start;
	stream->packet = stream->first_packet;
	stream->next_packet = stream->first_packet;
	stream->state = _stream_packet;
	return 0;
}
