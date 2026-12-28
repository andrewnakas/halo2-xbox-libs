// The heads of packets and of the payloads in them: begin with asf_read_packet_header, then asf_read_payload_header once for each
// payload. asf_next_payload (asf_stream.c) calls both.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

// How a field in the head of a packet or payload is coded: not there, or in 1, 2 or 4 bytes.
enum e_field { _field_none, _field_byte, _field_word, _field_dword };

// Bits of the first byte, if it is about error correction.
#define k_has_correction   0x80
#define k_opaque_data      0x10                 // the packet holds something else than payloads
#define k_correction_form  0x60                 // how the length is written; must be 0
#define k_correction_size  0xf                  // must be 2

// The second byte of the flags: the usual one, for an offset of four bytes.
#define k_usual_properties 0x5d

#define k_send_time_size   6                    // send time and duration of the packet

// Reads the head of the packet at `packet`: how its fields are coded, its length and padding, when it is to be played, and the
// number of payloads. For a packet with opaque data it only sets has_opaque_data. k_asf_failed for a form that is not supported,
// k_asf_read_failed if the packet is not there; as in the original not every read is checked. A field that is missing keeps the
// value of an earlier packet, also as in the original: so the padding of one packet can be taken off the next one.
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
		header->parse_offset = 3;
		READ_PACKET(stream->packet + header->parse_offset, 1);
		value = *data;
	}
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
	if (value != k_usual_properties)
	{
		if ((value & 0xc0) != 0x40)               // the stream number must be a byte
			return k_asf_failed;
		if ((value & 0x30) != 0x10)               // the object number too
			return k_asf_failed;
		header->offset_type = (value >> 2) & 3;
		if (header->offset_type == _field_none)
			return k_asf_failed;
		if (header->offset_type < _field_dword)
			header->offset_size = header->offset_type;
		if ((value & 3) != 1)                     // and the size of the replicated data
			return k_asf_failed;
	}
	header->parse_offset++;
	header->length_offset = header->parse_offset;
	switch (header->packet_length_type)
	{
	case _field_byte:
		READ_PACKET(stream->packet + header->parse_offset, 1);
		header->packet_length = *data;
		header->parse_offset++;
		break;
	case _field_word:
		READ_PACKET(stream->packet + header->parse_offset, 2);
		header->packet_length = *(word *)data;
		header->parse_offset += 2;
		break;
	case _field_dword:
		READ_PACKET(stream->packet + header->parse_offset, 4);
		header->packet_length = *(dword *)data;
		header->parse_offset += 4;
		break;
	}
	header->sequence_offset = header->parse_offset;
	switch (header->sequence_type)
	{
	case _field_byte:
		READ_PACKET(stream->packet + header->parse_offset, 1);
		header->sequence = *data;
		header->parse_offset++;
		break;
	case _field_word:
		READ_PACKET(stream->packet + header->parse_offset, 2);
		header->sequence = *(word *)data;
		header->parse_offset += 2;
		break;
	case _field_dword:
		READ_PACKET(stream->packet + header->parse_offset, 4);
		header->sequence = *(dword *)data;
		header->parse_offset += 4;
		break;
	}
	header->padding_offset = header->parse_offset;
	switch (header->padding_type)
	{
	case _field_byte:
		READ_PACKET(stream->packet + header->parse_offset, 1);
		header->padding = *data;
		header->parse_offset++;
		break;
	case _field_word:
		READ_PACKET(stream->packet + header->parse_offset, 2);
		header->padding = *(word *)data;
		header->parse_offset += 2;
		break;
	case _field_dword:
		READ_PACKET(stream->packet + header->parse_offset, 4);
		header->padding = *(dword *)data;
		header->parse_offset += 4;
		break;
	}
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
		value = *data;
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

// Reads the head of the payload at parse_offset of the packet and moves parse_offset behind the whole payload. k_asf_read_failed
// if it is not there, k_asf_end if it does not fit into the packet or if the packet ends with it although more should follow.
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
	switch (header->offset_type)
	{
	case _field_byte:
		READ_PACKET(stream->packet + header->parse_offset + 2, 1);
		payload->object_offset = *data;
		break;
	case _field_word:
		READ_PACKET(stream->packet + header->parse_offset + 2, 2);
		payload->object_offset = *(word *)data;
		break;
	case _field_dword:
		READ_PACKET(stream->packet + header->parse_offset + 2, 4);
		payload->object_offset = *(dword *)data;
		break;
	}
	offset = header->offset_size + 2;
	READ_PACKET(stream->packet + header->parse_offset + offset, 1);
	value = *data;
	payload->object_time = 0xffffffff;            // stays if there are 0 or 2 to 7 bytes of replicated data
	payload->replicated_size = value;
	if (value == 1)                               // compressed: several small objects of the same payload, each with a size
	{
		payload->object_size = 0;
		payload->object_time = payload->object_offset;
		payload->object_offset = 0;
		payload->is_compressed = 1;
		READ_PACKET(stream->packet + header->parse_offset + offset + 1, 3);
		if (data[0] > 0)
		{
			if (header->has_many_payloads)
				total = *(word *)(data + 1);      // as in the original a word, also where the length is only a byte
			else
				total = 0;
		}
	}
	else if (value >= 8)
	{
		READ_PACKET(stream->packet + header->parse_offset + offset + 1, 8);
		payload->object_size = *(dword *)data;
		payload->object_time = *(dword *)(data + 4);
		payload->is_compressed = 0;
	}
	payload->payload_header_size = header->offset_size + payload->replicated_size + 3;
	if (header->has_many_payloads)
	{
		switch (header->payload_length_type)
		{
		case _field_byte:
			READ_PACKET(stream->packet + header->parse_offset + payload->payload_header_size, 1);
			size = *data;
			break;
		case _field_word:
			READ_PACKET(stream->packet + header->parse_offset + payload->payload_header_size, 2);
			size = *(word *)data;
			break;
		case _field_dword:
			READ_PACKET(stream->packet + header->parse_offset + payload->payload_header_size, 4);
			size = *(dword *)data;
			break;
		}
	}
	else
	{
		if (header->packet_length > 0)
			size = header->packet_length - header->padding - payload->payload_header_size - header->parse_offset;
		else
			size = stream->packet_size - header->padding - payload->payload_header_size - header->parse_offset;
	}
	if (total == 0)
		total = (word)size;
	payload->payload_size = (word)size;
	payload->payload_header_size += (word)(header->payload_length_size + size);
	payload->sub_payload_total = total;
	header->parse_offset += payload->payload_header_size;
	if (header->parse_offset > stream->packet_size
		|| (header->parse_offset == stream->packet_size && stream->payload_index < header->payload_count - 1))
		return k_asf_end;
	return 0;
}
