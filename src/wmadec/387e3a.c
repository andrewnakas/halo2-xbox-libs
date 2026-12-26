// The parser of the stream file: walks the packets and their payloads, feeds the decoder through a callback,
// and reads the objects of the header (file, stream, texts, attributes, protection).
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

typedef struct s_guid
{
	dword a;
	word b;
	word c;
	byte d[8];
} s_guid;

typedef struct s_size { dword low, high; } s_size;

extern const s_guid data_39259c;     // the header object
extern const s_guid data_3925ac;     // file properties
extern const s_guid data_3925bc;     // stream properties
extern const s_guid data_3925cc;     // texts
extern const s_guid data_3925fc;     // error correction: none
extern const s_guid data_39260c;     // error correction: audio spread
extern const s_guid data_39261c;     // stream type: audio
extern const s_guid data_39262c;     // protection
extern const s_guid data_39263c;     // attributes
extern const s_guid data_39265c;
extern const s_guid data_39266c;     // stream properties, other form

dword __stdcall function_388c29(s_stream *stream, s_guid *id, s_size *size);
dword __stdcall function_388ce0(s_stream *stream, dword load);
dword __stdcall function_388dd1(s_stream *stream, dword size, dword load);
dword __stdcall function_388e8a(s_stream *stream, dword size, dword load);
dword __stdcall function_389181(s_stream *stream, dword size);
dword __stdcall function_389387(s_stream *stream, dword size);
dword __stdcall function_389427(s_stream *stream, dword size);
dword __stdcall function_389779(s_stream *stream, dword size);
dword __stdcall function_38985a(s_stream *stream, dword load);

#define READ_HEADER(at, count) function_387cea(stream, stream->header_reader, (at), (count), &data)
#define READ_PACKET(at, count) function_387cea(stream, stream->packet_reader, (at), (count), &data)
#define SAME(x, y) (memcmp(&(y), &(x), sizeof(s_guid)) == 0)

#define GET_DWORD(to) ((to) = *(dword *)data, data += 4)
#define GET_WORD(to) ((to) = *(word *)data, data += 2)
#define GET_BYTE(to) ((to) = *data, data++)
#define GET_GUID(to) \
	GET_DWORD((to).a); \
	GET_WORD((to).b); \
	GET_WORD((to).c); \
	GET_BYTE((to).d[0]); \
	GET_BYTE((to).d[1]); \
	GET_BYTE((to).d[2]); \
	GET_BYTE((to).d[3]); \
	GET_BYTE((to).d[4]); \
	GET_BYTE((to).d[5]); \
	GET_BYTE((to).d[6]); \
	GET_BYTE((to).d[7])

// moves on to the next block of the stream's own payloads; 0 when there is one
static dword next_block_387e3a(s_stream *stream)
{
	dword error;

	for (;;)
	{
		switch (stream->state)
		{
		case 3:
			if (stream->next_packet > stream->last_packet)
				return 6;
			stream->packet = stream->next_packet;
			stream->next_packet = stream->packet + stream->packet_size;
			error = function_3899c3(stream);
			if (error == 3)
			{
				stream->next_packet = stream->packet;
				return 0x12;
			}
			if (error != 0)
				return 4;
			if (!stream->header.has_correction || !stream->header.has_opaque_data)
			{
				stream->state = 4;
				stream->payload_index = 0;
			}
			break;
		case 9:
			if (stream->payload.payload_stream != stream->stream_number)
			{
				stream->state = 8;
				break;
			}
			stream->payload.sub_payload_used = 0;
			stream->read_position = stream->data_offset + stream->packet;
			stream->payload.sub_payload_state = 1;
			stream->is_new_block = 1;
			stream->block_left = stream->block_size;
			if (stream->is_protected)
				return 0xe;
			stream->state = 6;
			return 0;
		case 4:
			if (stream->payload_index >= stream->header.payload_count)
			{
				stream->state = 3;
				break;
			}
			if (function_389dcb(stream) != 0)
			{
				stream->state = 8;
				break;
			}
			stream->data_offset = stream->payload.payload_header_size - stream->payload.payload_size + stream->payload.payload_offset;
			if (stream->payload.replicated_size != 1)
			{
				stream->state = 5;
				stream->payload.is_compressed = 0;
			}
			else
			{
				stream->state = 9;
				stream->payload.is_compressed = 1;
			}
			break;
		case 5:
			if (stream->payload.payload_stream != stream->stream_number)
			{
				stream->state = 8;
				break;
			}
			stream->read_position = stream->data_offset + stream->packet;
			stream->object_left = stream->payload.payload_size - stream->block_size;
			stream->is_new_block = 1;
			stream->block_left = stream->block_size;
			if (stream->is_protected)
				return 0xe;
			stream->state = 6;
			return 0;
		case 8:
			stream->payload_index++;
			stream->state = 4;
			break;
		default:
			return 0x11;
		}
	}
}

dword __stdcall function_387ff7(s_stream **out)
{
	s_stream *stream = *out;
	dword i;

	if (stream != 0)
	{
		function_38a13f(&stream->decoder);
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

dword __stdcall function_3880de(s_stream **out, void *reader)
{
	s_stream *stream;

	function_387ff7(out);
	stream = (s_stream *)malloc(sizeof(s_stream));
	if (stream == 0)
		return 1;
	memset(stream, 0, sizeof(s_stream));
	stream->packet_reader = reader;
	stream->header_reader = reader;
	stream->state = 1;
	*out = stream;
	return 0;
}

dword __stdcall function_38812a(s_stream *stream, s_stream_info *info)
{
	if (stream == 0 || info == 0)
		return 2;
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
	default: return 7;
	}
	info->duration = stream->duration;
	info->packet_size = stream->packet_size;
	info->first_packet = stream->data_start;
	info->last_packet = stream->last_packet;
	info->is_protected = stream->is_protected;
	info->field_20 = stream->extra_size;
	info->bit_rate = stream->byte_rate * 8;
	return 0;
}

#define MINIMUM(a, b) ((a) < (b) ? (a) : (b))

dword __stdcall function_388205(s_stream *stream, s_texts *texts)
{
	dword position;
	int size;

	if (stream == 0 || texts == 0)
		return 2;
	if (stream->texts == 0)
	{
		texts->title_size = 0;
		texts->author_size = 0;
		texts->copyright_size = 0;
		texts->description_size = 0;
		texts->rating_size = 0;
		return 0;
	}
	if (texts->title_size > 0)
	{
		if (texts->title != 0)
		{
			if (stream->title_size > 0)
			{
				size = MINIMUM(stream->title_size, texts->title_size);
				if (function_388bb6(stream, stream->texts, size, texts->title) != size)
					return 3;
			}
			else
			{
				texts->title[1] = 0;
				texts->title[0] = 0;
			}
		}
		texts->title_size = stream->title_size;
	}
	if (texts->author_size > 0)
	{
		if (texts->author != 0)
		{
			if (stream->author_size > 0)
			{
				position = stream->texts + stream->title_size;
				size = MINIMUM(stream->author_size, texts->author_size);
				if (function_388bb6(stream, position, size, texts->author) != size)
					return 3;
			}
			else
			{
				texts->author[1] = 0;
				texts->author[0] = 0;
			}
		}
		texts->author_size = stream->author_size;
	}
	if (texts->copyright_size > 0)
	{
		if (texts->copyright != 0)
		{
			if (stream->copyright_size > 0)
			{
				position = stream->texts + stream->title_size + stream->author_size;
				size = MINIMUM(stream->copyright_size, texts->copyright_size);
				if (function_388bb6(stream, position, size, texts->copyright) != size)
					return 3;
			}
			else
			{
				texts->copyright[1] = 0;
				texts->copyright[0] = 0;
			}
		}
		texts->copyright_size = stream->copyright_size;
	}
	if (texts->description_size > 0)
	{
		if (texts->description != 0)
		{
			if (stream->description_size > 0)
			{
				position = stream->texts + stream->title_size + stream->author_size + stream->copyright_size;
				size = MINIMUM(stream->description_size, texts->description_size);
				if (function_388bb6(stream, position, size, texts->description) != size)
					return 3;
			}
			else
			{
				texts->description[1] = 0;
				texts->description[0] = 0;
			}
		}
		texts->description_size = stream->description_size;
	}
	if (texts->rating_size > 0)
	{
		if (texts->rating != 0)
		{
			if (stream->rating_size > 0)
			{
				position = stream->texts + stream->title_size + stream->author_size + stream->copyright_size + stream->description_size;
				size = MINIMUM(stream->rating_size, texts->rating_size);
				if (function_388bb6(stream, position, size, texts->rating) != size)
					return 3;
			}
			else
			{
				texts->rating[1] = 0;
				texts->rating[0] = 0;
			}
		}
		texts->rating_size = stream->rating_size;
	}
	return 0;
}

dword __stdcall function_388463(s_stream *stream, dword time)
{
	dword index, result;

	if (stream == 0 || stream->decoder == 0)
		return 2;
	index = 0;
	if (stream->duration > 0)
	{
		index = time / (stream->duration / stream->packet_count);
		if (index != 0 && (index & 0xf) == 0)
			index++;
	}
	if (index < stream->packet_count)
	{
		stream->packet = stream->packet_size * index + stream->first_packet;
		if (function_3899c3(stream) != 0)
			result = stream->duration;
		else if (stream->header.has_correction && stream->header.has_opaque_data)
			result = stream->duration;
		else
		{
			stream->payload_index = 0;
			if (function_389dcb(stream) != 0)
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
	if (function_38a16b(stream->decoder) != 0)
		return 1;
	stream->state = 3;
	stream->next_packet = stream->packet_size * index + stream->first_packet;
	return result;
}

dword __stdcall function_388533(s_stream *stream)
{
	long result;

	if (stream == 0 || stream->decoder == 0)
		return 2;
	for (;;)
	{
		switch (stream->state)
		{
		case 7:
			if (stream->field_15c == 1)
			{
				stream->state = 6;
				stream->field_15c = 0;
			}
			result = function_38a1a7(stream->decoder);
			if (result == 4)
				stream->field_15d = 1;
			if (result == 0x80040001)
			{
				result = 0;
				stream->field_15d = 1;
				stream->state = 6;
			}
			if (result == 0x80040002)
			{
				function_38a16b(stream->decoder);
				stream->field_15d = 1;
				stream->state = 8;
				break;
			}
			if (result == 0x80040004)
			{
				if (stream->next_packet > stream->last_packet)
					goto end_of_stream;
				stream->field_15c = 1;
			}
			else if (result != 0)
			{
				if (result == 5)
				{
end_of_stream:
					return 6;
				}
				if (result != 0x80040001)
				{
					if (result < 0)
						function_38a16b(stream->decoder);
					stream->state = 6;
				}
			}
			return 0;
		case 6:
			if (stream->field_15c == 1)
			{
				stream->state = 7;
				break;
			}
			if (stream->field_15d != 1 && stream->field_15c != 2 && stream->field_15e)
			{
				stream->state = 7;
				break;
			}
			if (stream->field_15c == 2)
				stream->field_15c = 0;
			else if (stream->field_15d == 1)
				stream->field_15d = 0;
			stream->field_15e = 1;
			result = function_38a189(stream->decoder);
			if (result == 0x80040004)
			{
				if (stream->next_packet > stream->last_packet)
					return 6;
				stream->field_15c = 2;
				return 0;
			}
			if (result == 0x80040001)
				result = 0;
			if (result < 0)
				return 1;
			stream->state = 7;
			break;
		default:
			result = next_block_387e3a(stream);
			if (result != 0)
				return result;
			break;
		}
	}
}

dword __stdcall function_3886b0(s_stream *stream, short *left, short *right, dword count)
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
		if (function_38a1cc(stream->decoder, &got, left, stream->channels * count * 2) == 0 && got > 0)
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
		function_38a1cc(stream->decoder, &got, left, stream->channels * count * 2);
	stream->samples_done += got;
	return got;
}

// the decoder's reader: hands out up to 0x80 bytes of the current block, copied; 3 = the first part of a new block
// or nothing more now, 0 = goes on
long __stdcall function_388777(byte **out, dword *size, void *context, byte *copy)
{
	s_stream *stream = (s_stream *)context;
	dword wanted = 0x80;
	byte *data = 0;
	dword state, error;

	if (stream == 0 || out == 0 || size == 0)
	{
		if (out != 0)
			*out = 0;
		if (size != 0)
			*size = 0;
		return 0x80070057;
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
				case 1:
					READ_PACKET(stream->read_position, 1);
					stream->read_position++;
					stream->block_left = stream->block_size;
					stream->is_new_block = 1;
					stream->payload.sub_payload_size = *data;
					stream->payload.sub_payload_left = stream->payload.sub_payload_size;
					if (stream->payload.sub_payload_left > 0)
						stream->payload.sub_payload_left -= (word)stream->block_left;
					if (stream->payload.sub_payload_total > stream->payload.sub_payload_size)
						stream->payload.sub_payload_used = stream->payload.sub_payload_size + 1;
					else if (stream->payload.sub_payload_total == stream->payload.sub_payload_size)
						stream->payload.sub_payload_used = stream->payload.sub_payload_size;
					stream->payload.sub_payload_state = 2;
					break;
				case 2:
					if (stream->block_left == 0)
					{
						if (stream->payload.sub_payload_left == 0)
						{
							stream->payload.sub_payload_state = 3;
							break;
						}
						if (stream->block_left == 0)
						{
							if (stream->payload.sub_payload_left == 0)
								return 3;
							if (stream->payload.sub_payload_left > 0)
								stream->payload.sub_payload_left -= (word)stream->block_size;
							stream->block_left = stream->block_size;
							stream->is_new_block = 1;
						}
					}
					if (stream->block_left < 0x80)
						wanted = stream->block_left;
					*size = function_387cea(stream, stream->packet_reader, stream->read_position, wanted, out);
					memcpy(copy, *out, *size);
					*out = copy;
					stream->read_position += *size;
					stream->block_left -= *size;
					if (stream->is_protected)
						return 3;
					if (stream->is_new_block != 0)
					{
						stream->is_new_block = 0;
						return 3;
					}
					return 0;
				case 3:
					if (stream->payload.sub_payload_total > stream->payload.sub_payload_used)
					{
						READ_PACKET(stream->read_position, 1);
						stream->read_position++;
						stream->block_left = stream->block_size;
						stream->is_new_block = 1;
						stream->payload.sub_payload_size = *data;
						stream->payload.sub_payload_left = stream->payload.sub_payload_size;
						if (stream->payload.sub_payload_left > 0)
							stream->payload.sub_payload_left -= (word)stream->block_left;
						stream->payload.sub_payload_used += stream->payload.sub_payload_size + 1;
						stream->payload.sub_payload_state = 2;
						break;
					}
					stream->payload.sub_payload_state = 4;
					break;
				case 4:
					state = stream->state;
					stream->object_left = 0;
					stream->payload.sub_payload_state = 0;
					stream->payload.is_compressed = 0;
					stream->state = 8;
					error = next_block_387e3a(stream);
					if (error == 0x12)
					{
						*size = 0;
						return 0;
					}
					stream->state = state;
					if (error != 0)
						return 3;
					break;
				default:
					return 3;
				}
			}
		default:
			if (stream->block_left == 0)
			{
				if (stream->object_left == 0)
				{
					state = stream->state;
					stream->state = 8;
					error = next_block_387e3a(stream);
					if (error == 0x12)
					{
						*size = 0;
						return 0;
					}
					stream->state = state;
					if (stream->payload.is_compressed == 1)
						continue;
					if (error != 0)
						return 3;
				}
				if (stream->block_left == 0)
				{
					if (stream->object_left == 0)
						return 3;
					stream->object_left -= stream->block_size;
					stream->block_left = stream->block_size;
					stream->is_new_block = 1;
				}
			}
			if (stream->block_left < 0x80)
				wanted = stream->block_left;
			*size = function_387cea(stream, stream->packet_reader, stream->read_position, wanted, out);
			memcpy(copy, *out, *size);
			*out = copy;
			stream->read_position += *size;
			stream->block_left -= *size;
			if (stream->is_protected)
				return 3;
			if (stream->is_new_block != 0)
			{
				stream->is_new_block = 0;
				return 3;
			}
			return 0;
		}
	}
	return 0;
}

dword __stdcall function_388aa9(s_stream *stream)
{
	long result;

	if (function_38985a(stream, 1) != 0)
		return 3;
	result = function_38a0c5(&stream->decoder, stream, function_388777, stream->version, (word)stream->block_samples,
		(word)stream->sample_rate, stream->channels, (word)stream->byte_rate, (word)stream->block_size, stream->options, 0);
	if (result == 0x80040000)
		return 7;
	if (result != 0)
		return 1;
	stream->is_protected = 0;
	if (stream->secret_size > 0)
	{
		if (stream->protection[0] != 'D' || stream->protection[1] != 'R' || stream->protection[2] != 'M' || stream->protection[3] != 0)
			return 0xc;
		stream->is_protected = 1;
	}
	stream->last_packet = stream->data_start;
	if (stream->packet_count > 0)
		stream->last_packet = (stream->packet_count - 1) * stream->packet_size + stream->data_start;
	stream->packet = stream->first_packet;
	stream->next_packet = stream->first_packet;
	stream->state = 3;
	return 0;
}

// a time in units of 100 ns as milliseconds
dword __stdcall function_388b7d(s_size time)
{
	return time.low / 10000 + function_3901a2(time.high * 429496.7296f);
}

dword __stdcall function_388bb6(s_stream *stream, dword position, dword size, byte *to)
{
	dword done = 0;
	dword count, got;
	byte *data;

	if (to == 0)
		return 0;
	while (size > 0)
	{
		count = size > 0x80 ? 0x80 : size;
		got = READ_HEADER(position, count);
		if (got != count)
			return 0;
		memcpy(to, data, got);
		to += got;
		position += got;
		size -= got;
		done += got;
	}
	return done;
}

dword __stdcall function_388c29(s_stream *stream, s_guid *id, s_size *size)
{
	byte *data;

	if (stream == 0)
		return 2;
	if (READ_HEADER(stream->packet, 0x18) != 0x18)
		return 3;
	stream->packet += 0x18;
	GET_GUID(*id);
	*size = *(s_size *)data;
	return 0;
}

dword __stdcall function_388ce0(s_stream *stream, dword load)
{
	s_guid id;
	s_size size;
	byte *data;
	byte reserved;

	if (stream == 0)
		return 2;
	if (READ_HEADER(stream->packet, 0x1e) != 0x1e)
		return 3;
	stream->packet += 0x1e;
	GET_GUID(id);
	size = *(s_size *)data;
	data += 0xc;
	GET_BYTE(reserved);
	if (SAME(id, data_39259c) && reserved == 1 && *data == 2)
	{
		stream->first_packet = size.low;
		return 0;
	}
	return 4;
}

dword __stdcall function_388dd1(s_stream *stream, dword size, dword load)
{
	byte *data;
	s_size packets, duration, preroll;
	dword smallest, largest;

	if (stream == 0)
		return 2;
	size -= 0x18;
	if (size < 0x50)
		return 3;
	if (READ_HEADER(stream->packet, 0x50) != 0x50)
		return 3;
	data += 0x20;
	packets = *(s_size *)data;
	data += 0x10;
	duration = *(s_size *)data;
	data += 8;
	preroll = *(s_size *)data;
	data += 0xc;
	GET_DWORD(smallest);
	largest = *(dword *)data;
	data += 8;
	if (smallest != largest || (packets.low == 0 && packets.high == 0))
		return 1;
	stream->packet_size = largest;
	stream->packet_count = packets.low;
	stream->duration = function_388b7d(duration);
	stream->packet += size;
	stream->preroll = preroll.low;
	return 0;
}

dword __stdcall function_388e8a(s_stream *stream, dword size, dword load)
{
	byte *data;
	s_guid type, correction;
	dword type_size, correction_size, offset, count;
	word flags, options;

	if (stream == 0)
		return 2;
	size -= 0x18;
	if (size < 0x36)
		return 3;
	if (READ_HEADER(stream->packet, 0x36) != 0x36)
		return 3;
	offset = 0x36;
	GET_GUID(type);
	GET_GUID(correction);
	data += 8;
	GET_DWORD(type_size);
	GET_DWORD(correction_size);
	flags = *(word *)data;
	data += 6;
	if (SAME(type, data_39261c))
	{
		stream->stream_number = flags & 0x7f;
		if (type_size > 0)
		{
			if (type_size + 0x36 > size)
				return 3;
			count = READ_HEADER(stream->packet + 0x36, type_size);
			if (count != type_size)
				return 3;
			offset = count + 0x36;
			switch (*(word *)data)
			{
			case 0x160:
				if (type_size < 0x16)
					return 1;
				stream->version = 1;
				stream->sample_rate = *(dword *)(data + 4);
				stream->byte_rate = *(dword *)(data + 8);
				stream->block_size = *(word *)(data + 0xc);
				stream->channels = *(word *)(data + 2);
				options = *(word *)(data + 0x14);
				stream->options = options;
				stream->block_samples = *(word *)(data + 0x12);
				break;
			case 0x161:
				if (type_size < 0x1c)
					return 1;
				stream->version = 2;
				stream->sample_rate = *(dword *)(data + 4);
				stream->byte_rate = *(dword *)(data + 8);
				stream->block_size = *(word *)(data + 0xc);
				stream->channels = *(word *)(data + 2);
				options = *(word *)(data + 0x16);
				stream->block_samples = *(dword *)(data + 0x12);
				stream->options = options;
				break;
			default:
				return 1;
			}
		}
		if (correction_size > 0)
		{
			if (SAME(correction, data_39260c))
				count = 9;
			else if (SAME(correction, data_3925fc))
				count = 8;
			else
				return 1;
			if (count + offset > size)
				return 3;
			if (READ_HEADER(stream->packet + offset, count) != count)
				return 3;
			if (SAME(correction, data_39260c))
				stream->field_10 = *(dword *)data;
			else if (SAME(correction, data_3925fc))
			{
				stream->field_10 = (word)(dword)(data + 1) * data[0];
				if (data[0] > 1)
					return 1;
			}
			else
				return 1;
		}
		stream->field_10 = stream->field_10 / stream->block_size * stream->channels * stream->block_samples * 2;
	}
	stream->packet += size;
	return 0;
}

dword __stdcall function_389181(s_stream *stream, dword size)
{
	byte *data;
	dword offset, count, got, left;

	if (stream == 0)
		return 2;
	size -= 0x18;
	stream->secret_size = 0;
	if (size < 4)
		return 3;
	if (READ_HEADER(stream->packet, 4) != 4)
		return 3;
	offset = 4;
	GET_DWORD(stream->secret_size);
	count = stream->secret_size;
	if (count != 0)
	{
		if (count + offset > size)
			return 3;
		got = READ_HEADER(stream->packet + offset, count);
		if (got != count)
			return 3;
		offset += got;
		memcpy(stream->secret, data, got);
	}
	if (offset + 4 > size)
		return 3;
	if (READ_HEADER(stream->packet + offset, 4) != 4)
		return 3;
	offset += 4;
	GET_DWORD(count);
	if (count != 0)
	{
		if (count + offset > size)
			return 3;
		got = READ_HEADER(stream->packet + offset, count);
		if (got != count)
			return 3;
		offset += got;
		memcpy(stream->protection, data, got);
	}
	if (offset + 4 > size)
		return 3;
	if (READ_HEADER(stream->packet + offset, 4) != 4)
		return 3;
	offset += 4;
	GET_DWORD(count);
	if (count != 0)
	{
		if (count + offset > size)
			return 3;
		got = READ_HEADER(stream->packet + offset, count);
		if (got != count)
			return 3;
		offset += got;
		memcpy(stream->key_id, data, got);
	}
	if (offset + 4 > size)
		return 3;
	if (READ_HEADER(stream->packet + offset, 4) != 4)
		return 3;
	offset += 4;
	GET_DWORD(count);
	if (count != 0)
	{
		left = count;
		if (count + offset > size)
			return 3;
		while (left > 0)
		{
			got = READ_HEADER(stream->packet + offset, left);
			offset += got;
			left -= got;
		}
	}
	stream->packet += size;
	return 0;
}

dword __stdcall function_389387(s_stream *stream, dword size)
{
	byte *data;

	if (stream == 0)
		return 2;
	size -= 0x18;
	if (size < 0xa)
		return 3;
	if (READ_HEADER(stream->packet, 0xa) != 0xa)
		return 3;
	GET_WORD(stream->title_size);
	GET_WORD(stream->author_size);
	GET_WORD(stream->copyright_size);
	GET_WORD(stream->description_size);
	stream->rating_size = *(word *)data;
	stream->texts = stream->packet + 0xa;
	stream->packet += size;
	return 0;
}

dword __stdcall function_389427(s_stream *stream, dword size)
{
	s_attribute_list *list;
	byte *data;
	dword left, offset, total, part, got, done;
	word i;
	short value;
	int count;

	if (stream == 0)
		return 2;
	size -= 0x18;
	if (stream->attributes == 0)
	{
		list = (s_attribute_list *)malloc(sizeof(s_attribute_list));
		stream->attributes = list;
		if (list == 0)
			return 5;
		if (READ_HEADER(stream->packet, 2) != 2)
			return 3;
		left = size - 2;
		value = *(short *)data;
		data += 2;
		offset = 2;
		count = value;
		list->count = value;
		list->items = (s_attribute *)malloc(count * sizeof(s_attribute));
		if (list->items == 0)
			return 5;
		for (i = 0; i < count; i++)
		{
			got = READ_HEADER(stream->packet + offset, 2);
			if (got != 2)
				return 3;
			offset += got;
			list->items[i].name_size = *(short *)data;
			left -= 2;
			data += 2;
			if (left < (dword)(list->items[i].name_size + 4))
				return 3;
			list->items[i].name = 0;
			list->items[i].name = (word *)malloc(list->items[i].name_size);
			if (list->items[i].name == 0)
				return 5;
			total = list->items[i].name_size + 4;
			if (total > 0x80)
			{
				done = 0;
				do
				{
					part = 0x80;
					if (total <= 0x80)
						part = total;
					got = READ_HEADER(stream->packet + offset, part);
					if (got != part)
						return 3;
					memcpy(list->items[i].name + done, data, got);
					total -= got;
					offset += got;
					done += got;
				} while (total > 0);
			}
			else
			{
				got = READ_HEADER(stream->packet + offset, total);
				if (got != total)
					return 3;
				offset += got;
				memcpy(list->items[i].name, data, list->items[i].name_size);
			}
			data += list->items[i].name_size;
			left -= list->items[i].name_size;
			list->items[i].type = *(short *)data;
			data += 2;
			left -= 4;
			list->items[i].value_size = *(short *)data;
			data += 2;
			if (left < (dword)list->items[i].value_size)
				return 3;
			list->items[i].value = 0;
			list->items[i].value = (byte *)malloc(list->items[i].value_size);
			if (list->items[i].value == 0)
				return 5;
			total = list->items[i].value_size;
			if (total > 0x80)
			{
				done = 0;
				do
				{
					part = 0x80;
					if (total <= 0x80)
						part = total;
					got = READ_HEADER(stream->packet + offset, part);
					if (got != part)
						return 3;
					total -= got;
					memcpy(list->items[i].value + done, data, got);
					offset += got;
					done += got;
				} while (total > 0);
			}
			else
			{
				got = READ_HEADER(stream->packet + offset, total);
				if (got != total)
					return 3;
				offset += got;
				memcpy(list->items[i].value, data, list->items[i].value_size);
			}
			data += list->items[i].value_size;
			left -= list->items[i].value_size;
		}
	}
	stream->packet += size;
	return 0;
}

dword __stdcall function_389779(s_stream *stream, dword size)
{
	byte *data;
	dword left, offset, done, got;

	if (stream == 0)
		return 2;
	size -= 0x18;
	if (size < 8)
		return 3;
	if (READ_HEADER(stream->packet, 8) != 8)
		return 3;
	data += 4;
	GET_DWORD(stream->extra_size);
	offset = 8;
	left = stream->extra_size;
	if (left + 8 > size)
		return 7;
	stream->extra = (byte *)malloc(left);
	if (stream->extra == 0)
		return 5;
	done = 0;
	while (left != 0)
	{
		got = READ_HEADER(stream->packet + offset, left);
		memcpy(stream->extra + done, data, got);
		offset += got;
		left -= got;
		done += got;
		if (got == 0)
			return 1;
	}
	stream->packet += size;
	return 0;
}

dword __stdcall function_38985a(s_stream *stream, dword load)
{
	s_guid id;
	s_size size;
	dword error;

	if (stream == 0)
		return 2;
	stream->packet = 0;
	stream->texts = 0;
	stream->title_size = 0;
	stream->author_size = 0;
	stream->copyright_size = 0;
	stream->description_size = 0;
	stream->rating_size = 0;
	error = function_388ce0(stream, load);
	if (error != 0)
		return error;
	stream->first_packet += 0x32;
	stream->data_start = stream->first_packet;
	while (stream->packet < stream->data_start)
	{
		error = function_388c29(stream, &id, &size);
		if (error != 0)
			return error;
		if (SAME(id, data_3925ac))
		{
			error = function_388dd1(stream, size.low, load);
			if (error != 0)
				return error;
		}
		else if (SAME(id, data_3925bc) || SAME(id, data_39266c))
		{
			error = function_388e8a(stream, size.low, load);
			if (error != 0)
				return error;
		}
		else if (SAME(id, data_39262c))
		{
			error = function_389181(stream, size.low);
			if (error != 0)
				return error;
		}
		else if (SAME(id, data_3925cc))
		{
			error = function_389387(stream, size.low);
			if (error != 0)
				return error;
		}
		else if (SAME(id, data_39263c))
		{
			if (load)
			{
				error = function_389427(stream, size.low);
				if (error != 0)
					return error;
			}
			else
				stream->packet += size.low - 0x18;
		}
		else if (SAME(id, data_39265c))
		{
			error = function_389779(stream, size.low);
			if (error != 0)
				return error;
		}
		else
			stream->packet += size.low - 0x18;
	}
	return 0;
}

dword __stdcall function_3899c3(s_stream *stream)
{
	s_packet_header *header = &stream->header;
	byte *data;
	byte value;

	if (stream == 0)
		return 2;
	if (READ_PACKET(stream->packet, 1) != 1)
		return 3;
	header->has_opaque_data = 0;
	header->parse_offset = 0;
	value = *data;
	header->correction_size = 0;
	header->has_correction = (value & 0x80) == 0x80;
	if (header->has_correction)
	{
		if (value & 0x10)
		{
			header->has_opaque_data = 1;
			return 0;
		}
		if (value & 0x60)
			return 1;
		header->correction_size = value & 0xf;
		if (header->correction_size != 2)
			return 1;
		header->parse_offset = 3;
		READ_PACKET(stream->packet + header->parse_offset, 1);
		value = *data;
	}
	header->flags_offset = header->parse_offset;
	header->packet_length_type = (value >> 5) & 3;
	if (header->packet_length_type != 0 && header->packet_length_type != 2)
		return 1;
	header->padding_type = (value >> 3) & 3;
	if (header->padding_type == 3)
		return 1;
	header->sequence_type = (value >> 1) & 3;
	header->has_many_payloads = value & 1;
	header->parse_offset++;
	READ_PACKET(stream->packet + header->parse_offset, 1);
	value = *data;
	header->offset_size = 4;
	header->offset_type = 3;
	if (value != 0x5d)
	{
		if ((value & 0xc0) != 0x40)
			return 1;
		if ((value & 0x30) != 0x10)
			return 1;
		header->offset_type = (value >> 2) & 3;
		if (header->offset_type == 0)
			return 1;
		if (header->offset_type < 3)
			header->offset_size = header->offset_type;
		if ((value & 3) != 1)
			return 1;
	}
	header->parse_offset++;
	header->length_offset = header->parse_offset;
	switch (header->packet_length_type)
	{
	case 1:
		READ_PACKET(stream->packet + header->parse_offset, 1);
		header->packet_length = *data;
		header->parse_offset++;
		break;
	case 2:
		READ_PACKET(stream->packet + header->parse_offset, 2);
		header->packet_length = *(word *)data;
		header->parse_offset += 2;
		break;
	case 3:
		READ_PACKET(stream->packet + header->parse_offset, 4);
		header->packet_length = *(dword *)data;
		header->parse_offset += 4;
		break;
	}
	header->sequence_offset = header->parse_offset;
	switch (header->sequence_type)
	{
	case 1:
		READ_PACKET(stream->packet + header->parse_offset, 1);
		header->sequence = *data;
		header->parse_offset++;
		break;
	case 2:
		READ_PACKET(stream->packet + header->parse_offset, 2);
		header->sequence = *(word *)data;
		header->parse_offset += 2;
		break;
	case 3:
		READ_PACKET(stream->packet + header->parse_offset, 4);
		header->sequence = *(dword *)data;
		header->parse_offset += 4;
		break;
	}
	header->padding_offset = header->parse_offset;
	switch (header->padding_type)
	{
	case 1:
		READ_PACKET(stream->packet + header->parse_offset, 1);
		header->padding = *data;
		header->parse_offset++;
		break;
	case 2:
		READ_PACKET(stream->packet + header->parse_offset, 2);
		header->padding = *(word *)data;
		header->parse_offset += 2;
		break;
	case 3:
		READ_PACKET(stream->packet + header->parse_offset, 4);
		header->padding = *(dword *)data;
		header->parse_offset += 4;
		break;
	}
	if (READ_PACKET(header->parse_offset + stream->packet, 6) != 6)
		return 3;
	header->send_time = *(dword *)data;
	header->parse_offset += 4;
	header->send_duration = *(word *)(data + 4);
	header->parse_offset += 2;
	header->payload_length_type = 0;
	header->payload_length_size = 0;
	header->payload_flags_offset = 0;
	header->payload_count = 1;
	if (header->has_many_payloads)
	{
		if (READ_PACKET(stream->packet + header->parse_offset, 1) != 1)
			return 3;
		value = *data;
		header->payload_flags_offset = header->parse_offset;
		header->payload_length_type = value >> 6;
		if (header->payload_length_type != 2 && header->payload_length_type != 1)
			return 1;
		header->payload_length_size = header->payload_length_type;
		header->payload_count = value & 0x3f;
		if (header->payload_count == 0)
			return 1;
		header->parse_offset++;
	}
	return 0;
}
