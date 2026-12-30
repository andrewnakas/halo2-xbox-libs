// Online library: reading ASN.1 values: tags, lengths, structures, numbers, strings, bits and times. kerberos_read.cpp calls these
// functions. A structure is read by asn1_open_structure, the functions for its members, and asn1_close_structure.
// Unless a sentence says otherwise a function goes on after what it has read and returns 1, or 0 after an error, which is then in the
// decoder: ASN1_ERR_EOD if the data end too early, ASN1_ERR_BADTAG for another tag, ASN1_ERR_CORRUPT, ASN1_ERR_LARGE or ASN1_ERR_MEMORY.
// `tag` is the one that must come. The contents of a "constructed" value are values with tags of their own: the members of a structure, or the
// parts of a string that was cut up. An "open" length is not told; two zeros end the contents then.
// @flags /O1 /Oi
#include "xonline_asn1.h"

#define k_number_full    (~k_tag_number)        // the bits of a tag that its number must not reach. See asn1_read_tag
#define k_length_largest 0x84                   // first byte of a length that has four more bytes; longer ones are refused

#define k_part_depth 2                          // a string and its parts, but no parts of parts
#define k_too_deep   (-1)                       // result of asn1_read_bytes_at_depth

// What a number below 0 of 1 to 4 bytes gets in front of them.
extern const dword g_asn1_sign_extension[4];

// Reads a byte string, whose own parts may be `depth` deep; the body of asn1_read_bytes_at_depth. A string in one piece stays in the message,
// parts are joined in new memory. With `in_place` they are not: the first part that is not empty is taken, and it is an error if anything
// follows it. After a part that cannot be read it goes on where that reading has stopped; the error stays in the decoder. Parts that are too
// deep end it with k_too_deep.
__forceinline long read_parts(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth)
{
	long constructed, open;
	dword length;
	if (!(asn1_read_tag(decoder, tag, &constructed) && asn1_read_length(decoder, &length, &open)))
		return 0;
	if (constructed == 0)
	{
		// in one piece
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
		// in parts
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
			long result = asn1_read_bytes_at_depth(inner, k_tag_octet_string, &part, in_place, depth);
			if (result == k_too_deep)
				return k_too_deep;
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

// Begins to read the contents of a value whose tag and length are read already. `inner` gets the decoder to go on with, `end` where the
// contents end. With a known length that is the same decoder; with an open one a decoder of its own is made, and the end is 0. Returns 0 if
// none can be made; no error is set then.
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
	if (asn1_decoder_create(decoder->arena, decoder->module, inner, decoder->at, open
		? decoder->size - (dword)decoder->at + (dword)decoder->buffer : length, decoder) >= 0)
	{
		*end = open ? 0 : (*inner)->buffer + (*inner)->size;
		return 1;
	}
	return 0;
}

// Reads a tag, which must be `tag`. If `constructed` is not 0 it gets whether the value is constructed, and both are allowed; else that must
// be as in `tag`, too. As in the original a number that is too large is not always noticed, because the test comes before each shift by 7
// bits: of a number of 33 to 36 bits the top ones get lost, and its tag can pass for the one that is wanted. asn1_peek_tag does the same.
// @retail 0x3caacd
long __stdcall asn1_read_tag(s_decoder *decoder, dword tag, long *constructed)
{
	if (asn1_has_bytes(decoder, 1))
	{
		dword value = *decoder->at;
		dword kind = value & (k_tag_byte_class | k_tag_byte_constructed);
		dword number = value & k_tag_byte_number;
		decoder->at++;
		// a large number is in the bytes that follow, 7 bits in each
		if (number == k_tag_byte_long)
		{
			dword next;
			number = 0;
			do
			{
				if (!asn1_has_bytes(decoder, 1))
					return 0;
				next = *decoder->at;
				decoder->at++;
				if (number & k_number_full)
				{
					asn1_decoder_set_error(decoder, ASN1_ERR_BADTAG);
					return 0;
				}
				number = (number << 7) | (next & k_tag_byte_part);
			} while (next & k_tag_byte_more);
		}
		if (constructed != 0)
		{
			*constructed = kind & k_tag_byte_constructed;
			kind &= ~k_tag_byte_constructed;
		}
		if (tag == ((kind << 24) | number))
			return 1;
		asn1_decoder_set_error(decoder, ASN1_ERR_BADTAG);
	}
	return 0;
}

// Reads a length and checks that the stated number of bytes is available. If the caller supplies `open`, `*open` gets 1 for an
// open length and 0 for a known length. If the caller passes 0 for `open`, an open length is an error.
// @retail 0x3cab5f
long __stdcall asn1_read_length(s_decoder *decoder, dword *length, long *open)
{
	if (open != 0)
		*open = 0;
	if (asn1_has_bytes(decoder, 1))
	{
		dword first = *decoder->at;
		decoder->at++;
		if (first < k_length_open)
			*length = first;
		else if (first == k_length_open)
		{
			*length = 0;
			if (open == 0)
				goto failed;
			*open = 1;
		}
		else if (first <= k_length_largest)
		{
			dword bytes = first - k_length_open;
			if (!asn1_has_bytes(decoder, bytes))
				return 0;
			dword value = 0;
			// each case falls through to the next one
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

// Reads the tag and length of a structure and prepares to read its members. `inner` gets the decoder for the members.
// `end` gets the address after the contents or 0 for an open length. Pass both results to asn1_close_structure.
// If `inner` is 0, the current decoder reads the members. If a child decoder is needed and cannot be created, the function returns 0 without
// setting an error in the decoder.
// @retail 0x3cac38
long __stdcall asn1_open_structure(s_decoder *decoder, dword tag, s_decoder **inner, byte **end)
{
	dword length;
	long open;
	if (inner != 0)
		*inner = decoder;
	if (asn1_read_tag(decoder, tag | k_tag_constructed, 0) && asn1_read_length(decoder, &length, &open))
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

// Looks at the next tag without reading it, so that a missing member can be noticed; returns 1. `*tag` gets it without the bit for constructed
// values. At the end of the data the tag and the result are 0, which is no error. They are 0 as well if a tag of several bytes is cut off,
// also without an error, or too large (ASN1_ERR_BADTAG); the decoder is then after the last byte that was looked at.
// @retail 0x3caca7
long __stdcall asn1_peek_tag(s_decoder *decoder, dword *tag)
{
	*tag = 0;
	byte *start = decoder->at;
	byte *next = start + 1;
	if (next <= decoder->buffer + decoder->size)
	{
		dword kind = *start & k_tag_byte_class;
		dword number = *start & k_tag_byte_number;
		decoder->at = next;
		if (number == k_tag_byte_long)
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
				if (number & k_number_full)
				{
					asn1_decoder_set_error(decoder, ASN1_ERR_BADTAG);
					return 0;
				}
				number = (number << 7) | (value & k_tag_byte_part);
			} while (value & k_tag_byte_more);
		}
		*tag = (kind << 24) | number;
		decoder->at = start;
		return 1;
	}
	return 0;
}

// Reads a number without a sign of up to 32 bits; it may have a zero byte in front.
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
				// falls through to the next case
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

// Ends a structure: `inner` must be exactly at its end, or at the two zeros that end one of open length. `decoder` goes on after it.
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

// Returns true if a structure has more in it. If its length is open and the data has ended, 0 with the error ASN1_ERR_EOD.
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

// Reads a bit string in one piece or in parts and gives its length in bits. For a string in one piece, the first content byte,
// if present, gives the number of unused bits in the last byte. A string in parts contains separately tagged bit strings.
// The result is a copy of all parts, unless `in_place` is set, which nobody here does: then it points into the message, and the first part that
// is not empty must be the last. After a failed read of a part, reading resumes where it stopped. The function can therefore return 1 with an
// error in the decoder.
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
			// in parts: reads each one and puts its bits after those before
			s_decoder *inner;
			byte *end;
			value->length = 0;
			value->data = 0;
			if (!asn1_open_contents(decoder, length, open, &inner, &end))
				return 0;
			while (asn1_has_more(inner, end))
			{
				if (asn1_read_bit_string(inner, k_tag_bit_string, &part, in_place) && part.length != 0)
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
		// in one piece; a length of 0 or 1 is an empty string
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

// Reads bytes as a copy with a zero after them, which the length does not count; they may come in parts. Without any the pointer is 0.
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
			// in parts, which are put together
			s_decoder *inner;
			byte *end;
			value->length = 0;
			value->data = 0;
			if (!asn1_open_contents(decoder, length, open, &inner, &end))
				return 0;
			while (asn1_has_more(inner, end))
			{
				if (!asn1_read_text(inner, k_tag_octet_string, &part))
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

// Reads a string as a copy with a zero after it; it may come in parts. An empty one is a text without letters, but if it comes in parts the
// pointer is 0.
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
			// in parts, which are put together
			s_decoder *inner;
			byte *end;
			*value = 0;
			if (!asn1_open_contents(decoder, length, open, &inner, &end))
				return 0;
			while (asn1_has_more(inner, end))
			{
				if (!asn1_read_string(inner, k_tag_octet_string, &part))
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

// Reads a byte string in one piece or in parts, see read_parts above. `depth` is how deeply strings may be nested, this one included;
// if they are deeper the result is k_too_deep, with the error ASN1_ERR_CORRUPT.
// @retail 0x3cb9cd
long __stdcall asn1_read_bytes_at_depth(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth)
{
	if (depth-- == 0)
	{
		asn1_decoder_set_error(decoder, ASN1_ERR_CORRUPT);
		return k_too_deep;
	}
	return read_parts(decoder, tag, value, in_place, depth);
}

// Reads a byte string in one piece or in parts; parts with parts of their own are the error ASN1_ERR_CORRUPT. With `in_place`, which nobody here
// sets, nothing is copied, but then only the last part may have contents. After any other part that cannot be read it goes on where that
// reading has stopped, so the result can be 1 with an error in the decoder.
// @retail 0x3cbb06
long __stdcall asn1_read_byte_string(s_decoder *decoder, dword tag, s_bytes *value, long in_place)
{
	long result = asn1_read_bytes_at_depth(decoder, tag, value, in_place, k_part_depth);
	if (result == k_too_deep)
		result = 0;
	return result;
}

// Reads a byte string: gives a pointer into the message, or a copy in new memory if it comes in parts. If one of these cannot be read the
// result can still be 1, with an error in the decoder.
// @retail 0x3cbb27
long __stdcall asn1_read_bytes(s_decoder *decoder, dword tag, s_bytes *value)
{
	return asn1_read_byte_string(decoder, tag, value, 0);
}

// Reads a time, which is a text in the message.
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
