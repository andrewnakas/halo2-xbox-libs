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

// Reads a field that is stored as `type` (e_field) says, at position `at` of the file. If there is none `to` keeps its value.
#define READ_FIELD(type, at, to) \
	switch (type) \
	{ \
	case _field_byte: \
		READ_PACKET(at, 1); \
		to = *data; \
		break; \
	case _field_word: \
		READ_PACKET(at, 2); \
		to = *(word *)data; \
		break; \
	case _field_dword: \
		READ_PACKET(at, 4); \
		to = *(dword *)data; \
		break; \
	}

// The same for the next field in the header of the packet; moves parse_offset past it.
#define READ_NEXT_FIELD(type, to) \
	switch (type) \
	{ \
	case _field_byte: \
		READ_PACKET(stream->packet + header->parse_offset, 1); \
		to = *data; \
		header->parse_offset++; \
		break; \
	case _field_word: \
		READ_PACKET(stream->packet + header->parse_offset, 2); \
		to = *(word *)data; \
		header->parse_offset += 2; \
		break; \
	case _field_dword: \
		READ_PACKET(stream->packet + header->parse_offset, 4); \
		to = *(dword *)data; \
		header->parse_offset += 4; \
		break; \
	}

// Reads the header of the packet at s_stream::packet: how its fields are stored, its length and padding, when it was sent, and the number
// of payloads. parse_offset stands at the first payload then. If the packet has opaque data it stops after setting has_correction and
// has_opaque_data. Returns 0, k_asf_failed for a form that is not supported, or k_asf_read_failed if the packet is not there; as in the
// original not every read is checked. A field that is missing keeps the value of an earlier packet, also as in the original: so the
// padding of one packet can be taken off the next one.
// @retail 0x3899c3
dword __stdcall asf_read_packet_header(s_stream *stream)
{
	s_packet_header *header = &stream->header;
	byte *data;
	byte value;

	if (stream == 0)
		return k_asf_bad_argument;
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
	// Some forms of these three were turned down above; as in the original the code for them is there all the same.
	header->length_offset = header->parse_offset;
	READ_NEXT_FIELD(header->packet_length_type, header->packet_length)
	header->sequence_offset = header->parse_offset;
	READ_NEXT_FIELD(header->sequence_type, header->sequence)
	header->padding_offset = header->parse_offset;
	READ_NEXT_FIELD(header->padding_type, header->padding)
	if (READ_PACKET(header->parse_offset + stream->packet, k_send_time_size) != k_send_time_size)
		return k_asf_read_failed;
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

// Reads the header of the payload at parse_offset of the packet and moves parse_offset past the whole payload. Returns 0,
// k_asf_read_failed if the payload is not there, or k_asf_end if it does not fit into the packet or if the packet ends with it although
// more payloads should follow. As in the original only the first of its reads is checked.
// @retail 0x389dcb
dword __stdcall asf_read_payload_header(s_stream *stream)
{
	s_packet_header *header = &stream->header;
	s_payload_header *payload = &stream->payload;
	byte *data;
	dword size;
	word total = 0;
	dword offset;
	byte value;

	if (stream == 0)
		return k_asf_bad_argument;
	if (READ_PACKET(stream->packet + header->parse_offset, 2) != 2)
		return k_asf_read_failed;
	payload->payload_offset = (word)header->parse_offset;
	payload->payload_stream = data[0] & 3;        // as in the original only two of seven bits: streams from 4 on are not found
	payload->object_number = data[1];
	READ_FIELD(header->offset_type, stream->packet + header->parse_offset + 2, payload->object_offset)
	offset = header->offset_size + 2;
	READ_PACKET(stream->packet + header->parse_offset + offset, 1);
	value = *data;
	payload->object_time = k_asf_unknown_time;    // stays if there are 0 or 2 to 7 bytes of replicated data
	payload->replicated_size = value;
	if (value == 1)                               // compressed: the payload holds sub-payloads, each of them an object
	{
		payload->object_size = 0;
		payload->object_time = payload->object_offset;       // the field has the time of the first one here
		payload->object_offset = 0;
		payload->is_compressed = 1;
		// a byte with the time from one sub-payload to the next, then the length of the payload
		READ_PACKET(stream->packet + header->parse_offset + offset + 1, 3);
		if (data[0] > 0)
		{
			if (header->has_many_payloads)
				total = *(word *)(data + 1);      // as in the original a word, also where the length is only a byte
			else
				total = 0;
		}
	}
	else if (value >= k_object_info_size)
	{
		READ_PACKET(stream->packet + header->parse_offset + offset + 1, k_object_info_size);
		payload->object_size = *(dword *)data;
		payload->object_time = *(dword *)(data + 4);
		payload->is_compressed = 0;
	}
	payload->payload_total_size = header->offset_size + payload->replicated_size + 3;    // the three fields that are a byte each
	if (header->has_many_payloads)
	{
		READ_FIELD(header->payload_length_type, stream->packet + header->parse_offset + payload->payload_total_size, size)
	}
	else                                          // the only payload has the rest of the packet
	{
		if (header->packet_length > 0)
			size = header->packet_length - header->padding - payload->payload_total_size - header->parse_offset;
		else
			size = stream->packet_size - header->padding - payload->payload_total_size - header->parse_offset;
	}
	if (total == 0)
		total = (word)size;
	payload->payload_size = (word)size;
	payload->payload_total_size += (word)(header->payload_length_size + size);
	payload->sub_payload_total = total;
	header->parse_offset += payload->payload_total_size;
	if (header->parse_offset > stream->packet_size
		|| (header->parse_offset == stream->packet_size && stream->payload_index < header->payload_count - 1))
		return k_asf_end;
	return 0;
}
