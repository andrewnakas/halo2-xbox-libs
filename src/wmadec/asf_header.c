// Reads the header of the file: format, number and size of the packets, times, protection, names and texts. Begin with asf_read_header,
// at the end. The header consists of objects; each begins with a GUID, which tells its kind, and its size. asf_get_texts copies the five
// texts later, when somebody asks for them.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"
#include "layout_checks.h"
#include "guid.h"

typedef struct s_qword_halves { dword low, high; } s_qword_halves;   // a number of 8 bytes: a size, a count or a time
CHECK_SIZE(s_qword_halves, 0x8);

// The GUIDs of the objects in a header and of the kinds of streams. The names are those of the public ASF specification, but for the three
// that it does not have.
extern const s_guid g_asf_header;                    // the header object, which holds all the others
extern const s_guid g_asf_file_properties;
extern const s_guid g_asf_stream_properties;
extern const s_guid g_asf_content_description;       // the five texts
extern const s_guid g_asf_extended_description;      // names with values
extern const s_guid g_asf_content_encryption;        // protection
extern const s_guid g_asf_audio_media;               // a stream's kind: audio
extern const s_guid g_asf_audio_spread;              // a stream's error correction: the data is spread over several packets
extern const s_guid g_asf_other_correction;          // another one, not in the specification
extern const s_guid g_asf_other_stream_properties;   // not in the specification, is read like the stream properties
extern const s_guid g_asf_extra;                     // not in the specification, its purpose is not known

// Sizes in bytes. The two start sizes count the object's own header, the sizes of parts of an object do not.
#define k_object_header_size       0x18         // a GUID and a size of 8 bytes
#define k_header_object_start_size 0x1e         // of the header object: its own header, the number of objects in it, two reserved bytes
#define k_header_reserved_1        1            // what the two reserved bytes must be
#define k_header_reserved_2        2
#define k_data_object_start_size   0x32         // of the data object, which comes next: all that is in front of the first packet
#define k_file_properties_size     0x50
#define k_stream_properties_size   0x36         // up to the part that depends on the kind of stream
#define k_text_sizes_size          0xa
#define k_piece_size               0x80         // the most that is read at once where a text or a name can be long
#define k_audio_spread_size        8            // as much as is read of the data for this error correction
#define k_other_correction_size    9
#define k_value_head_size          4            // type and size of a value, two bytes each; they stand between a name and its value
#define k_extra_head_size          8            // of the extra object: four bytes that are ignored, and the size of the rest

#define k_stream_number_mask 0x7f               // of the flags in the stream properties

// The tags of the WAVE format for the two versions of the codec, and how many bytes the format has at least.
#define k_wave_version_1      0x160
#define k_wave_version_2      0x161
#define k_wave_version_1_size 0x16
#define k_wave_version_2_size 0x1c

// Where the format has the samples of a superframe, a word in version 1 and a dword in version 2, and after them the options (k_option_).
#define k_wave_samples           0x12
#define k_wave_version_1_options 0x14
#define k_wave_version_2_options 0x16

// True if two GUIDs are equal.
#define SAME(x, y) (memcmp(&(y), &(x), sizeof(s_guid)) == 0)

// Points `data` to `count` bytes at position `at` of the file, for the header. The result is the number of bytes that are there.
#define READ_HEADER(at, count) asf_read(stream, stream->header_reader, (at), (count), &data)

// Take the next value at `data` and move `data` past it. Some functions below also move it past their last value, where nothing is read
// anymore: the executable has these steps.
#define GET_DWORD(to) ((to) = *(dword *)data, data += 4)
#define GET_WORD(to) ((to) = *(word *)data, data += 2)
#define GET_BYTE(to) ((to) = *data, data++)
#define GET_GUID(to) \
	GET_DWORD((to).data_1); \
	GET_WORD((to).data_2); \
	GET_WORD((to).data_3); \
	GET_BYTE((to).data_4[0]); \
	GET_BYTE((to).data_4[1]); \
	GET_BYTE((to).data_4[2]); \
	GET_BYTE((to).data_4[3]); \
	GET_BYTE((to).data_4[4]); \
	GET_BYTE((to).data_4[5]); \
	GET_BYTE((to).data_4[6]); \
	GET_BYTE((to).data_4[7])

// Turns a time in units of 100 ns into milliseconds. The two halves are rounded separately, so the result can be off by 1. For
// times of more than 4.6 hours it can be further off, because the upper half is a float, which holds only 24 bits.
// @retail 0x388b7d
dword __stdcall asf_time_to_ms(s_qword_halves time)
{
	return time.low / 10000 + float_truncate(time.high * 429496.7296f);     // 2 ^ 32 / 10000
}

// Copies `size` bytes at `position` of the file to `to`, 128 at a time. Returns `size`, or 0 if they cannot all be read or if `to` is
// null.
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

// One of the five texts, which is at `at` in the file: copies it, as far as the caller wants it, and notes its whole size. `name` is
// the beginning of the names that belong to it in both records.
#define GET_TEXT(name, at) \
	if (texts->name##_size > 0) \
	{ \
		if (texts->name != 0) \
		{ \
			if (stream->name##_size > 0) \
			{ \
				position = at; \
				size = MIN(stream->name##_size, texts->name##_size); \
				if (asf_copy_from_header(stream, position, size, texts->name) != size) \
					return k_asf_read_failed; \
			} \
			else \
			{ \
				texts->name[1] = 0; \
				texts->name[0] = 0; \
			} \
		} \
		texts->name##_size = stream->name##_size; \
	}

// Copies the five texts of the header (UTF-16). A buffer size of 0 skips that text. For each
// nonzero size the caller gets the whole size in bytes, even with a null buffer. A text that is
// longer than the buffer is cut, without a zero at its end. An empty text becomes one zero
// character, for which the buffer must have two bytes. If the file has no texts all sizes become
// 0, and the buffers stay as they are. Returns 0, or k_asf_read_failed if a text cannot be read.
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
	GET_TEXT(title, stream->texts_position)
	GET_TEXT(author, stream->texts_position + stream->title_size)
	GET_TEXT(copyright, stream->texts_position + stream->title_size + stream->author_size)
	GET_TEXT(description, stream->texts_position + stream->title_size + stream->author_size + stream->copyright_size)
	GET_TEXT(rating, stream->texts_position + stream->title_size + stream->author_size + stream->copyright_size
		+ stream->description_size)
	return 0;
}

// Reads the header of the next object: its GUID and its size in bytes, which counts the 24 bytes of this header too. Returns 0, or
// k_asf_read_failed if it is not there.
// @retail 0x388c29
dword __stdcall asf_read_object_header(s_stream *stream, s_guid *id, s_qword_halves *size)
{
	byte *data;

	if (stream == 0)
		return k_asf_bad_argument;
	if (READ_HEADER(stream->packet, k_object_header_size) != k_object_header_size)
		return k_asf_read_failed;
	stream->packet += k_object_header_size;
	GET_GUID(*id);
	*size = *(s_qword_halves *)data;
	return 0;
}

// Reads the beginning of the header object, which holds all the others, and notes its size in first_packet. Returns 0, k_asf_bad_header
// if the file does not begin with such an object, or k_asf_read_failed if it is too short. `load_attributes` is not used.
// @retail 0x388ce0
dword __stdcall asf_read_header_object(s_stream *stream, dword load_attributes)
{
	s_guid id;
	s_qword_halves size;
	byte *data;
	byte reserved;

	if (stream == 0)
		return k_asf_bad_argument;
	if (READ_HEADER(stream->packet, k_header_object_start_size) != k_header_object_start_size)
		return k_asf_read_failed;
	stream->packet += k_header_object_start_size;
	GET_GUID(id);
	size = *(s_qword_halves *)data;
	data += 0xc;                                  // the size, and the number of objects
	GET_BYTE(reserved);
	if (SAME(id, g_asf_header) && reserved == k_header_reserved_1 && *data == k_header_reserved_2)
	{
		stream->first_packet = size.low;
		return 0;
	}
	return k_asf_bad_header;
}

// Reads the file properties: number and size of the packets, duration, and the preroll, by which all times in the packets are too large.
// Returns 0, k_asf_failed if there are no packets or if they differ in size, or k_asf_read_failed if the object is too short or not
// there. `load_attributes` is not used.
// @retail 0x388dd1
dword __stdcall asf_read_file_properties(s_stream *stream, dword size, dword load_attributes)
{
	byte *data;
	s_qword_halves packets, duration, preroll;
	dword smallest, largest;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_header_size;
	if (size < k_file_properties_size)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet, k_file_properties_size) != k_file_properties_size)
		return k_asf_read_failed;
	// READ_HEADER has set `data` to the object. It has, by offset: 0x0 the file's GUID, 0x10 its size, 0x18 its date, 0x20 the number of
	// packets, 0x28 the time for playing, which counts the preroll, 0x30 the time for sending, 0x38 the preroll in ms, 0x40 flags, 0x44 and
	// 0x48 the sizes of the smallest and the largest packet, 0x4c the most bits in a second
	data += 0x20;
	packets = *(s_qword_halves *)data;
	data += 0x10;
	duration = *(s_qword_halves *)data;           // the time for sending
	data += 8;
	preroll = *(s_qword_halves *)data;
	data += 0xc;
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

// Reads what both versions have in their WAVE format (WAVEFORMATEX): channels, samples per second, bytes per second, and the size of a
// block, which is a superframe here. In front of these is the tag, which the caller reads. After them come the bits of a sample and
// the size of the rest, which nobody reads, then the codec's own part.
#define GET_WAVE_FORMAT \
	stream->sample_rate = *(dword *)(data + 4); \
	stream->byte_rate = *(dword *)(data + 8); \
	stream->superframe_size = *(word *)(data + 0xc); \
	stream->channels = *(word *)(data + 2);

// Reads the properties of a stream. An audio stream becomes the one that is played; of several it is the last one. Its WAVE format says how
// to decode it. Other streams are passed over. Returns 0, k_asf_failed for a format that is not version 1 or 2 of the codec or is too short
// for it, for an unknown error correction and for data that is really spread over several packets, or k_asf_read_failed if the object is
// too short or not there. As in the original an audio stream without a format keeps the numbers of the audio stream
// before it. The first audio stream must supply its format.
// `load_attributes` is not used.
// @retail 0x388e8a
dword __stdcall asf_read_stream_properties(s_stream *stream, dword size, dword load_attributes)
{
	byte *data;
	s_guid type, correction;
	dword type_size, correction_size, offset, count;
	word flags, options;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_header_size;
	if (size < k_stream_properties_size)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet, k_stream_properties_size) != k_stream_properties_size)
		return k_asf_read_failed;
	offset = k_stream_properties_size;            // of the error correction data; without a format it comes here
	GET_GUID(type);      // The two identifiers name the stream type and the correction method.
	GET_GUID(correction);
	data += 8;                                    // a time offset
	GET_DWORD(type_size);                         // of what comes next: the WAVE format ...
	GET_DWORD(correction_size);                   // ... and the error correction data
	flags = *(word *)data;
	data += 6;                                    // the flags, and a reserved dword
	if (SAME(type, g_asf_audio_media))
	{
		stream->stream_number = flags & k_stream_number_mask;
		// the WAVE format; the number of samples is a dword in the second version, and the options come later there
		if (type_size > 0)
		{
			if (type_size + k_stream_properties_size > size)
				return k_asf_read_failed;
			count = READ_HEADER(stream->packet + k_stream_properties_size, type_size);
			if (count != type_size)
				return k_asf_read_failed;
			offset = count + k_stream_properties_size;
			switch (*(word *)data)      // The format tag selects the layout of the fields after the common WAVE header.
			{
			case k_wave_version_1:
				if (type_size < k_wave_version_1_size)
					return k_asf_failed;
				stream->version = 1;
				GET_WAVE_FORMAT
				options = *(word *)(data + k_wave_version_1_options);
				stream->options = options;
				stream->superframe_samples = *(word *)(data + k_wave_samples);
				break;
			case k_wave_version_2:
				if (type_size < k_wave_version_2_size)
					return k_asf_failed;
				stream->version = 2;
				GET_WAVE_FORMAT
				options = *(word *)(data + k_wave_version_2_options);
				stream->superframe_samples = *(dword *)(data + k_wave_samples);
				stream->options = options;
				break;
			default:
				return k_asf_failed;
			}
		}
		// the error correction: over how many bytes the data is spread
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
				// As in the original spread_size comes out wrong, but nothing uses it: the first factor should be the size of a
				// packet, and this takes the address at which that size stands instead of its value.
				stream->spread_size = (word)(dword)(data + 1) * data[0];
				if (data[0] > 1)                  // over how many packets the data is spread
					return k_asf_failed;
			}
			else
				return k_asf_failed;
		}
		// from here on it counts the bytes of the decoded samples
		stream->spread_size = stream->spread_size / stream->superframe_size * stream->channels * stream->superframe_samples * k_bytes_per_sample;
	}
	stream->packet += size;      // Skip to the next object even when this stream carries no audio.
	return 0;
}

// The object about protection has parts, each a size of 4 bytes and as many bytes. This reads the size of a part into `count` ...
#define READ_PART_SIZE \
	if (offset + 4 > size) \
		return k_asf_read_failed; \
	if (READ_HEADER(stream->packet + offset, 4) != 4) \
		return k_asf_read_failed; \
	offset += 4; \
	GET_DWORD(count);

// ... and this copies its bytes to `to`.
#define COPY_PART(to) \
	if (count != 0) \
	{ \
		if (count + offset > size) \
			return k_asf_read_failed; \
		got = READ_HEADER(stream->packet + offset, count); \
		if (got != count) \
			return k_asf_read_failed; \
		offset += got; \
		memcpy(to, data, got); \
	}

// Reads the object about protection: secret data, the kind of protection, the name of the key. The address where one gets a license is
// passed over. Returns 0, k_asf_bad_argument for a null stream or k_asf_read_failed. As in the original the lengths of the
// first three parts are tested against the object only.
// @retail 0x389181
dword __stdcall asf_read_protection(s_stream *stream, dword size)
{
	byte *data;
	dword offset, count, got, left;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_header_size;
	stream->secret_size = 0;
	if (size < 4)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet, 4) != 4)
		return k_asf_read_failed;
	offset = 4;
	GET_DWORD(stream->secret_size);
	count = stream->secret_size;
	COPY_PART(stream->secret)
	READ_PART_SIZE
	COPY_PART(stream->protection)
	READ_PART_SIZE
	COPY_PART(stream->key_id)
	READ_PART_SIZE
	if (count != 0)                               // the address, which is passed over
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

// Reads the sizes of the five texts in bytes and notes where they begin; asf_get_texts reads the texts themselves. Returns 0, or
// k_asf_read_failed if the object is too short or not there.
// @retail 0x389387
dword __stdcall asf_read_text_sizes(s_stream *stream, dword size)
{
	byte *data;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_header_size;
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

// Copies the next `total` bytes of the object to `to`, k_piece_size at a time. `done` counts the bytes that are copied so far.
#define COPY_IN_PIECES(to) \
	done = 0; \
	do \
	{ \
		part = k_piece_size; \
		if (total <= k_piece_size) \
			part = total; \
		got = READ_HEADER(stream->packet + offset, part); \
		if (got != part) \
			return k_asf_read_failed; \
		total -= got; \
		memcpy((to) + done, data, got); \
		offset += got; \
		done += got; \
	} while (total > 0);

// Reads the list of names with values (extended content description). Only the first such object counts. asf_close frees
// the list. Returns 0, k_asf_bad_argument for a null stream, k_asf_no_memory or k_asf_read_failed.
// As in the original the reader records the number of entries before filling them in. It checks each name length
// against the object.
// @retail 0x389427
dword __stdcall asf_read_attributes(s_stream *stream, dword size)
{
	s_attribute_list *list;
	byte *data;
	dword left, offset, total, part, got, done;
	word i;
	short stored_count;                           // as the file has it
	int count;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_header_size;
	if (stream->attributes == 0)
	{
		// the list, with an entry for each name; the number of them comes first in the object
		list = stream->attributes = (s_attribute_list *)malloc(sizeof(s_attribute_list));
		if (list == 0)
			return k_asf_no_memory;
		if (READ_HEADER(stream->packet, 2) != 2)
			return k_asf_read_failed;
		left = size - 2;
		stored_count = *(short *)data;
		data += 2;
		offset = 2;
		count = stored_count;
		list->count = stored_count;
		list->items = (s_attribute *)malloc(count * sizeof(s_attribute));
		if (list->items == 0)
			return k_asf_no_memory;
		// Read the entries in file order. Stop at the first short read or allocation failure.
		for (i = 0; i < count; i++)
		{
			// the size of the name; `left` counts what is left of the object
			got = READ_HEADER(stream->packet + offset, 2);
			if (got != 2)
				return k_asf_read_failed;
			offset += got;
			list->items[i].name_size = *(short *)data;
			left -= 2;
			data += 2;
			if (left < (dword)(list->items[i].name_size + k_value_head_size))
				return k_asf_read_failed;
			list->items[i].name = 0;
			list->items[i].name = (word *)malloc(list->items[i].name_size);
			if (list->items[i].name == 0)
				return k_asf_no_memory;
			// the name, and the type and the size of the value
			total = list->items[i].name_size + k_value_head_size;
			if (total > k_piece_size)
			{
				COPY_IN_PIECES(list->items[i].name)
			}
			else
			{
				got = READ_HEADER(stream->packet + offset, total);
				if (got != total)
					return k_asf_read_failed;
				offset += got;
				memcpy(list->items[i].name, data, list->items[i].name_size);
			}
			// The type and the size are after the name. This counts the whole name from the beginning of the last piece that was
			// read, which is right only if there was no other piece.
			data += list->items[i].name_size;
			left -= list->items[i].name_size;
			list->items[i].type = *(short *)data;
			data += 2;
			left -= k_value_head_size;
			list->items[i].value_size = *(short *)data;
			data += 2;
			if (left < (dword)list->items[i].value_size)
				return k_asf_read_failed;
			list->items[i].value = 0;
			list->items[i].value = (byte *)malloc(list->items[i].value_size);
			if (list->items[i].value == 0)
				return k_asf_no_memory;

			// Copy the value as raw bytes, in pieces if it exceeds one read.
			total = list->items[i].value_size;
			if (total > k_piece_size)
			{
				COPY_IN_PIECES(list->items[i].value)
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
	// A second visit skips the whole object because the stream already has the list.
	stream->packet += size;
	return 0;
}

// Reads an object whose purpose is not known: 4 bytes that are ignored, a size, and as many bytes, which are kept in `extra` until
// asf_close. Nothing here uses them. Returns 0, k_asf_unsupported if the size is larger than the object, k_asf_no_memory,
// k_asf_read_failed if the object is too short or not there, or k_asf_failed if the data ends in the middle.
// @retail 0x389779
dword __stdcall asf_read_extra(s_stream *stream, dword size)
{
	byte *data;
	dword left, offset, done, got;

	if (stream == 0)
		return k_asf_bad_argument;
	size -= k_object_header_size;
	if (size < k_extra_head_size)
		return k_asf_read_failed;
	if (READ_HEADER(stream->packet, k_extra_head_size) != k_extra_head_size)
		return k_asf_read_failed;
	data += 4;
	GET_DWORD(stream->extra_size);
	offset = k_extra_head_size;
	left = stream->extra_size;
	if (left + k_extra_head_size > size)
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

// Reads the whole header, object by object; unknown ones are passed over. If `load_attributes` is 0 the names with values are passed over
// too. At the end first_packet and data_start are the position of the first packet. Returns 0 or the first error of a part, which ends it.
// As in the original the reader skips unknown objects using only the low 32 bits of their size.
// @retail 0x38985a
dword __stdcall asf_read_header(s_stream *stream, dword load_attributes)
{
	s_guid id;
	s_qword_halves size;
	dword error;

	if (stream == 0)
		return k_asf_bad_argument;
	stream->packet = 0;                           // for now the position of the header that is read next
	stream->texts_position = 0;
	stream->title_size = 0;
	stream->author_size = 0;
	stream->copyright_size = 0;
	stream->description_size = 0;
	stream->rating_size = 0;
	// Use the outer header size to locate the data object before visiting the objects inside.
	error = asf_read_header_object(stream, load_attributes);
	if (error != 0)
		return error;
	stream->first_packet += k_data_object_start_size;
	stream->data_start = stream->first_packet;
	// The last object that this reads is the data object, which comes after the header: it counts as an unknown one, and its size ends the
	// loop.
	while (stream->packet < stream->data_start)
	{
		error = asf_read_object_header(stream, &id, &size);
		if (error != 0)
			return error;
		if (SAME(id, g_asf_file_properties))
		{
			error = asf_read_file_properties(stream, size.low, load_attributes);
			if (error != 0)
				return error;
		}
		else if (SAME(id, g_asf_stream_properties) || SAME(id, g_asf_other_stream_properties))
		{
			error = asf_read_stream_properties(stream, size.low, load_attributes);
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
		// Skip the extended attributes as a unit unless the caller wants their values.
		else if (SAME(id, g_asf_extended_description))
		{
			if (load_attributes)
			{
				error = asf_read_attributes(stream, size.low);
				if (error != 0)
					return error;
			}
			else
				stream->packet += size.low - k_object_header_size;
		}
		else if (SAME(id, g_asf_extra))
		{
			error = asf_read_extra(stream, size.low);
			if (error != 0)
				return error;
		}
		else
			stream->packet += size.low - k_object_header_size;
	}
	return 0;
}
