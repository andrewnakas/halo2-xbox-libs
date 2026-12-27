// Online library: the run-time part of the ASN.1 (BER) coder behind the logon messages: memory from a fixed arena, the encoder and
// decoder objects, tags and lengths, and the reading and writing of numbers, strings, bit strings and times.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int strlen(const char *);
	char *strcpy(char *, const char *);
	int __cdecl sprintf(char *, const char *, ...);
}

// results, with the names of the public msasn1.h: 0 is good, above 0 a warning, below 0 an error
#define ASN1_WRN_NOEOD           0x3ea        // 1002: the message ends before the data do
#define ASN1_ERR_EOD             0xfffffc16   // -1002: the data end too early
#define ASN1_ERR_CORRUPT         0xfffffc15   // -1003
#define ASN1_ERR_LARGE           0xfffffc14   // -1004: a value, the message or its depth is too large
#define ASN1_ERR_MEMORY          0xfffffc12   // -1006
#define ASN1_ERR_OVERFLOW        0xfffffc11   // -1007: the buffer of the caller is full
#define ASN1_ERR_BADPDU          0xfffffc10   // -1008: no such type, or it cannot be coded this way
#define ASN1_ERR_BADARGS         0xfffffc0f   // -1009
#define ASN1_ERR_BADTAG          0xfffffc0d   // -1011
#define ASN1_ERR_RULE            0xfffffc0b   // -1013: rules that are not supported

// rules of coding
#define RULES_PACKED 3                        // 1 aligned, 2 unaligned
#define RULES_TAGGED 0x700                    // 0x100 BER, 0x200 CER, 0x400 DER
#define RULES_CER    0x200                    // structures have no length, two zeros end them

// what to do with the buffer
#define CODER_APPEND     1
#define CODER_FROM_START 4
#define CODER_SET_BUFFER 8                    // the buffer is the caller's
#define CODER_OWN_BUFFER 0x10                 // the coder makes it

// tags: the class in the top bits, the number in the low ones
#define TAG_CONSTRUCTED      0x20000000       // the contents are values with tags of their own
#define TAG_BIT_STRING       3
#define TAG_OCTET_STRING     4
#define TAG_BYTE_CONSTRUCTED 0x20             // the same bit in the first byte of a tag
#define TAG_BYTE_LONG        0x1f             // the number follows in more bytes, 7 bits each

#define PART_SIZE  1000                       // a longer string is written in parts
#define PART_DEPTH 2                          // a string and its parts, but no parts of parts
#define TOO_DEEP   (-1)

struct s_bytes { dword length; byte *data; };
struct s_bits { dword length; byte *data; };                     // length in bits
struct s_time { word year; byte month, day, hour, minute, second; word milliseconds; byte utc; short offset; };   // 14 bytes; offset in minutes

struct s_arena                    // memory for one message
{
	byte *start;
	byte *end;                    // 0x4
	byte *next;                   // 0x8
};

struct s_encoder;
struct s_decoder;
typedef long (__stdcall *write_type)(s_encoder *, const void *value);
typedef long (__stdcall *write_tagged)(s_encoder *, dword tag, const void *value);
typedef long (__stdcall *read_type)(s_decoder *, void *value);
typedef long (__stdcall *read_tagged)(s_decoder *, dword tag, void *value);
typedef void (__stdcall *release_type)(void *value);

struct s_asn_module              // describes the messages: for each type its functions and its size
{
	dword name;
	dword rules;                  // 0x4: RULES_..
	dword flags;                  // 0x8: new coders begin with them
	dword count;                  // 0xc: of the types
	const release_type *release;  // 0x10
	const dword *sizes;           // 0x14
	const void *const *write;     // 0x18
	const void *const *read;      // 0x1c
};

struct s_encoder                  // 0x3c bytes
{
	s_arena *arena;
	dword magic;                  // 0x4: "ENCD"
	dword unknown_8;
	s_asn_module *module;         // 0xc
	byte *buffer;                 // 0x10
	dword size;                   // 0x14
	dword length;                 // 0x18: used of the buffer, set at the end
	long error;                   // 0x1c: ASN1_..
	dword bit;                    // 0x20: used of the current byte, for the packed rules
	byte *at;                     // 0x24
	dword reserved;               // 0x28: bytes left free at the start of the buffer
	dword rules;                  // 0x2c
	dword flags;                  // 0x30: CODER_..
	s_encoder *parent;            // 0x34: itself if there is none
	s_encoder *child;             // 0x38
};

struct s_decoder                  // 0x54 bytes
{
	s_arena *arena;
	dword magic;                  // 0x4: "DECD"
	dword unknown_8;
	s_asn_module *module;         // 0xc
	byte *buffer;                 // 0x10
	dword size;                   // 0x14
	dword length;                 // 0x18: used of the buffer, set at the end
	long error;                   // 0x1c: ASN1_..
	dword bit;                    // 0x20: used of the current byte, for the packed rules
	byte *at;                     // 0x24
	dword rules;                  // 0x28
	dword flags;                  // 0x2c
	s_decoder *parent;            // 0x30: itself if there is none
	s_decoder *child;             // 0x34
	dword depth;                  // 0x38
	long fixed;                   // 0x3c: values go to memory of the caller
	void *fixed_memory;           // 0x40
	dword fixed_size;             // 0x44
	byte *fixed_next;             // 0x48
	dword fixed_left;             // 0x4c
	dword total;                  // 0x50: memory that the message has taken
};

extern const dword data_466d58, data_466d5c;                      // how deep decoders may stand in each other, and the largest message
extern const byte data_56cd18[], data_56cd24[], data_56cd70[];   // the first n bits of a byte (twice), the last n bits
extern const dword data_56cd2c[4];                                // sign extension of numbers of 1 to 4 bytes
extern const dword data_56cd3c[5], data_56cd50[4], data_56cd60[4];   // first values that need one byte more: tags, lengths, numbers

__forceinline byte *allocate(s_arena *arena, dword size)
{
	byte *result = arena->next;
	arena->next += (size + 3) & ~3;
	if (arena->next > arena->end)
	{
		arena->next = result;
		result = 0;
	}
	return result;
}

void __stdcall function_3c9fe2(s_decoder *decoder)
{
	if (decoder->bit != 0)
	{
		decoder->bit = 0;
		decoder->at++;
	}
}

void __stdcall function_3c9ff6(s_encoder *encoder)
{
	if (encoder->bit != 0)
	{
		encoder->at++;
		encoder->bit = 0;
	}
}

void __stdcall function_3ca00a(s_encoder *encoder)
{
	if (encoder != 0)
	{
		s_encoder *parent = encoder->parent;
		if (encoder != parent)
			parent->child = 0;
	}
}

void __stdcall function_3ca020(s_encoder *encoder)
{
	if (encoder != 0)
		function_3ca00a(encoder);
}

void __stdcall function_3ca02f(s_decoder *decoder)
{
	if (decoder != 0)
	{
		s_decoder *parent = decoder->parent;
		if (decoder != parent)
			parent->child = 0;
	}
}

void __stdcall function_3ca045(s_decoder *decoder, void *value, dword type)
{
	if (decoder != 0 && value != 0 && type != -1)
	{
		s_asn_module *module = decoder->module;
		if (type < module->count)
		{
			release_type release = module->release[type];
			if (release != 0)
				release(value);
		}
	}
}

void __stdcall function_3ca078(s_asn_module *module, dword, dword rules, dword flags, dword count, const void *const *write, const void *const *read, const release_type *release, const dword *sizes, dword name)
{
	module->name = name;
	module->rules = rules;
	module->flags = flags;
	module->count = count;
	module->release = release;
	module->sizes = sizes;
	if ((rules & RULES_PACKED) || (rules & RULES_TAGGED))
	{
		module->write = write;
		module->read = read;
	}
}

dword __stdcall function_3ca0bb(dword value, const dword *limits, dword count)
{
	for (dword i = 0; i < count; i++)
		if (value < limits[i])
			return i + 1;
	return count + 1;
}

void __stdcall function_3ca0df(s_encoder *encoder, dword length, dword bytes)
{
	if (bytes > 1)
	{
		*encoder->at = (byte)bytes + 0x7f;
		encoder->at++;
	}
	switch (bytes)
	{
	case 5:
		*encoder->at = (byte)(length >> 24);
		encoder->at++;
	case 4:
		*encoder->at = (byte)(length >> 16);
		encoder->at++;
	case 3:
		*encoder->at = (byte)(length >> 8);
		encoder->at++;
	default:
		*encoder->at = (byte)length;
		encoder->at++;
	}
}

void __stdcall function_3ca13c(byte *to, dword to_bit, const byte *from, dword from_bit, dword count)
{
	if (count == 0)
		return;
	if (to_bit >= 8)
	{
		to += to_bit >> 3;
		to_bit &= 7;
	}
	if (from_bit >= 8)
	{
		from += from_bit >> 3;
		from_bit &= 7;
	}
	if (to_bit != 0)
	{
		dword left = 8 - to_bit;
		if (count >= left)
		{
			if (from_bit < to_bit)
			{
				*to |= (*from >> (to_bit - from_bit)) & data_56cd70[left];
				to++;
				count -= left;
				from_bit += left;
			}
			else if (from_bit == to_bit)
			{
				*to |= *from & data_56cd70[left];
				from++;
				to++;
				count -= left;
				from_bit = 0;
			}
			else
			{
				*to |= ((*from & data_56cd70[8 - from_bit]) << (from_bit - to_bit)) | (from[1] >> (8 - (from_bit - to_bit)));
				from++;
				to++;
				from_bit -= to_bit;
				count -= left;
			}
		}
		else
		{
			if (from_bit <= to_bit)
				*to |= ((*from >> (8 - count - from_bit)) & data_56cd70[count]) << (left - count);
			else
			{
				*to |= (*from & data_56cd70[8 - from_bit]) << (from_bit - to_bit);
				if (count > 8 - from_bit)
					*to |= (from[1] >> (16 - count - from_bit)) << (left - count);
			}
			return;
		}
	}
	if (count >= 8)
	{
		if (from_bit == 0)
		{
			dword bytes = count >> 3;
			memcpy(to, from, bytes);
			to += bytes;
			from += bytes;
			count &= 7;
		}
		else
		{
			dword shift = 8 - from_bit;
			do
			{
				*to = (*from << from_bit) | (from[1] >> shift);
				to++;
				from++;
				count -= 8;
			} while (count >= 8);
		}
	}
	if (count != 0)
	{
		*to = (*from << from_bit) & data_56cd18[count];
		if (count + from_bit > 8)
			*to |= (from[1] & data_56cd18[count + from_bit - 8]) >> (8 - from_bit);
	}
}

long __stdcall function_3ca325(const char *text)
{
	if (text == 0)
		return 0;
	return strlen(text);
}

long __stdcall function_3ca33c(s_encoder *encoder, long error)
{
	for (; encoder != 0; encoder = encoder->parent)
	{
		encoder->error = error;
		if (encoder == encoder->parent)
			break;
	}
	return error;
}

long __stdcall function_3ca359(s_decoder *decoder, long error)
{
	for (; decoder != 0; decoder = decoder->parent)
	{
		decoder->error = error;
		if (decoder == decoder->parent)
			break;
	}
	return error;
}

long __stdcall is_digit_3ca376(char c)
{
	if (c >= '0' && c <= '9')
		return 1;
	return 0;
}

long __stdcall function_3ca38e(const char *text, dword count)
{
	const char *at = text;
	long value = 0;
	while (count != 0)
	{
		char c = *at;
		count--;
		if (c == 0)
			break;
		value = value * 10 + c - '0';
		at++;
	}
	return value;
}

long __stdcall function_3ca3b5(char *text, const s_time *time)
{
	if (text != 0 && time != 0)
	{
		sprintf(text, "%04d%02d%02d%02d%02d%02d", time->year, time->month, time->day, time->hour, time->minute, time->second);
		if (time->milliseconds != 0)
		{
			if (time->milliseconds % 100 == 0)
				sprintf(text + 14, ".%01d", time->milliseconds / 100);
			else if (time->milliseconds % 10 == 0)
				sprintf(text + 14, ".%02d", time->milliseconds / 10);
			else
				sprintf(text + 14, ".%03d", time->milliseconds);
		}
		if (time->utc)
			strcpy(text + function_3ca325(text), "Z");
		else if (time->offset > 0)
		{
			if (time->offset % 60 != 0)
				sprintf(text + function_3ca325(text), "+%04d", time->offset / 60 * 100 + time->offset % 60);
			else
				sprintf(text + function_3ca325(text), "+%02d", time->offset / 60);
		}
		else if (time->offset < 0)
		{
			if (time->offset % 60 != 0)
				sprintf(text + function_3ca325(text), "-%04d", -(time->offset % 60) - time->offset / 60 * 100);
			else
				sprintf(text + function_3ca325(text), "-%02d", time->offset / -60);
		}
		return 1;
	}
	return 0;
}

// the digits of a fraction in units of 1 / scale
static dword __stdcall fraction_3ca4dc(const char *text, dword scale, const char **end)
{
	dword value = 0;
	while (is_digit_3ca376(*text))
	{
		if (scale != 1)
		{
			scale /= 10;
			value = value * 10 + *text - '0';
		}
		text++;
	}
	*end = text;
	return value * scale;
}

long __stdcall function_3ca529(s_time *time, const char *text)
{
	if (time != 0 && text != 0)
	{
		long year, month, day, hour;
		long offset = 0, utc = 0, minute = 0, second = 0, milliseconds = 0;
		const char *at;
		dword value;
		if (function_3ca325(text) >= 10)
		{
			year = function_3ca38e(text, 4);
			month = function_3ca38e(text + 4, 2);
			day = function_3ca38e(text + 6, 2);
			hour = function_3ca38e(text + 8, 2);
			at = text + 10;
			if (*at == '.' || *at == ',')
			{
				value = fraction_3ca4dc(at + 1, 10000000, &at) * 60;
				minute = value / 10000000;
				value = value % 10000000 * 60;
				second = value / 10000000;
				milliseconds = value % 10000000 / 10000;
			}
			else if (is_digit_3ca376(*at))
			{
				minute = function_3ca38e(at, 2);
				at += 2;
				if (*at == '.' || *at == ',')
				{
					value = fraction_3ca4dc(at + 1, 100000, &at) * 60;
					second = value / 100000;
					milliseconds = value % 100000 / 100;
				}
				else if (is_digit_3ca376(*at))
				{
					second = function_3ca38e(at, 2);
					at += 2;
					if (*at == '.' || *at == ',')
						milliseconds = fraction_3ca4dc(at + 1, 1000, &at);
				}
			}
			if (*at == 'Z')
			{
				utc = 1;
				at++;
			}
			else if (*at == '+')
			{
				value = fraction_3ca4dc(at + 1, 10000, &at);
				offset = value / 100 * 60 + value % 100;
			}
			else if (*at == '-')
			{
				value = fraction_3ca4dc(at + 1, 10000, &at);
				offset = -(long)(value % 100) - value / 100 * 60;
			}
			if (*at == 0)
			{
				time->year = (word)year;
				time->month = (byte)month;
				time->day = (byte)day;
				time->hour = (byte)hour;
				time->minute = (byte)minute;
				time->second = (byte)second;
				time->milliseconds = (word)milliseconds;
				time->utc = (byte)utc;
				time->offset = (short)offset;
				return 1;
			}
		}
	}
	return 0;
}

long __stdcall function_3ca718(s_decoder *decoder, dword bits)
{
	if ((((__int64)decoder->at - (__int64)decoder->buffer) * 8 + decoder->bit + bits) >> 32 != 0)
	{
		function_3ca359(decoder, ASN1_ERR_LARGE);
		return 0;
	}
	if ((decoder->at - decoder->buffer) * 8 + decoder->bit + bits <= decoder->size * 8)
		return 1;
	function_3ca359(decoder, ASN1_ERR_EOD);
	return 0;
}

long __stdcall function_3ca784(s_decoder *decoder)
{
	function_3c9fe2(decoder);
	if (decoder->buffer == decoder->at)
	{
		if (!function_3ca718(decoder, 8))
			return 0;
		if (*decoder->at == 0)
			decoder->at++;
		else
		{
			function_3ca359(decoder, ASN1_ERR_CORRUPT);
			return 0;
		}
	}
	decoder->length = decoder->at - decoder->buffer;
	if (decoder->length < decoder->size)
		function_3ca359(decoder, ASN1_WRN_NOEOD);
	return 1;
}

__forceinline byte *copy_to_new(s_arena *arena, const byte *old, dword size)
{
	byte **next = &arena->next;
	byte *result = *next;
	dword rounded = (size + 3) & ~3;
	*next += rounded;
	if (*next > arena->end)
	{
		*next = result;
		result = 0;
	}
	else
		memcpy(result, old, rounded);
	return result;
}

__forceinline byte *grow(s_arena *arena, byte *old, dword old_size, dword size)
{
	old_size = (old_size + 3) & ~3;
	byte *next = arena->next;
	if (next == old + old_size)
	{
		size = (size + 3) & ~3;
		arena->next += size - old_size;
		if (arena->next > arena->end)
		{
			arena->next = next;
			return 0;
		}
		return old;
	}
	byte *result = arena->next;
	size = (size + 3) & ~3;
	arena->next += size;
	if (arena->next > arena->end)
	{
		arena->next = result;
		result = 0;
	}
	else
		memcpy(result, old, size);
	return result;
}

long __stdcall function_3ca7de(s_encoder *encoder, dword bytes)
{
	if (bytes != 0)
	{
		byte *old = encoder->buffer;
		if (old != 0)
		{
			if (encoder->size - (encoder->bit != 0) - (dword)encoder->at + (dword)old >= bytes)
				return 1;
			if (encoder->flags & CODER_SET_BUFFER)
			{
				function_3ca33c(encoder, ASN1_ERR_OVERFLOW);
				return 0;
			}
			dword old_size = encoder->size;
			if (encoder->rules & RULES_PACKED)
				encoder->size = encoder->size + (bytes > 0x80 ? bytes : 0x80);
			else
				encoder->size = encoder->size + ((bytes > old_size ? bytes : old_size) < 0x100 ? (bytes > old_size ? bytes : old_size) : 0x100);
			encoder->buffer = grow(encoder->arena, old, old_size, encoder->size);
			if (encoder->buffer != 0)
			{
				encoder->at += encoder->buffer - old;
				return 1;
			}
		}
		else
		{
			dword reserved = encoder->reserved;
			encoder->size = bytes + reserved > 0x80 ? bytes + reserved : 0x80;
			encoder->buffer = allocate(encoder->arena, encoder->size);
			if (encoder->buffer != 0)
			{
				encoder->at = encoder->buffer + encoder->reserved;
				return 1;
			}
			encoder->at = 0;
		}
		function_3ca33c(encoder, ASN1_ERR_MEMORY);
		return 0;
	}
	return 1;
}

long __stdcall function_3ca92b(s_arena *arena, s_asn_module *module, s_decoder **out, byte *data, dword size, s_decoder *parent)
{
	if ((parent != 0 && parent->depth > data_466d58) || (data != 0 && size > data_466d5c))
		return ASN1_ERR_LARGE;
	if (module != 0 && out != 0)
	{
		*out = 0;
		s_decoder *decoder = (s_decoder *)allocate(arena, sizeof(s_decoder));
		if (decoder != 0)
		{
			memset(decoder, 0, sizeof(*decoder));
			decoder->error = 0;
			decoder->arena = arena;
			decoder->magic = 'DCED';
			decoder->flags = module->flags;
			decoder->module = module;
			if (data != 0)
			{
				decoder->flags |= CODER_SET_BUFFER;
				decoder->at = data;
				decoder->buffer = data;
				decoder->size = size;
			}
			if (parent != 0)
			{
				decoder->parent = parent;
				decoder->rules = parent->rules;
				decoder->depth = parent->depth + 1;
			}
			else
			{
				decoder->parent = decoder;
				decoder->rules = module->rules;
			}
			if (parent != 0)
				parent->child = decoder;
			*out = decoder;
			return 0;
		}
		return ASN1_ERR_MEMORY;
	}
	return ASN1_ERR_BADARGS;
}

long __stdcall function_3caa0b(s_decoder *decoder)
{
	decoder->length = decoder->at - decoder->buffer;
	if (decoder->length < decoder->size)
		function_3ca359(decoder, ASN1_WRN_NOEOD);
	return 1;
}

long __stdcall function_3caa2e(s_decoder *decoder, dword bytes)
{
	if (decoder->at + bytes >= decoder->at && decoder->at + bytes <= decoder->buffer + decoder->size)
		return 1;
	function_3ca359(decoder, ASN1_ERR_EOD);
	return 0;
}

long __stdcall function_3caa5e(s_decoder *decoder, dword length, long open, s_decoder **inner, byte **end)
{
	if (inner != 0)
		*inner = decoder;
	if (end != 0 && !open)
	{
		*end = decoder->at + length;
		return 1;
	}
	if (function_3ca92b(decoder->arena, decoder->module, inner, decoder->at, open ? decoder->size - (dword)decoder->at + (dword)decoder->buffer : length, decoder) >= 0)
	{
		*end = open ? 0 : (*inner)->buffer + (*inner)->size;
		return 1;
	}
	return 0;
}

long __stdcall function_3caacd(s_decoder *decoder, dword tag, long *constructed)
{
	if (function_3caa2e(decoder, 1))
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
				if (!function_3caa2e(decoder, 1))
					return 0;
				next = *decoder->at;
				decoder->at++;
				if (number & 0xe0000000)
				{
					function_3ca359(decoder, ASN1_ERR_BADTAG);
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
		function_3ca359(decoder, ASN1_ERR_BADTAG);
	}
	return 0;
}

long __stdcall function_3cab5f(s_decoder *decoder, dword *length, long *open)
{
	if (open != 0)
		*open = 0;
	if (function_3caa2e(decoder, 1))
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
			if (!function_3caa2e(decoder, bytes))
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
		return function_3caa2e(decoder, *length);
failed:
		function_3ca359(decoder, ASN1_ERR_CORRUPT);
	}
	return 0;
}

long __stdcall function_3cac38(s_decoder *decoder, dword tag, s_decoder **inner, byte **end)
{
	dword length;
	long open;
	if (inner != 0)
		*inner = decoder;
	if (function_3caacd(decoder, tag | TAG_CONSTRUCTED, 0) && function_3cab5f(decoder, &length, &open))
	{
		if (inner == 0)
		{
			*end = open ? 0 : decoder->at + length;
			return 1;
		}
		return function_3caa5e(decoder, length, open, inner, end);
	}
	return 0;
}

long __stdcall function_3caca7(s_decoder *decoder, dword *tag)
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
					function_3ca359(decoder, ASN1_ERR_BADTAG);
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

long __stdcall function_3cad32(s_decoder *decoder, dword tag, dword *value)
{
	dword length;
	if (function_3caacd(decoder, tag, 0) && function_3cab5f(decoder, &length, 0))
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
				function_3ca359(decoder, ASN1_ERR_LARGE);
				return 0;
			}
			return 1;
		}
		function_3ca359(decoder, ASN1_ERR_CORRUPT);
	}
	return 0;
}

long __stdcall function_3cae33(s_decoder *decoder, s_decoder *inner, byte *end)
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
	else if (function_3caa2e(inner, 2))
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
		function_3ca02f(inner);
	if (error == 0)
		return 1;
	function_3ca359(decoder, error);
	return 0;
}

long __stdcall function_3caeae(s_decoder *decoder, byte *end)
{
	if (end != 0)
		return decoder->at < end;
	if (function_3caa2e(decoder, 2))
	{
		if (decoder->at[0] != 0 || decoder->at[1] != 0)
			return 1;
	}
	return 0;
}

void *__stdcall function_3caeed(s_decoder *decoder, dword size)
{
	byte *result = 0;
	dword wanted = size;
	size = (size + 3) & ~3;
	decoder->total += size;
	if (decoder->fixed)
	{
		if (decoder->fixed_left >= size)
		{
			result = decoder->fixed_next;
			decoder->fixed_next += size;
			decoder->fixed_left -= size;
		}
	}
	else
		result = wanted > size ? 0 : allocate(decoder->arena, size);
	if (result == 0)
		function_3ca359(decoder, ASN1_ERR_MEMORY);
	return result;
}

void *__stdcall function_3caf58(s_decoder *decoder, void *old, dword size)
{
	void *result = 0;
	dword wanted = size;
	size = (size + 3) & ~3;
	decoder->total += size;
	if (decoder->fixed)
	{
		if (old == 0)
			result = function_3caeed(decoder, wanted);
	}
	else if (wanted <= size)
	{
		if (old != 0)
			result = copy_to_new(decoder->arena, (byte *)old, size);
		else
			result = allocate(decoder->arena, size);
	}
	if (result == 0)
		function_3ca359(decoder, ASN1_ERR_MEMORY);
	return result;
}

long __stdcall function_3caff1(s_encoder *encoder)
{
	function_3c9ff6(encoder);
	if (encoder->buffer != 0)
	{
		if (encoder->buffer == encoder->at)
		{
			*encoder->at = 0;
			encoder->at++;
		}
		encoder->length = encoder->at - encoder->buffer;
		return 1;
	}
	return function_3ca7de(encoder, 1);
}

long __stdcall function_3cb028(s_arena *arena, s_asn_module *module, s_encoder **out, byte *data, dword size, s_encoder *parent)
{
	if (module != 0 && out != 0)
	{
		*out = 0;
		s_encoder *encoder = (s_encoder *)allocate(arena, sizeof(s_encoder));
		if (encoder != 0)
		{
			memset(encoder, 0, sizeof(*encoder));
			encoder->error = 0;
			encoder->arena = arena;
			encoder->magic = 'DCNE';
			encoder->flags = module->flags;
			encoder->module = module;
			if (data != 0 && size != 0)
			{
				encoder->flags |= CODER_SET_BUFFER;
				encoder->buffer = data;
				encoder->at = data;
				encoder->size = size;
			}
			if (parent != 0)
			{
				encoder->parent = parent;
				encoder->rules = parent->rules;
			}
			else
			{
				encoder->parent = encoder;
				encoder->rules = module->rules;
			}
			if (!(encoder->flags & CODER_SET_BUFFER) && parent != 0)
			{
				if (encoder->rules & RULES_PACKED)
					;
				else if (encoder->rules & RULES_TAGGED)
					;
				else
					return ASN1_ERR_RULE;
				if (!function_3ca7de(encoder, 1))
					return ASN1_ERR_MEMORY;
				*encoder->buffer = 0;
			}
			if (parent != 0)
				parent->child = encoder;
			*out = encoder;
			return 0;
		}
		return ASN1_ERR_MEMORY;
	}
	return ASN1_ERR_BADARGS;
}

long __stdcall function_3cb105(s_decoder *decoder, void **value, dword type, dword flags, byte *data, dword size)
{
	long result;
	if (decoder != 0 && value != 0)
	{
		function_3ca359(decoder, 0);
		*value = 0;
		if (flags & CODER_SET_BUFFER)
		{
			if (data == 0 || size == 0)
			{
				result = function_3ca359(decoder, ASN1_ERR_BADARGS);
				goto done;
			}
			decoder->buffer = data;
			decoder->size = size;
			decoder->at = data;
			decoder->length = 0;
			decoder->bit = 0;
		}
		else if ((flags & CODER_FROM_START) || !((decoder->flags | flags) & CODER_APPEND))
		{
			decoder->at = decoder->buffer;
			decoder->length = 0;
			decoder->bit = 0;
		}
		if (decoder->size > data_466d5c)
		{
			result = function_3ca359(decoder, ASN1_ERR_LARGE);
			goto done;
		}
		if (type < decoder->module->count)
		{
			decoder->total = 0;
			if (decoder->fixed_memory == 0 || decoder->fixed_size == 0)
				decoder->fixed = 0;
			dword bytes = decoder->module->sizes[type];
			*value = function_3caeed(decoder, bytes);
			if (*value != 0)
			{
				if (decoder->rules & RULES_PACKED)
				{
					read_type read = (read_type)decoder->module->read[type];
					if (read == 0)
					{
						result = function_3ca359(decoder, ASN1_ERR_BADPDU);
						goto done;
					}
					if (read(decoder, *value))
						function_3ca784(decoder);
					else if (decoder->parent->error >= 0)
						function_3ca359(decoder, ASN1_ERR_CORRUPT);
				}
				else if (decoder->rules & RULES_TAGGED)
				{
					read_tagged read = (read_tagged)decoder->module->read[type];
					if (read == 0)
					{
						result = function_3ca359(decoder, ASN1_ERR_BADPDU);
						goto done;
					}
					if (read(decoder, 0, *value))
						function_3caa0b(decoder);
					else if (decoder->parent->error >= 0)
						function_3ca359(decoder, ASN1_ERR_CORRUPT);
				}
				else
				{
					result = function_3ca359(decoder, ASN1_ERR_RULE);
					goto done;
				}
				if (decoder->parent->error < 0)
				{
					s_decoder *child = decoder->child;
					while (child != 0)
					{
						s_decoder *next = child->child;
						child->parent = child;
						function_3ca02f(child);
						child = next;
					}
					decoder->child = 0;
				}
				result = decoder->parent->error;
			}
			else
			{
				result = ASN1_ERR_MEMORY;
				goto done;
			}
		}
		else
		{
			result = function_3ca359(decoder, ASN1_ERR_BADPDU);
			goto done;
		}
	}
	else
		result = ASN1_ERR_BADARGS;
done:
	if (result < 0 && value != 0)
	{
		function_3ca045(decoder, *value, type);
		*value = 0;
	}
	return result;
}

long __stdcall function_3cb298(s_decoder *decoder, dword tag, s_bits *value, long in_place)
{
	long constructed, open;
	dword length;
	s_bits part;
	if (function_3caacd(decoder, tag, &constructed) && function_3cab5f(decoder, &length, &open))
	{
		if (constructed)
		{
			s_decoder *inner;
			byte *end;
			value->length = 0;
			value->data = 0;
			if (!function_3caa5e(decoder, length, open, &inner, &end))
				return 0;
			while (function_3caeae(inner, end))
			{
				if (function_3cb298(inner, TAG_BIT_STRING, &part, in_place) && part.length != 0)
				{
					if (in_place)
					{
						*value = part;
						break;
					}
					value->data = (byte *)function_3caf58(inner, value->data, (value->length + part.length + 7) >> 3);
					if (value->data == 0)
						return 0;
					function_3ca13c(value->data, value->length, part.data, 0, part.length);
					value->length += part.length;
					if (value->length & 7)
						value->data[value->length >> 3] &= data_56cd24[value->length & 7];
				}
			}
			return function_3cae33(decoder, inner, end);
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
				value->data = (byte *)function_3caeed(decoder, (value->length + 7) >> 3);
				if (value->data == 0)
					return 0;
				memcpy(value->data, decoder->at, length);
				if (value->length & 7)
					value->data[length - 1] &= data_56cd24[value->length & 7];
				decoder->at += length;
				return 1;
			}
			value->data = 0;
			return 1;
		}
		function_3ca359(decoder, ASN1_ERR_CORRUPT);
	}
	return 0;
}

long __stdcall function_3cb47f(s_decoder *decoder, dword tag, s_bits *value)
{
	return function_3cb298(decoder, tag, value, 0);
}

long __stdcall function_3cb495(s_decoder *decoder, dword tag, s_bytes *value)
{
	long constructed, open;
	dword length;
	s_bytes part;
	if (function_3caacd(decoder, tag, &constructed) && function_3cab5f(decoder, &length, &open))
	{
		if (constructed)
		{
			s_decoder *inner;
			byte *end;
			value->length = 0;
			value->data = 0;
			if (!function_3caa5e(decoder, length, open, &inner, &end))
				return 0;
			while (function_3caeae(inner, end))
			{
				if (!function_3cb495(inner, TAG_OCTET_STRING, &part))
					return 0;
				if (part.length != 0)
				{
					value->data = (byte *)function_3caf58(inner, value->data, value->length + part.length + 1);
					if (value->data == 0)
						return 0;
					memcpy(value->data + value->length, part.data, part.length);
					value->length += part.length;
					value->data[value->length] = 0;
				}
			}
			return function_3cae33(decoder, inner, end);
		}
		value->length = length;
		if (length != 0)
		{
			value->data = (byte *)function_3caeed(decoder, length + 1);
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

long __stdcall function_3cb5c4(s_decoder *decoder, dword tag, long *value)
{
	dword length;
	if (function_3caacd(decoder, tag, 0) && function_3cab5f(decoder, &length, 0))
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
			function_3ca359(decoder, length < 1 ? ASN1_ERR_CORRUPT : ASN1_ERR_LARGE);
			return 0;
		}
		if (sign)
			*value |= data_56cd2c[length - 1];
		return 1;
	}
	return 0;
}

long __stdcall function_3cb698(s_decoder *decoder, dword tag, char **value)
{
	long constructed, open;
	dword length;
	char *part = 0;
	if (function_3caacd(decoder, tag, &constructed) && function_3cab5f(decoder, &length, &open))
	{
		if (constructed)
		{
			s_decoder *inner;
			byte *end;
			*value = 0;
			if (!function_3caa5e(decoder, length, open, &inner, &end))
				return 0;
			while (function_3caeae(inner, end))
			{
				if (!function_3cb698(inner, TAG_OCTET_STRING, &part))
					return 0;
				dword used = function_3ca325(*value);
				dword more = function_3ca325(part);
				if (more != 0)
				{
					*value = (char *)function_3caf58(inner, *value, used + more + 1);
					if (*value == 0)
						return 0;
					memcpy(*value + used, part, more + 1);
				}
			}
			return function_3cae33(decoder, inner, end);
		}
		*value = (char *)function_3caeed(decoder, length + 1);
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

long __stdcall function_3cb7ca(s_encoder *encoder)
{
	if (encoder->buffer != 0)
	{
		if (encoder->buffer == encoder->at)
		{
			*encoder->at = 0;
			encoder->at++;
		}
		encoder->length = encoder->at - encoder->buffer;
		return 1;
	}
	return function_3ca7de(encoder, 1);
}

long __stdcall function_3cb7fb(s_encoder *encoder, dword tag)
{
	dword kind = (tag >> 24) & 0xe0;
	dword number = tag & 0x1fffffff;
	dword bytes = function_3ca0bb(number, data_56cd3c, 5);
	if (function_3ca7de(encoder, bytes))
	{
		if (bytes == 1)
		{
			*encoder->at = (byte)kind | (byte)number;
			encoder->at++;
		}
		else
		{
			*encoder->at = (byte)(kind | TAG_BYTE_LONG);
			encoder->at++;
			switch (bytes)
			{
			case 6:
				*encoder->at = (byte)((number >> 28) | 0x80);
				encoder->at++;
			case 5:
				*encoder->at = (byte)((number >> 21) | 0x80);
				encoder->at++;
			case 4:
				*encoder->at = (byte)((number >> 14) | 0x80);
				encoder->at++;
			case 3:
				*encoder->at = (byte)((number >> 7) | 0x80);
				encoder->at++;
			case 2:
				*encoder->at = (byte)(number & 0x7f);
				encoder->at++;
			}
		}
		return 1;
	}
	return 0;
}

long __stdcall function_3cb8c6(s_encoder *encoder, dword length)
{
	dword bytes = function_3ca0bb(length, data_56cd50, 4);
	if (function_3ca7de(encoder, bytes + length))
	{
		function_3ca0df(encoder, length, bytes);
		return 1;
	}
	return 0;
}

long __stdcall function_3cb903(s_encoder *encoder, dword tag, byte value)
{
	if (function_3cb7fb(encoder, tag) && function_3cb8c6(encoder, 1))
	{
		*encoder->at = value ? 0xff : 0;
		encoder->at++;
		return 1;
	}
	return 0;
}

long __stdcall function_3cb944(s_encoder *encoder, dword tag, dword value)
{
	if (function_3cb7fb(encoder, tag))
	{
		dword bytes = function_3ca0bb(value, data_56cd60, 4);
		if (function_3cb8c6(encoder, bytes))
		{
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

long __stdcall function_3cb9cd(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth);

__forceinline long read_parts(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth)
{
	long constructed, open;
	dword length;
	if (!(function_3caacd(decoder, tag, &constructed) && function_3cab5f(decoder, &length, &open)))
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
		if (!function_3caa5e(decoder, length, open, &inner, &end))
			return 0;
		while (function_3caeae(inner, end))
		{
			s_bytes part;
			part.length = 0;
			part.data = 0;
			long result = function_3cb9cd(inner, TAG_OCTET_STRING, &part, in_place, depth);
			if (result == TOO_DEEP)
				return TOO_DEEP;
			if (result != 0 && part.length != 0)
			{
				if (in_place)
				{
					*value = part;
					break;
				}
				value->data = (byte *)function_3caf58(inner, value->data, value->length + part.length);
				if (value->data == 0)
					return 0;
				memcpy(value->data + value->length, part.data, part.length);
				value->length += part.length;
			}
		}
		return function_3cae33(decoder, inner, end);
	}
}

long __stdcall function_3cb9cd(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth)
{
	if (depth-- == 0)
	{
		function_3ca359(decoder, ASN1_ERR_CORRUPT);
		return TOO_DEEP;
	}
	return read_parts(decoder, tag, value, in_place, depth);
}

long __stdcall function_3cbb06(s_decoder *decoder, dword tag, s_bytes *value, long in_place)
{
	long result = function_3cb9cd(decoder, tag, value, in_place, PART_DEPTH);
	if (result == TOO_DEEP)
		result = 0;
	return result;
}

long __stdcall function_3cbb27(s_decoder *decoder, dword tag, s_bytes *value)
{
	return function_3cbb06(decoder, tag, value, 0);
}

long __stdcall function_3cbb3d(s_encoder *encoder, dword tag, dword *mark)
{
	if (function_3cb7fb(encoder, tag | TAG_CONSTRUCTED) && function_3ca7de(encoder, 1))
	{
		if (encoder->rules != RULES_CER)
		{
			*mark = encoder->at - encoder->buffer;
			encoder->at++;
		}
		else
		{
			*encoder->at = 0x80;
			encoder->at++;
			*mark = 0;
		}
		return 1;
	}
	return 0;
}

long __stdcall function_3cbb94(s_encoder *encoder, dword mark)
{
	if (encoder->rules != RULES_CER)
	{
		byte *start = encoder->buffer + mark;
		dword length = encoder->at - start - 1;
		dword bytes = function_3ca0bb(length, data_56cd50, 4);
		if (bytes == 1)
			*start = (byte)length;
		else
		{
			if (!function_3ca7de(encoder, bytes - 1))
				return 0;
			start = encoder->buffer + mark;
			memmove(start + bytes, start + 1, length);
			encoder->at = start;
			function_3ca0df(encoder, length, bytes);
			encoder->at += length;
		}
		return 1;
	}
	if (function_3ca7de(encoder, 2))
	{
		*encoder->at++ = 0;
		*encoder->at++ = 0;
		return 1;
	}
	return 0;
}

void *__stdcall function_3cbc2d(s_decoder *decoder, dword size)
{
	return function_3caeed(decoder, size);
}

long __stdcall function_3cbc32(s_encoder *encoder, const void *value, dword type, dword flags, byte *data, dword size)
{
	if (encoder != 0)
	{
		function_3ca33c(encoder, 0);
		if (flags & CODER_SET_BUFFER)
		{
			encoder->flags |= CODER_SET_BUFFER;
			encoder->buffer = data;
			encoder->at = data;
			encoder->size = size;
			encoder->length = 0;
			encoder->bit = 0;
		}
		else if ((encoder->flags | flags) & CODER_OWN_BUFFER)
		{
			encoder->flags &= ~CODER_SET_BUFFER;
			encoder->buffer = 0;
			encoder->at = 0;
			encoder->size = 0;
			encoder->length = 0;
			encoder->bit = 0;
		}
		else if ((flags & CODER_FROM_START) || !((encoder->flags | flags) & CODER_APPEND))
		{
			encoder->at = encoder->buffer;
			encoder->length = 0;
			encoder->bit = 0;
		}
		if (type < encoder->module->count)
		{
			if (encoder->rules & RULES_PACKED)
			{
				write_type write = (write_type)encoder->module->write[type];
				if (write == 0)
					goto bad_type;
				if (write(encoder, value))
					function_3caff1(encoder);
				else if (encoder->parent->error >= 0)
					function_3ca33c(encoder, ASN1_ERR_CORRUPT);
			}
			else if (encoder->rules & RULES_TAGGED)
			{
				write_tagged write = (write_tagged)encoder->module->write[type];
				if (write == 0)
					goto bad_type;
				if (write(encoder, 0, value))
					function_3cb7ca(encoder);
				else if (encoder->parent->error >= 0)
					function_3ca33c(encoder, ASN1_ERR_CORRUPT);
			}
			else
				return function_3ca33c(encoder, ASN1_ERR_RULE);
			if (encoder->parent->error < 0)
			{
				if ((encoder->flags | flags) & CODER_OWN_BUFFER)
				{
					encoder->buffer = 0;
					encoder->at = 0;
					encoder->bit = 0;
					encoder->length = 0;
					encoder->size = 0;
				}
				s_encoder *child = encoder->child;
				while (child != 0)
				{
					s_encoder *next = child->child;
					child->parent = child;
					function_3ca020(child);
					child = next;
				}
				encoder->child = 0;
			}
			return encoder->parent->error;
		}
bad_type:
		return function_3ca33c(encoder, ASN1_ERR_BADPDU);
	}
	return ASN1_ERR_BADARGS;
}

long __stdcall function_3cbd6c(s_decoder *decoder, dword tag, s_time *value)
{
	char *text = 0;
	if (function_3cb698(decoder, tag, &text))
	{
		if (function_3ca529(value, text))
			return 1;
		function_3ca359(decoder, ASN1_ERR_CORRUPT);
	}
	return 0;
}

long __stdcall function_3cbdae(s_encoder *encoder, dword tag, dword length, const void *data)
{
	if (function_3cb7fb(encoder, tag) && function_3cb8c6(encoder, length))
	{
		memcpy(encoder->at, data, length);
		encoder->at += length;
		return 1;
	}
	return 0;
}

long __stdcall function_3cbdf9(s_encoder *encoder, dword tag, dword length, const byte *data)
{
	if (length <= PART_SIZE)
	{
		if (function_3cb7fb(encoder, tag) && function_3cb8c6(encoder, length))
		{
			memcpy(encoder->at, data, length);
			encoder->at += length;
			return 1;
		}
	}
	else
	{
		dword mark;
		if (function_3cbb3d(encoder, tag, &mark))
		{
			while (length != 0)
			{
				dword part = length > PART_SIZE ? PART_SIZE : length;
				if (!function_3cb7fb(encoder, TAG_OCTET_STRING))
					return 0;
				if (!function_3cb8c6(encoder, part))
					return 0;
				memcpy(encoder->at, data, part);
				encoder->at += part;
				data += part;
				length -= part;
			}
			return function_3cbb94(encoder, mark);
		}
	}
	return 0;
}

long __stdcall function_3cbec4(s_encoder *encoder, dword tag, dword length, const void *data)
{
	dword bytes = (length + 7) >> 3;
	if (function_3cb7fb(encoder, tag) && function_3cb8c6(encoder, bytes + 1))
	{
		dword unused = 7 - ((length - 1) & 7);
		*encoder->at = (byte)unused;
		encoder->at++;
		memcpy(encoder->at, data, bytes);
		encoder->at += bytes;
		if (unused != 0)
			encoder->at[-1] &= data_56cd24[8 - unused];
		return 1;
	}
	return 0;
}

long __stdcall function_3cbf40(s_encoder *encoder, dword tag, const s_time *value)
{
	char text[32];
	text[0] = 0;
	function_3ca3b5(text, value);
	return function_3cbdf9(encoder, tag, function_3ca325(text), (const byte *)text);
}

long __stdcall function_3cbf70(s_encoder *encoder, dword tag, long value)
{
	if (function_3cb7fb(encoder, tag))
	{
		if (value >= -0x8000 && value < 0x8000)
		{
			if (value >= -0x80 && value < 0x80)
			{
				if (function_3cb8c6(encoder, 1))
				{
					*encoder->at = (byte)value;
					encoder->at++;
					return 1;
				}
			}
			else if (function_3cb8c6(encoder, 2))
			{
				*encoder->at++ = (byte)(value >> 8);
				*encoder->at++ = (byte)value;
				return 1;
			}
		}
		else if (value >= -0x800000 && value < 0x800000)
		{
			if (function_3cb8c6(encoder, 3))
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
		else if (function_3cb8c6(encoder, 4))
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
