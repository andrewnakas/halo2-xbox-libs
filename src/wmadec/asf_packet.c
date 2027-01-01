// Reads the headers of packets and of the payloads in them. Begin with asf_read_packet_header, then asf_read_payload_header once for
// each payload; asf_next_payload (asf_stream.c) calls both. ASF stores many fields with as many bytes as they need, and flags in the
// header of the packet say how many.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

// Bits of the first byte of a packet, if it is about error correction.
#define k_has_correction   0x80                 // it is; else the byte is already the first one of the flags
#define k_opaque_data      0x10                 // the packet holds something else than payloads
#define k_correction_form  0x60                 // how the size is stored; must be 0
#define k_correction_size  0xf                  // bytes of data for error correction; must be 2

// The second byte of the flags tells how four fields in the headers of all payloads are stored, two bits (e_field) for each: from the
// top the number of the stream, the number of the object, the offset in the object, and the size of the replicated data.
#define k_usual_fields (_field_byte << 6 | _field_byte << 4 | _field_dword << 2 | _field_byte)

#define k_send_time_size   6                    // bytes of send time and duration of the packet
#define k_object_info_size 8                    // bytes of replicated data that are looked at: the size of the object and its time

// Reads a field that is stored as `type` (e_field) says, at position `at` of the file, and does THEN with its number of bytes. If there is
// no such field `to` keeps its value.
#define READ_FIELD(type, at, to, THEN) \
	switch (type) \
	{ \
	case _field_byte: \
		READ_PACKET(at, 1); \
		to = *data; \
		THEN(1) \
		break; \
	case _field_word: \
		READ_PACKET(at, 2); \
		to = *(word *)data; \
		THEN(2) \
		break; \
	case _field_dword: \
		READ_PACKET(at, 4); \
		to = *(dword *)data; \
		THEN(4) \
		break; \
	}

#define DO_NOTHING(size)
#define MOVE_ON(size) header->parse_offset += (size);

// Reads the header of the packet at s_stream::packet: how its fields are stored, its length and padding, when it was sent, and the number
// of payloads. parse_offset is at the first payload then. If the packet has opaque data it stops after setting has_correction and
// has_opaque_data. Returns 0, k_asf_failed for a form that is not supported, or k_asf_read_failed if the packet is not there. As in the
// original only some of the reads are checked, here and in asf_read_payload_header: if the file ends in the middle of a header, the
// fields after that place get whatever `data` points to. As in the original a field that the packet does not have keeps the value of an
// earlier packet instead of becoming 0: the padding of one packet is then also taken off the next one, whose only payload counts as
// shorter than it is.
// @retail 0x3899c3
dword __stdcall asf_read_packet_header(s_stream *stream)
{
	s_packet_header *header = &stream->header;
	byte *data;
	byte value;

	if (stream == 0)
		return k_asf_bad_argument;
	// Skip correction data to find the flags. An opaque packet needs no further parsing.
	if (READ_PACKET(stream->packet, 1) != 1)
		return k_asf_read_failed;
	header->has_opaque_data = 0;
	header->parse_offset = 0;
	value = *data;
	header->correction_size = 0;
	header->has_correction = (value & k_has_correction) == k_has_correction;
	if (header->has_correction)
	{
		if (value & k_opaque_data)
		{
			header->has_opaque_data = 1;
			return 0;
		}
		if (value & k_correction_form)
			return k_asf_failed;
		header->correction_size = value & k_correction_size;
		if (header->correction_size != 2)
			return k_asf_failed;
		header->parse_offset = 3;                 // the byte just read, and the two bytes of data
		READ_PACKET(stream->packet + header->parse_offset, 1);
		value = *data;
	}
	// the first byte of the flags: from bit 5 on how the length of the packet is stored, from 3 on that of the padding, from 1 on that of
	// the sequence number; bit 0: there can be several payloads
	header->flags_offset = header->parse_offset;
	header->packet_length_type = (value >> 5) & 3;
	if (header->packet_length_type != _field_none && header->packet_length_type != _field_word)
		return k_asf_failed;
	header->padding_type = (value >> 3) & 3;
	if (header->padding_type == _field_dword)
		return k_asf_failed;
	header->sequence_type = (value >> 1) & 3;
	header->has_many_payloads = value & 1;
	header->parse_offset++;
	// The second flag byte gives the widths of the fields in each payload header.
	READ_PACKET(stream->packet + header->parse_offset, 1);
	value = *data;
	header->offset_size = 4;
	header->offset_type = _field_dword;
	if (value != k_usual_fields)
	{
		if ((value & 0xc0) != _field_byte << 6)   // the number of the stream must be a byte
			return k_asf_failed;
		if ((value & 0x30) != _field_byte << 4)   // the number of the object too
			return k_asf_failed;
		header->offset_type = (value >> 2) & 3;
		if (header->offset_type == _field_none)
			return k_asf_failed;
		if (header->offset_type < _field_dword)
			header->offset_size = header->offset_type;       // 1 or 2: here the type is the number of bytes
		if ((value & 3) != _field_byte)           // and the size of the replicated data
			return k_asf_failed;
	}
	header->parse_offset++;
	// Some forms of these three were turned down above; READ_FIELD has code for them anyway.
	header->length_offset = header->parse_offset;
	READ_FIELD(header->packet_length_type, stream->packet + header->parse_offset, header->packet_length, MOVE_ON)
	header->sequence_offset = header->parse_offset;
	READ_FIELD(header->sequence_type, stream->packet + header->parse_offset, header->sequence, MOVE_ON)
	header->padding_offset = header->parse_offset;
	READ_FIELD(header->padding_type, stream->packet + header->parse_offset, header->padding, MOVE_ON)
	// The send time and duration have fixed widths even when the preceding fields vary.
	if (READ_PACKET(header->parse_offset + stream->packet, k_send_time_size) != k_send_time_size)
		return k_asf_read_failed;
	header->send_time = *(dword *)data;
	header->parse_offset += 4;
	header->send_duration = *(word *)(data + 4);
	header->parse_offset += 2;
	// Only packets that allow several payloads carry a separate count and length format.
	header->payload_length_type = 0;
	header->payload_length_size = 0;
	header->payload_flags_offset = 0;
	header->payload_count = 1;
	if (header->has_many_payloads)
	{
		if (READ_PACKET(stream->packet + header->parse_offset, 1) != 1)
			return k_asf_read_failed;
		value = *data;                            // the lower 6 bits: how many payloads; above: how their length is stored
		header->payload_flags_offset = header->parse_offset;
		header->payload_length_type = value >> 6;
		if (header->payload_length_type != _field_word && header->payload_length_type != _field_byte)
			return k_asf_failed;
		header->payload_length_size = header->payload_length_type;
		header->payload_count = value & 0x3f;
		if (header->payload_count == 0)
			return k_asf_failed;
		header->parse_offset++;
	}
	return 0;
}

// Reads the header of the payload at parse_offset of the packet and moves parse_offset past the whole payload. Returns 0, k_asf_read_failed
// if the payload is not there, where parse_offset does not move, or k_asf_end, with parse_offset moved, if it does not fit into the packet
// or if the packet ends with it although more payloads should follow. Only the first of its reads is checked, see asf_read_packet_header.
// @retail 0x389dcb
dword __stdcall asf_read_payload_header(s_stream *stream)
{
	s_packet_header *header = &stream->header;
	s_payload_header *payload = &stream->payload;
	byte *data;
	dword size;
	word sub_payload_total = 0;
	dword offset;
	byte value;

	if (stream == 0)
		return k_asf_bad_argument;
	if (READ_PACKET(stream->packet + header->parse_offset, 2) != 2)
		return k_asf_read_failed;
	payload->payload_offset = (word)header->parse_offset;
	// As in the original only two of the seven bits of a stream's number are taken: an audio stream with a number from 4 on is never
	// found, so that it is not heard, and payloads of another stream can be taken for those of the audio stream, such as those of number
	// 5 for number 1.
	payload->payload_stream = data[0] & 3;
	payload->object_number = data[1];
	READ_FIELD(header->offset_type, stream->packet + header->parse_offset + 2, payload->object_offset, DO_NOTHING)
	offset = header->offset_size + 2;
	READ_PACKET(stream->packet + header->parse_offset + offset, 1);
	value = *data;
	// with 0 or 2 to 7 bytes of replicated data the time stays unknown, and object_size and is_compressed keep their old values
	payload->object_time = k_asf_unknown_time;
	payload->replicated_size = value;
	if (value == k_compressed_payload)            // it holds sub-payloads, each of them an object
	{
		payload->object_size = 0;
		payload->object_time = payload->object_offset;       // the field has the time of the first one here
		payload->object_offset = 0;
		payload->is_compressed = 1;
		// A byte with the time from one sub-payload to the next, and, if there can be several payloads, the length of this one,
		// which counts here only if that byte is not 0. As in the original two bytes are taken for this length even if it is
		// stored in one: the second byte is then the size of the first sub-payload, the total comes out too large, and what
		// follows the payload in the packet is taken for more sound. payload_size, below, is right all the same.
		READ_PACKET(stream->packet + header->parse_offset + offset + 1, 3);
		if (data[0] > 0)
		{
			if (header->has_many_payloads)
				sub_payload_total = *(word *)(data + 1);
			else
				sub_payload_total = 0;
		}
	}
	else if (value >= k_object_info_size)
	{
		// An ordinary object can supply its size and time directly.
		READ_PACKET(stream->packet + header->parse_offset + offset + 1, k_object_info_size);
		payload->object_size = *(dword *)data;
		payload->object_time = *(dword *)(data + 4);
		payload->is_compressed = 0;
	}
	// Use the packet's length format to separate this payload from the next one.
	payload->payload_total_size = header->offset_size + payload->replicated_size + 3;    // the three fields that are a byte each
	if (header->has_many_payloads)
	{
		READ_FIELD(header->payload_length_type, stream->packet + header->parse_offset + payload->payload_total_size, size, DO_NOTHING)
	}
	else                                          // the only payload has the rest of the packet
	{
		if (header->packet_length > 0)
			size = header->packet_length - header->padding - payload->payload_total_size - header->parse_offset;
		else
			size = stream->packet_size - header->padding - payload->payload_total_size - header->parse_offset;
	}
	if (sub_payload_total == 0)
		sub_payload_total = (word)size;
	payload->payload_size = (word)size;
	payload->payload_total_size += (word)(header->payload_length_size + size);
	payload->sub_payload_total = sub_payload_total;
	// Advance past both header and data before checking whether another payload can follow.
	header->parse_offset += payload->payload_total_size;
	if (header->parse_offset > stream->packet_size
		|| (header->parse_offset == stream->packet_size && stream->payload_index < header->payload_count - 1))
		return k_asf_end;
	return 0;
}
