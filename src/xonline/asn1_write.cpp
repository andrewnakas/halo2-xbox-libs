// Online library: writing ASN.1 values: tags, lengths, structures, numbers, strings, bits and times. kerberos_write.cpp calls these
// functions. A structure is written by asn1_begin_structure, the functions for its members, and asn1_end_structure.
// Each function writes at the place where the encoder is and returns 1, or 0 if there is no room; the error is then in the encoder. Room is
// made by asn1_encoder_reserve, whose remark says when it makes too little.
// @flags /O1 /Oi
#include "xonline_asn1.h"

#define k_part_size  1000                       // bytes: asn1_write_long_bytes writes a longer string in parts

// The first values that need one byte more: of tags, which have 7 bits in each byte after the first, of lengths, and of numbers, whose highest bit is
// the sign.
extern const dword g_asn1_tag_limits[5], g_asn1_length_limits[4], g_asn1_unsigned_limits[4];

// Writes a string in one piece: tag, length and contents.
__forceinline long write_piece(s_encoder *encoder, dword tag, dword length, const void *data)
{
	if (asn1_write_tag(encoder, tag) && asn1_write_length(encoder, length))
	{
		memcpy(encoder->at, data, length);
		encoder->at += length;
		return 1;
	}
	return 0;
}

// Writes a tag, those with large numbers in several bytes.
// @retail 0x3cb7fb
long __stdcall asn1_write_tag(s_encoder *encoder, dword tag)
{
	dword kind = (tag >> 24) & (k_tag_byte_class | k_tag_byte_constructed);
	dword number = tag & k_tag_number;
	dword bytes = asn1_count_bytes(number, g_asn1_tag_limits, 5);
	if (asn1_encoder_reserve(encoder, bytes))
	{
		if (bytes == 1)
		{
			*encoder->at = (byte)kind | (byte)number;
			encoder->at++;
		}
		else
		{
			*encoder->at = (byte)(kind | k_tag_byte_long);
			encoder->at++;
			// each case falls through to the next one
			switch (bytes)
			{
			case 6:
				*encoder->at = (byte)((number >> 28) | k_tag_byte_more);
				encoder->at++;
			case 5:
				*encoder->at = (byte)((number >> 21) | k_tag_byte_more);
				encoder->at++;
			case 4:
				*encoder->at = (byte)((number >> 14) | k_tag_byte_more);
				encoder->at++;
			case 3:
				*encoder->at = (byte)((number >> 7) | k_tag_byte_more);
				encoder->at++;
			case 2:
				*encoder->at = (byte)(number & k_tag_byte_part);
				encoder->at++;
			}
		}
		return 1;
	}
	return 0;
}

// Writes a length; the room that it asks for is for the contents, too.
// @retail 0x3cb8c6
long __stdcall asn1_write_length(s_encoder *encoder, dword length)
{
	dword bytes = asn1_count_bytes(length, g_asn1_length_limits, 4);
	if (asn1_encoder_reserve(encoder, bytes + length))
	{
		asn1_put_length(encoder, length, bytes);
		return 1;
	}
	return 0;
}

// Writes a truth value: 0xff or 0.
// @retail 0x3cb903
long __stdcall asn1_write_bool(s_encoder *encoder, dword tag, byte value)
{
	if (asn1_write_tag(encoder, tag) && asn1_write_length(encoder, 1))
	{
		*encoder->at = value ? 0xff : 0;
		encoder->at++;
		return 1;
	}
	return 0;
}

// Writes a number without a sign in as few bytes as possible; if the top bit of the first one is set, a zero byte goes in front, else it
// would be read as a number below 0.
// @retail 0x3cb944
long __stdcall asn1_write_unsigned(s_encoder *encoder, dword tag, dword value)
{
	if (asn1_write_tag(encoder, tag))
	{
		dword bytes = asn1_count_bytes(value, g_asn1_unsigned_limits, 4);
		if (asn1_write_length(encoder, bytes))
		{
			// each case falls through to the next one
			switch (bytes)
			{
			case 5:
				*encoder->at = 0;
				encoder->at++;
			case 4:
				*encoder->at = (byte)(value >> 24);
				encoder->at++;
			case 3:
				*encoder->at = (byte)(value >> 16);
				encoder->at++;
			case 2:
				*encoder->at = (byte)(value >> 8);
				encoder->at++;
			case 1:
				*encoder->at = (byte)value;
				encoder->at++;
			}
			return 1;
		}
	}
	return 0;
}

// Writes the tag of a structure and reserves one byte for its length. `mark` gets the byte offset of the length in the buffer.
// Under the Canonical Encoding Rules (CER), it writes an open length and sets `mark` to 0. Pass `mark` to asn1_end_structure in either case.
// @retail 0x3cbb3d
long __stdcall asn1_begin_structure(s_encoder *encoder, dword tag, dword *mark)
{
	if (asn1_write_tag(encoder, tag | k_tag_constructed) && asn1_encoder_reserve(encoder, 1))
	{
		if (encoder->rules != k_rules_cer)
		{
			*mark = encoder->at - encoder->buffer;
			encoder->at++;
		}
		else
		{
			*encoder->at = k_length_open;
			encoder->at++;
			*mark = 0;
		}
		return 1;
	}
	return 0;
}

// Enters the length of a structure, and moves the contents if it needs more than one byte. With the CER rules it writes two
// zeros.
// @retail 0x3cbb94
long __stdcall asn1_end_structure(s_encoder *encoder, dword mark)
{
	if (encoder->rules != k_rules_cer)
	{
		byte *start = encoder->buffer + mark;
		dword length = encoder->at - start - 1;
		dword bytes = asn1_count_bytes(length, g_asn1_length_limits, 4);
		if (bytes == 1)
			*start = (byte)length;
		else
		{
			if (!asn1_encoder_reserve(encoder, bytes - 1))
				return 0;
			start = encoder->buffer + mark;
			memmove(start + bytes, start + 1, length);
			encoder->at = start;
			asn1_put_length(encoder, length, bytes);
			encoder->at += length;
		}
		return 1;
	}
	if (asn1_encoder_reserve(encoder, 2))
	{
		*encoder->at++ = 0;
		*encoder->at++ = 0;
		return 1;
	}
	return 0;
}

// Writes a string of bytes or characters in one piece.
// @retail 0x3cbdae
long __stdcall asn1_write_bytes(s_encoder *encoder, dword tag, dword length, const void *data)
{
	return write_piece(encoder, tag, length, data);
}

// Writes a string of bytes or characters; one of more than 1000 bytes in parts, whatever the rules are. The only caller, asn1_write_time, never
// has as many.
// @retail 0x3cbdf9
long __stdcall asn1_write_long_bytes(s_encoder *encoder, dword tag, dword length, const byte *data)
{
	if (length <= k_part_size)
		return write_piece(encoder, tag, length, data);
	else
	{
		dword mark;
		if (asn1_begin_structure(encoder, tag, &mark))
		{
			while (length != 0)
			{
				dword part = length > k_part_size ? k_part_size : length;
				// as write_piece, but written out only for the compiler (docs/STEERED.md)
				if (!asn1_write_tag(encoder, k_tag_octet_string))
					return 0;
				if (!asn1_write_length(encoder, part))
					return 0;
				memcpy(encoder->at, data, part);
				encoder->at += part;
				data += part;
				length -= part;
			}
			return asn1_end_structure(encoder, mark);
		}
	}
	return 0;
}

// Writes a bit string of `length` bits: the number of unused bits in the last byte, then the bytes with those bits cleared.
// @retail 0x3cbec4
long __stdcall asn1_write_bits(s_encoder *encoder, dword tag, dword length, const void *data)
{
	dword bytes = (length + 7) >> 3;
	if (asn1_write_tag(encoder, tag) && asn1_write_length(encoder, bytes + 1))
	{
		dword unused = 7 - ((length - 1) & 7);
		*encoder->at = (byte)unused;
		encoder->at++;
		memcpy(encoder->at, data, bytes);
		encoder->at += bytes;
		if (unused != 0)
			encoder->at[-1] &= g_asn1_first_bits_2[8 - unused];
		return 1;
	}
	return 0;
}

// Writes a time as a text.
// @retail 0x3cbf40
long __stdcall asn1_write_time(s_encoder *encoder, dword tag, const s_asn1_time *value)
{
	char text[32];
	text[0] = 0;
	asn1_time_to_text(text, value);
	return asn1_write_long_bytes(encoder, tag, asn1_string_length(text), (const byte *)text);
}

// Writes a number with a sign in as few bytes as possible.
// @retail 0x3cbf70
long __stdcall asn1_write_int(s_encoder *encoder, dword tag, long value)
{
	if (asn1_write_tag(encoder, tag))
	{
		if (value >= -0x8000 && value < 0x8000)
		{
			if (value >= -0x80 && value < 0x80)
			{
				if (asn1_write_length(encoder, 1))
				{
					*encoder->at = (byte)value;
					encoder->at++;
					return 1;
				}
			}
			else if (asn1_write_length(encoder, 2))
			{
				*encoder->at++ = (byte)(value >> 8);
				*encoder->at++ = (byte)value;
				return 1;
			}
		}
		else if (value >= -0x800000 && value < 0x800000)
		{
			if (asn1_write_length(encoder, 3))
			{
				*encoder->at = (byte)(value >> 16);
				encoder->at++;
				*encoder->at = (byte)(value >> 8);
				encoder->at++;
				*encoder->at = (byte)value;
				encoder->at++;
				return 1;
			}
		}
		else if (asn1_write_length(encoder, 4))
		{
			*encoder->at = (byte)(value >> 24);
			encoder->at++;
			*encoder->at = (byte)(value >> 16);
			encoder->at++;
			*encoder->at = (byte)(value >> 8);
			encoder->at++;
			*encoder->at = (byte)value;
			encoder->at++;
			return 1;
		}
	}
	return 0;
}
