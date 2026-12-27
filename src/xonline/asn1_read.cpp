// Online library: reading ASN.1 values: tags, lengths, structures, numbers, strings, bits and times.
// @flags /O1 /Oi
#include "xonline_asn1.h"

// tags: the class in the top bits, the number in the low ones
#define TAG_BYTE_CONSTRUCTED 0x20             // the same bit in the first byte of a tag

#define PART_DEPTH 2                          // a string and its parts, but no parts of parts
#define TOO_DEEP   (-1)

extern const dword g_asn1_sign_extension[4];                                // sign extension of numbers of 1 to 4 bytes

long __stdcall asn1_open_contents(s_decoder *decoder, dword length, long open, s_decoder **inner, byte **end);
long __stdcall asn1_read_tag(s_decoder *decoder, dword tag, long *constructed);
long __stdcall asn1_read_length(s_decoder *decoder, dword *length, long *open);
long __stdcall asn1_read_bytes_at_depth(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth);

__forceinline long read_parts(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth)
{
	long constructed, open;
	dword length;
	if (!(asn1_read_tag(decoder, tag, &constructed) && asn1_read_length(decoder, &length, &open)))
		return 0;
	if (constructed == 0)
	{
		value->length = length;
		if (in_place)
		{
			value->data = decoder->at;
			decoder->at += length;
			return 1;
		}
		if (length != 0)                  // not copied in this case either
		{
			value->data = decoder->at;
			decoder->at += length;
			return 1;
		}
		value->data = 0;
		return 1;
	}
	else
	{
		s_decoder *inner;
		byte *end;
		value->length = 0;
		value->data = 0;
		if (!asn1_open_contents(decoder, length, open, &inner, &end))
			return 0;
		while (asn1_has_more(inner, end))
		{
			s_bytes part;
			part.length = 0;
			part.data = 0;
			long result = asn1_read_bytes_at_depth(inner, TAG_OCTET_STRING, &part, in_place, depth);
			if (result == TOO_DEEP)
				return TOO_DEEP;
			if (result != 0 && part.length != 0)
			{
				if (in_place)
				{
					*value = part;
					break;
				}
				value->data = (byte *)asn1_decoder_reallocate(inner, value->data, value->length + part.length);
				if (value->data == 0)
					return 0;
				memcpy(value->data + value->length, part.data, part.length);
				value->length += part.length;
			}
		}
		return asn1_close_structure(decoder, inner, end);
	}
}

// Begins to read contents. With a known length the same decoder goes on up to their end; without one a decoder of its own is
// made, and the end is 0.
// @retail 0x3caa5e
long __stdcall asn1_open_contents(s_decoder *decoder, dword length, long open, s_decoder **inner, byte **end)
{
	if (inner != 0)
		*inner = decoder;
	if (end != 0 && !open)
	{
		*end = decoder->at + length;
		return 1;
	}
	if (asn1_decoder_create(decoder->arena, decoder->module, inner, decoder->at, open ? decoder->size - (dword)decoder->at + (dword)decoder->buffer : length, decoder) >= 0)
	{
		*end = open ? 0 : (*inner)->buffer + (*inner)->size;
		return 1;
	}
	return 0;
}

// Reads a tag, which must be the expected one. If asked, it says whether the contents are made up of parts, instead of
// comparing that.
// @retail 0x3caacd
long __stdcall asn1_read_tag(s_decoder *decoder, dword tag, long *constructed)
{
	if (asn1_has_bytes(decoder, 1))
	{
		dword value = *decoder->at;
		dword kind = value & 0xe0;
		dword number = value & 0x1f;
		decoder->at++;
		if (number == TAG_BYTE_LONG)
		{
			dword next;
			number = 0;
			do
			{
				if (!asn1_has_bytes(decoder, 1))
					return 0;
				next = *decoder->at;
				decoder->at++;
				if (number & 0xe0000000)
				{
					asn1_decoder_set_error(decoder, ASN1_ERR_BADTAG);
					return 0;
				}
				number = (number << 7) | (next & 0x7f);
			} while (next & 0x80);
		}
		if (constructed != 0)
		{
			*constructed = kind & TAG_BYTE_CONSTRUCTED;
			kind &= ~TAG_BYTE_CONSTRUCTED;
		}
		if (tag == ((kind << 24) | number))
			return 1;
		asn1_decoder_set_error(decoder, ASN1_ERR_BADTAG);
	}
	return 0;
}

// Reads a length and checks that so many bytes are there. An open length is an error if the caller does not allow it.
// @retail 0x3cab5f
long __stdcall asn1_read_length(s_decoder *decoder, dword *length, long *open)
{
	if (open != 0)
		*open = 0;
	if (asn1_has_bytes(decoder, 1))
	{
		dword first = *decoder->at;
		decoder->at++;
		if (first < 0x80)
			*length = first;
		else if (first == 0x80)
		{
			*length = 0;
			if (open == 0)
				goto failed;
			*open = 1;
		}
		else if (first <= 0x84)
		{
			dword bytes = first - 0x80;
			if (!asn1_has_bytes(decoder, bytes))
				return 0;
			dword value = 0;
			switch (bytes)
			{
			case 4:
				value = *decoder->at << 24;
				decoder->at++;
			case 3:
				value |= *decoder->at << 16;
				decoder->at++;
			case 2:
				value |= *decoder->at << 8;
				decoder->at++;
			case 1:
				value |= *decoder->at;
				decoder->at++;
			}
			*length = value;
		}
		else
			goto failed;
		if (open != 0 && *open)
			return 1;
		return asn1_has_bytes(decoder, *length);
failed:
		asn1_decoder_set_error(decoder, ASN1_ERR_CORRUPT);
	}
	return 0;
}

// Reads the tag and length of a structure and begins its contents.
// @retail 0x3cac38
long __stdcall asn1_open_structure(s_decoder *decoder, dword tag, s_decoder **inner, byte **end)
{
	dword length;
	long open;
	if (inner != 0)
		*inner = decoder;
	if (asn1_read_tag(decoder, tag | TAG_CONSTRUCTED, 0) && asn1_read_length(decoder, &length, &open))
	{
		if (inner == 0)
		{
			*end = open ? 0 : decoder->at + length;
			return 1;
		}
		return asn1_open_contents(decoder, length, open, inner, end);
	}
	return 0;
}

// The next tag, without reading it, so that a missing member can be noticed. 0 at the end of the data.
// @retail 0x3caca7
long __stdcall asn1_peek_tag(s_decoder *decoder, dword *tag)
{
	*tag = 0;
	byte *start = decoder->at;
	byte *next = start + 1;
	if (next <= decoder->buffer + decoder->size)
	{
		dword kind = *start & 0xc0;
		dword number = *start & 0x1f;
		decoder->at = next;
		if (number == TAG_BYTE_LONG)
		{
			dword value;
			number = 0;
			do
			{
				next++;
				if (next > decoder->buffer + decoder->size)
					return 0;
				value = *decoder->at;
				decoder->at = next;
				if (number & 0xe0000000)
				{
					asn1_decoder_set_error(decoder, ASN1_ERR_BADTAG);
					return 0;
				}
				number = (number << 7) | (value & 0x7f);
			} while (value & 0x80);
		}
		*tag = (kind << 24) | number;
		decoder->at = start;
		return 1;
	}
	return 0;
}

// Reads a number without a sign of up to 32 bits.
// @retail 0x3cad32
long __stdcall asn1_read_unsigned(s_decoder *decoder, dword tag, dword *value)
{
	dword length;
	if (asn1_read_tag(decoder, tag, 0) && asn1_read_length(decoder, &length, 0))
	{
		if (length >= 1)
		{
			switch (length)
			{
			case 1:
				*value = decoder->at[0];
				decoder->at++;
				break;
			case 2:
				*value = (decoder->at[0] << 8) | decoder->at[1];
				decoder->at += 2;
				break;
			case 3:
				*value = (((decoder->at[0] << 8) | decoder->at[1]) << 8) | decoder->at[2];
				decoder->at += 3;
				break;
			case 4:
				*value = (((((decoder->at[0] << 8) | decoder->at[1]) << 8) | decoder->at[2]) << 8) | decoder->at[3];
				decoder->at += 4;
				break;
			case 5:
				if (decoder->at[0] == 0)
				{
					*value = (((((decoder->at[1] << 8) | decoder->at[2]) << 8) | decoder->at[3]) << 8) | decoder->at[4];
					decoder->at += 5;
					break;
				}
			default:
				asn1_decoder_set_error(decoder, ASN1_ERR_LARGE);
				return 0;
			}
			return 1;
		}
		asn1_decoder_set_error(decoder, ASN1_ERR_CORRUPT);
	}
	return 0;
}

// Ends a structure: the reader must stand exactly at its end, or at the two zeros that end one of open length.
// @retail 0x3cae33
long __stdcall asn1_close_structure(s_decoder *decoder, s_decoder *inner, byte *end)
{
	long error = ASN1_ERR_CORRUPT;
	if (inner == 0)
		inner = decoder;
	if (end != 0)
	{
		if (inner->at == end)
		{
			decoder->at = end;
			error = 0;
		}
	}
	else if (asn1_has_bytes(inner, 2))
	{
		if (inner->at[0] == 0 && inner->at[1] == 0)
		{
			inner->at += 2;
			if (inner != decoder)
				decoder->at = inner->at;
			error = 0;
		}
	}
	else
		error = ASN1_ERR_EOD;
	if (inner != 0 && inner != decoder)
		asn1_decoder_detach(inner);
	if (error == 0)
		return 1;
	asn1_decoder_set_error(decoder, error);
	return 0;
}

// True if a structure has more in it.
// @retail 0x3caeae
long __stdcall asn1_has_more(s_decoder *decoder, byte *end)
{
	if (end != 0)
		return decoder->at < end;
	if (asn1_has_bytes(decoder, 2))
	{
		if (decoder->at[0] != 0 || decoder->at[1] != 0)
			return 1;
	}
	return 0;
}

// Reads a bit string, also one in parts, as a copy or as a pointer into the message.
// @retail 0x3cb298
long __stdcall asn1_read_bit_string(s_decoder *decoder, dword tag, s_bits *value, long in_place)
{
	long constructed, open;
	dword length;
	s_bits part;
	if (asn1_read_tag(decoder, tag, &constructed) && asn1_read_length(decoder, &length, &open))
	{
		if (constructed)
		{
			s_decoder *inner;
			byte *end;
			value->length = 0;
			value->data = 0;
			if (!asn1_open_contents(decoder, length, open, &inner, &end))
				return 0;
			while (asn1_has_more(inner, end))
			{
				if (asn1_read_bit_string(inner, TAG_BIT_STRING, &part, in_place) && part.length != 0)
				{
					if (in_place)
					{
						*value = part;
						break;
					}
					value->data = (byte *)asn1_decoder_reallocate(inner, value->data, (value->length + part.length + 7) >> 3);
					if (value->data == 0)
						return 0;
					asn1_copy_bits(value->data, value->length, part.data, 0, part.length);
					value->length += part.length;
					if (value->length & 7)
						value->data[value->length >> 3] &= g_asn1_first_bits_2[value->length & 7];
				}
			}
			return asn1_close_structure(decoder, inner, end);
		}
		if (length == 0)
		{
			value->length = 0;
			value->data = 0;
			return 1;
		}
		if (length == 1)
		{
			value->length = 0;
			value->data = 0;
			decoder->at++;
			return 1;
		}
		if (*decoder->at < 8)
		{
			length--;
			value->length = length * 8 - *decoder->at;
			decoder->at++;
			if (in_place)
			{
				value->data = decoder->at;
				decoder->at += length;
				return 1;
			}
			if (value->length != 0)
			{
				value->data = (byte *)asn1_decoder_allocate(decoder, (value->length + 7) >> 3);
				if (value->data == 0)
					return 0;
				memcpy(value->data, decoder->at, length);
				if (value->length & 7)
					value->data[length - 1] &= g_asn1_first_bits_2[value->length & 7];
				decoder->at += length;
				return 1;
			}
			value->data = 0;
			return 1;
		}
		asn1_decoder_set_error(decoder, ASN1_ERR_CORRUPT);
	}
	return 0;
}

// Reads a bit string as a copy.
// @retail 0x3cb47f
long __stdcall asn1_read_bits(s_decoder *decoder, dword tag, s_bits *value)
{
	return asn1_read_bit_string(decoder, tag, value, 0);
}

// Reads bytes as a copy with a zero behind them; they may come in parts.
// @retail 0x3cb495
long __stdcall asn1_read_text(s_decoder *decoder, dword tag, s_bytes *value)
{
	long constructed, open;
	dword length;
	s_bytes part;
	if (asn1_read_tag(decoder, tag, &constructed) && asn1_read_length(decoder, &length, &open))
	{
		if (constructed)
		{
			s_decoder *inner;
			byte *end;
			value->length = 0;
			value->data = 0;
			if (!asn1_open_contents(decoder, length, open, &inner, &end))
				return 0;
			while (asn1_has_more(inner, end))
			{
				if (!asn1_read_text(inner, TAG_OCTET_STRING, &part))
					return 0;
				if (part.length != 0)
				{
					value->data = (byte *)asn1_decoder_reallocate(inner, value->data, value->length + part.length + 1);
					if (value->data == 0)
						return 0;
					memcpy(value->data + value->length, part.data, part.length);
					value->length += part.length;
					value->data[value->length] = 0;
				}
			}
			return asn1_close_structure(decoder, inner, end);
		}
		value->length = length;
		if (length != 0)
		{
			value->data = (byte *)asn1_decoder_allocate(decoder, length + 1);
			if (value->data == 0)
				return 0;
			memcpy(value->data, decoder->at, length);
			decoder->at += length;
			value->data[length] = 0;
		}
		else
			value->data = 0;
		return 1;
	}
	return 0;
}

// Reads a number with a sign of up to 32 bits.
// @retail 0x3cb5c4
long __stdcall asn1_read_int(s_decoder *decoder, dword tag, long *value)
{
	dword length;
	if (asn1_read_tag(decoder, tag, 0) && asn1_read_length(decoder, &length, 0))
	{
		byte *at = decoder->at;
		dword first = *at;
		dword sign = first & 0x80;
		switch (length)
		{
		case 1:
			*value = first;
			decoder->at++;
			break;
		case 2:
			*value = (first << 8) | at[1];
			decoder->at += 2;
			break;
		case 3:
			*value = (((first << 8) | at[1]) << 8) | at[2];
			decoder->at += 3;
			break;
		case 4:
			*value = (((((first << 8) | at[1]) << 8) | at[2]) << 8) | at[3];
			decoder->at += 4;
			break;
		default:
			asn1_decoder_set_error(decoder, length < 1 ? ASN1_ERR_CORRUPT : ASN1_ERR_LARGE);
			return 0;
		}
		if (sign)
			*value |= g_asn1_sign_extension[length - 1];
		return 1;
	}
	return 0;
}

// Reads a string that ends with a zero; it may come in parts.
// @retail 0x3cb698
long __stdcall asn1_read_string(s_decoder *decoder, dword tag, char **value)
{
	long constructed, open;
	dword length;
	char *part = 0;
	if (asn1_read_tag(decoder, tag, &constructed) && asn1_read_length(decoder, &length, &open))
	{
		if (constructed)
		{
			s_decoder *inner;
			byte *end;
			*value = 0;
			if (!asn1_open_contents(decoder, length, open, &inner, &end))
				return 0;
			while (asn1_has_more(inner, end))
			{
				if (!asn1_read_string(inner, TAG_OCTET_STRING, &part))
					return 0;
				dword used = asn1_string_length(*value);
				dword more = asn1_string_length(part);
				if (more != 0)
				{
					*value = (char *)asn1_decoder_reallocate(inner, *value, used + more + 1);
					if (*value == 0)
						return 0;
					memcpy(*value + used, part, more + 1);
				}
			}
			return asn1_close_structure(decoder, inner, end);
		}
		*value = (char *)asn1_decoder_allocate(decoder, length + 1);
		if (*value != 0)
		{
			memcpy(*value, decoder->at, length);
			(*value)[length] = 0;
			decoder->at += length;
			return 1;
		}
	}
	return 0;
}

// Reads a byte string. One in one piece stays in the message, parts are put together in new memory; parts of parts are an error
// (-1).
// @retail 0x3cb9cd
long __stdcall asn1_read_bytes_at_depth(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth)
{
	if (depth-- == 0)
	{
		asn1_decoder_set_error(decoder, ASN1_ERR_CORRUPT);
		return TOO_DEEP;
	}
	return read_parts(decoder, tag, value, in_place, depth);
}

// The same from the outside: any error is 0.
// @retail 0x3cbb06
long __stdcall asn1_read_byte_string(s_decoder *decoder, dword tag, s_bytes *value, long in_place)
{
	long result = asn1_read_bytes_at_depth(decoder, tag, value, in_place, PART_DEPTH);
	if (result == TOO_DEEP)
		result = 0;
	return result;
}

// Reads a byte string and puts its parts together.
// @retail 0x3cbb27
long __stdcall asn1_read_bytes(s_decoder *decoder, dword tag, s_bytes *value)
{
	return asn1_read_byte_string(decoder, tag, value, 0);
}

// Reads a time.
// @retail 0x3cbd6c
long __stdcall asn1_read_time(s_decoder *decoder, dword tag, s_asn1_time *value)
{
	char *text = 0;
	if (asn1_read_string(decoder, tag, &text))
	{
		if (asn1_text_to_time(value, text))
			return 1;
		asn1_decoder_set_error(decoder, ASN1_ERR_CORRUPT);
	}
	return 0;
}
