// The header of the file: begin with asf_read_header, at the end.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"
#include "layout_checks.h"

typedef struct s_guid
{
	dword a;
	word b;
	word c;
	byte d[8];
} s_guid;
CHECK_SIZE(s_guid, 0x10);

typedef struct s_size { dword low, high; } s_size;
CHECK_SIZE(s_size, 0x8);

// The names are those of the public ASF specification, but for the three objects that it does not have.
extern const s_guid g_asf_header;
extern const s_guid g_asf_file_properties;
extern const s_guid g_asf_stream_properties;
extern const s_guid g_asf_content_description;       // the five texts
extern const s_guid g_asf_extended_description;      // names with values
extern const s_guid g_asf_content_encryption;        // protection
extern const s_guid g_asf_audio_media;               // a stream's kind: audio
extern const s_guid g_asf_audio_spread;              // a stream's error correction: the data is spread over several packets
extern const s_guid g_asf_other_correction;          // another one, not in the specification
extern const s_guid g_asf_other_stream_properties;   // not in the specification, is read like the stream properties
extern const s_guid g_asf_extra;                     // not in the specification

#define k_guid_size        0x10
#define k_object_head_size 0x18                 // of each object: a GUID and a size of 8 bytes
#define k_header_head_size 0x1e                 // of the header object: its head, the number of objects, two reserved bytes (1 and 2)
#define k_data_head_size   0x32                 // of the data object behind it, up to the first packet
#define k_file_properties_size   0x50
#define k_stream_properties_size 0x36           // without what belongs to the kind of stream
#define k_text_sizes_size  0xa
#define k_piece_size       0x80                 // the most that is read at once where a text or a name can be long
#define k_stream_number_mask     0x7f           // of the flags in the stream properties
#define k_audio_spread_size      8              // of the error correction data, without the silence behind it
#define k_other_correction_size  9

// The tags of the WAVE format, and the smallest sizes of the format.
#define k_wave_version_1      0x160
#define k_wave_version_2      0x161
#define k_wave_version_1_size 0x16
#define k_wave_version_2_size 0x1c

#define SAME(x, y) (memcmp(&(y), &(x), sizeof(s_guid)) == 0)

// Points `data` to a part of the header.
#define READ_HEADER(at, count) asf_read(stream, stream->header_reader, (at), (count), &data)

// Take the next value at `data`.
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

// Turns a time in units of 100 ns into milliseconds, without the fraction.
// @retail 0x388b7d
dword __stdcall asf_time_to_ms(s_size time)
{
	return time.low / 10000 + float_truncate(time.high * 429496.7296f);
}

// Copies `size` bytes at `position` of the file, 128 at a time. Returns `size`, or 0 if not all of them can be read or if `to`
// is null.
// @retail 0x388bb6
dword __stdcall asf_copy_from_header(s_stream *stream, dword position, dword size, byte *to)
{
	dword done = 0;
	dword count, got;
	byte *data;

	if (to == 0)
		return 0;
	while (size > 0)
	{
		count = size > k_piece_size ? k_piece_size : size;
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

// Copies the five texts of the header (UTF-16). The caller sets the size of each of its buffers in bytes, 0 for a text it does
// not want, and gets the size of the text; with a null buffer it gets the size alone. A text that is longer than the buffer is
// cut, without a zero at its end; the size is then still that of the whole text. An empty text becomes one zero character. If
// the file has no such object all sizes become 0 and the buffers stay as they are. k_asf_read_failed if a text cannot be read.
// @retail 0x388205
dword __stdcall asf_get_texts(s_stream *stream, s_texts *texts)
{
	dword position;
	int size;

	if (stream == 0 || texts == 0)
		return k_asf_bad_argument;
	if (stream->texts_position == 0)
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
				size = MIN(stream->title_size, texts->title_size);
				if (asf_copy_from_header(stream, stream->texts_position, size, texts->title) != size)
					return k_asf_read_failed;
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
				position = stream->texts_position + stream->title_size;
				size = MIN(stream->author_size, texts->author_size);
				if (asf_copy_from_header(stream, position, size, texts->author) != size)
					return k_asf_read_failed;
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
				position = stream->texts_position + stream->title_size + stream->author_size;
				size = MIN(stream->copyright_size, texts->copyright_size);
				if (asf_copy_from_header(stream, position, size, texts->copyright) != size)
					return k_asf_read_failed;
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
				position = stream->texts_position + stream->title_size + stream->author_size + stream->copyright_size;
				size = MIN(stream->description_size, texts->description_size);
				if (asf_copy_from_header(stream, position, size, texts->description) != size)
					return k_asf_read_failed;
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
				position = stream->texts_position + stream->title_size + stream->author_size + stream->copyright_size
					+ stream->description_size;
				size = MIN(stream->rating_size, texts->rating_size);
				if (asf_copy_from_header(stream, position, size, texts->rating) != size)
					return k_asf_read_failed;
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

// Reads the head of the next object: its GUID and its size in bytes, which counts the 24 bytes of this head too.
// k_asf_read_failed if it is not there.
// @retail 0x388c29
dword __stdcall asf_read_object_header(s_stream *stream, s_guid *id, s_size *size)
{
	byte *data;

	if (stream == 0)
		return k_asf_bad_argument;
	if (READ_HEADER(stream->packet, k_object_head_size) != k_object_head_size)
		return k_asf_read_failed;
	stream->packet += k_object_head_size;
	GET_GUID(*id);
	*size = *(s_size *)data;
	return 0;
}

// Reads the head of the header object, which holds all the others, and notes its size in first_packet. k_asf_bad_header if the
// file does not begin with one, k_asf_read_failed if it is too short. `load` is not used.
// @retail 0x388ce0
dword __stdcall asf_read_header_object(s_stream *stream, dword load)
{
	s_guid id;
	s_size size;
	byte *data;
	byte reserved;

	if (stream == 0)
		return k_asf_bad_argument;
	if (READ_HEADER(stream->packet, k_header_head_size) != k_header_head_size)
		return k_asf_read_failed;
	stream->packet += k_header_head_size;
	GET_GUID(id);
	size = *(s_size *)data;
	data += 0xc;
	GET_BYTE(reserved);
	if (SAME(id, g_asf_header) && reserved == 1 && *data == 2)
	{
		stream->first_packet = size.low;
		return 0;
	}
	return k_asf_bad_header;
}

// Reads the file properties: number and size of the packets, duration, preroll. k_asf_failed if there are no packets or if they
// differ in size, k_asf_read_failed if the object is too short or not there. `load` is not used.
// @retail 0x388dd1
dword __stdcall asf_read_file_properties(s_stream *stream, dword size, dword load)
{
	byte *data;
	s_size packets, duration, preroll;
	dword smallest, largest;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_head_size;
	if (size < k_file_properties_size)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet, k_file_properties_size) != k_file_properties_size)
		return k_asf_read_failed;
	data += 0x20;                                 // file id, size of the file, date
	packets = *(s_size *)data;
	data += 0x10;                                 // and the time for playing, which counts the preroll and is passed over
	duration = *(s_size *)data;                   // the time for sending
	data += 8;
	preroll = *(s_size *)data;
	data += 0xc;                                  // and flags
	GET_DWORD(smallest);
	largest = *(dword *)data;
	data += 8;
	if (smallest != largest || (packets.low == 0 && packets.high == 0))
		return k_asf_failed;
	stream->packet_size = largest;
	stream->packet_count = packets.low;
	stream->duration = asf_time_to_ms(duration);
	stream->packet += size;
	stream->preroll = preroll.low;
	return 0;
}

// Reads the properties of a stream. That of audio becomes the stream to be played, with its WAVE format; of several the last one
// counts. Streams that are not audio are passed over. k_asf_failed for a format that is not version 1 or 2 of the codec, for an
// unknown error correction and for data that is really spread over packets; k_asf_read_failed if the object is too short or not
// there. As in the original a superframe size of 0, or no format at all, leads to a division by zero. `load` is not used.
// @retail 0x388e8a
dword __stdcall asf_read_stream_properties(s_stream *stream, dword size, dword load)
{
	byte *data;
	s_guid type, correction;
	dword type_size, correction_size, offset, count;
	word flags, options;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_head_size;
	if (size < k_stream_properties_size)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet, k_stream_properties_size) != k_stream_properties_size)
		return k_asf_read_failed;
	offset = k_stream_properties_size;
	GET_GUID(type);
	GET_GUID(correction);
	data += 8;                                    // time offset
	GET_DWORD(type_size);
	GET_DWORD(correction_size);
	flags = *(word *)data;
	data += 6;
	if (SAME(type, g_asf_audio_media))
	{
		stream->stream_number = flags & k_stream_number_mask;
		if (type_size > 0)
		{
			if (type_size + k_stream_properties_size > size)
				return k_asf_read_failed;
			count = READ_HEADER(stream->packet + k_stream_properties_size, type_size);
			if (count != type_size)
				return k_asf_read_failed;
			offset = count + k_stream_properties_size;
			// WAVEFORMATEX: tag, channels, rate, bytes per second, block size, bits, size of the rest; from 0x12 on the codec's own
			switch (*(word *)data)
			{
			case k_wave_version_1:
				if (type_size < k_wave_version_1_size)
					return k_asf_failed;
				stream->version = 1;
				stream->sample_rate = *(dword *)(data + 4);
				stream->byte_rate = *(dword *)(data + 8);
				stream->superframe_size = *(word *)(data + 0xc);
				stream->channels = *(word *)(data + 2);
				options = *(word *)(data + 0x14);
				stream->options = options;
				stream->superframe_samples = *(word *)(data + 0x12);
				break;
			case k_wave_version_2:
				if (type_size < k_wave_version_2_size)
					return k_asf_failed;
				stream->version = 2;
				stream->sample_rate = *(dword *)(data + 4);
				stream->byte_rate = *(dword *)(data + 8);
				stream->superframe_size = *(word *)(data + 0xc);
				stream->channels = *(word *)(data + 2);
				options = *(word *)(data + 0x16);
				stream->superframe_samples = *(dword *)(data + 0x12);
				stream->options = options;
				break;
			default:
				return k_asf_failed;
			}
		}
		if (correction_size > 0)
		{
			if (SAME(correction, g_asf_other_correction))
				count = k_other_correction_size;
			else if (SAME(correction, g_asf_audio_spread))
				count = k_audio_spread_size;
			else
				return k_asf_failed;
			if (count + offset > size)
				return k_asf_read_failed;
			if (READ_HEADER(stream->packet + offset, count) != count)
				return k_asf_read_failed;
			if (SAME(correction, g_asf_other_correction))
				stream->spread_size = *(dword *)data;
			else if (SAME(correction, g_asf_audio_spread))
			{
				// as in the original it takes the address of the second factor, not its value
				stream->spread_size = (word)(dword)(data + 1) * data[0];
				if (data[0] > 1)                  // over how many packets
					return k_asf_failed;
			}
			else
				return k_asf_failed;
		}
		stream->spread_size = stream->spread_size / stream->superframe_size * stream->channels * stream->superframe_samples * 2;
	}
	stream->packet += size;
	return 0;
}

// Reads the object about protection: secret data, kind of protection, key name; the address for a licence is passed over.
// k_asf_read_failed if a part is not there. As in the original nothing checks that the three fit into their places, and if the
// address is not there the last loop does not end.
// @retail 0x389181
dword __stdcall asf_read_protection(s_stream *stream, dword size)
{
	byte *data;
	dword offset, count, got, left;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_head_size;
	stream->secret_size = 0;
	if (size < 4)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet, 4) != 4)
		return k_asf_read_failed;
	offset = 4;
	GET_DWORD(stream->secret_size);
	count = stream->secret_size;
	if (count != 0)
	{
		if (count + offset > size)
			return k_asf_read_failed;
		got = READ_HEADER(stream->packet + offset, count);
		if (got != count)
			return k_asf_read_failed;
		offset += got;
		memcpy(stream->secret, data, got);
	}
	if (offset + 4 > size)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet + offset, 4) != 4)
		return k_asf_read_failed;
	offset += 4;
	GET_DWORD(count);
	if (count != 0)
	{
		if (count + offset > size)
			return k_asf_read_failed;
		got = READ_HEADER(stream->packet + offset, count);
		if (got != count)
			return k_asf_read_failed;
		offset += got;
		memcpy(stream->protection, data, got);
	}
	if (offset + 4 > size)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet + offset, 4) != 4)
		return k_asf_read_failed;
	offset += 4;
	GET_DWORD(count);
	if (count != 0)
	{
		if (count + offset > size)
			return k_asf_read_failed;
		got = READ_HEADER(stream->packet + offset, count);
		if (got != count)
			return k_asf_read_failed;
		offset += got;
		memcpy(stream->key_id, data, got);
	}
	if (offset + 4 > size)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet + offset, 4) != 4)
		return k_asf_read_failed;
	offset += 4;
	GET_DWORD(count);
	if (count != 0)
	{
		left = count;
		if (count + offset > size)
			return k_asf_read_failed;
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

// Reads the sizes of the five texts in bytes and notes where they begin. asf_get_texts reads the texts. k_asf_read_failed if the
// object is too short or not there.
// @retail 0x389387
dword __stdcall asf_read_text_sizes(s_stream *stream, dword size)
{
	byte *data;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_head_size;
	if (size < k_text_sizes_size)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet, k_text_sizes_size) != k_text_sizes_size)
		return k_asf_read_failed;
	GET_WORD(stream->title_size);
	GET_WORD(stream->author_size);
	GET_WORD(stream->copyright_size);
	GET_WORD(stream->description_size);
	stream->rating_size = *(word *)data;
	stream->texts_position = stream->packet + k_text_sizes_size;
	stream->packet += size;
	return 0;
}

// Reads the list of names with values (extended content description); only the first such object counts. asf_close frees it.
// k_asf_no_memory, or k_asf_read_failed if a part is not there. Two things go wrong as in the original. A name of more than 124
// bytes: `name` points to words, so that each further piece lands twice as far as it should and can go over the end of the
// memory; type and size of the value are then taken from a wrong place too. And after an error in the middle of the list the
// other entries have pointers that nobody has set, which asf_close frees all the same.
// @retail 0x389427
dword __stdcall asf_read_attributes(s_stream *stream, dword size)
{
	s_attribute_list *list;
	byte *data;
	dword left, offset, total, part, got, done;
	word i;
	short value;
	int count;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_head_size;
	if (stream->attributes == 0)
	{
		list = stream->attributes = (s_attribute_list *)malloc(sizeof(s_attribute_list));
		if (list == 0)
			return k_asf_no_memory;
		if (READ_HEADER(stream->packet, 2) != 2)
			return k_asf_read_failed;
		left = size - 2;
		value = *(short *)data;
		data += 2;
		offset = 2;
		count = value;
		list->count = value;
		list->items = (s_attribute *)malloc(count * sizeof(s_attribute));
		if (list->items == 0)
			return k_asf_no_memory;
		for (i = 0; i < count; i++)
		{
			got = READ_HEADER(stream->packet + offset, 2);
			if (got != 2)
				return k_asf_read_failed;
			offset += got;
			list->items[i].name_size = *(short *)data;
			left -= 2;
			data += 2;
			if (left < (dword)(list->items[i].name_size + 4))
				return k_asf_read_failed;
			list->items[i].name = 0;
			list->items[i].name = (word *)malloc(list->items[i].name_size);
			if (list->items[i].name == 0)
				return k_asf_no_memory;
			total = list->items[i].name_size + 4;
			if (total > k_piece_size)
			{
				done = 0;
				do
				{
					part = k_piece_size;
					if (total <= k_piece_size)
						part = total;
					got = READ_HEADER(stream->packet + offset, part);
					if (got != part)
						return k_asf_read_failed;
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
					return k_asf_read_failed;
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
				return k_asf_read_failed;
			list->items[i].value = 0;
			list->items[i].value = (byte *)malloc(list->items[i].value_size);
			if (list->items[i].value == 0)
				return k_asf_no_memory;
			total = list->items[i].value_size;
			if (total > k_piece_size)
			{
				done = 0;
				do
				{
					part = k_piece_size;
					if (total <= k_piece_size)
						part = total;
					got = READ_HEADER(stream->packet + offset, part);
					if (got != part)
						return k_asf_read_failed;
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
					return k_asf_read_failed;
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

// Reads an object whose meaning is not known: 4 bytes that are ignored, a size, and as many bytes, which are kept in `extra`
// until asf_close. Nothing here uses them. k_asf_unsupported if they are more than the object holds, k_asf_no_memory,
// k_asf_read_failed if the object is too short or not there, k_asf_failed if the data ends in the middle.
// @retail 0x389779
dword __stdcall asf_read_extra(s_stream *stream, dword size)
{
	byte *data;
	dword left, offset, done, got;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_head_size;
	if (size < 8)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet, 8) != 8)
		return k_asf_read_failed;
	data += 4;
	GET_DWORD(stream->extra_size);
	offset = 8;
	left = stream->extra_size;
	if (left + 8 > size)
		return k_asf_unsupported;
	stream->extra = (byte *)malloc(left);
	if (stream->extra == 0)
		return k_asf_no_memory;
	done = 0;
	while (left != 0)
	{
		got = READ_HEADER(stream->packet + offset, left);
		memcpy(stream->extra + done, data, got);
		offset += got;
		left -= got;
		done += got;
		if (got == 0)
			return k_asf_failed;
	}
	stream->packet += size;
	return 0;
}

// Reads the whole header, object by object; unknown ones are passed over. With `load` 0 the attributes are passed over too. At
// the end first_packet and data_start are the position of the first packet. The first error of a part ends it and is returned.
// As in the original an unknown object with a size of 0 is read again and again without end.
// @retail 0x38985a
dword __stdcall asf_read_header(s_stream *stream, dword load)
{
	s_guid id;
	s_size size;
	dword error;

	if (stream == 0)
		return k_asf_bad_argument;
	stream->packet = 0;
	stream->texts_position = 0;
	stream->title_size = 0;
	stream->author_size = 0;
	stream->copyright_size = 0;
	stream->description_size = 0;
	stream->rating_size = 0;
	error = asf_read_header_object(stream, load);
	if (error != 0)
		return error;
	stream->first_packet += k_data_head_size;
	stream->data_start = stream->first_packet;
	while (stream->packet < stream->data_start)
	{
		error = asf_read_object_header(stream, &id, &size);
		if (error != 0)
			return error;
		if (SAME(id, g_asf_file_properties))
		{
			error = asf_read_file_properties(stream, size.low, load);
			if (error != 0)
				return error;
		}
		else if (SAME(id, g_asf_stream_properties) || SAME(id, g_asf_other_stream_properties))
		{
			error = asf_read_stream_properties(stream, size.low, load);
			if (error != 0)
				return error;
		}
		else if (SAME(id, g_asf_content_encryption))
		{
			error = asf_read_protection(stream, size.low);
			if (error != 0)
				return error;
		}
		else if (SAME(id, g_asf_content_description))
		{
			error = asf_read_text_sizes(stream, size.low);
			if (error != 0)
				return error;
		}
		else if (SAME(id, g_asf_extended_description))
		{
			if (load)
			{
				error = asf_read_attributes(stream, size.low);
				if (error != 0)
					return error;
			}
			else
				stream->packet += size.low - k_object_head_size;
		}
		else if (SAME(id, g_asf_extra))
		{
			error = asf_read_extra(stream, size.low);
			if (error != 0)
				return error;
		}
		else
			stream->packet += size.low - k_object_head_size;
	}
	return 0;
}
