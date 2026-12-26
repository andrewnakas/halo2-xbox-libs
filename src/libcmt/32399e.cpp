// C runtime: the interpreter of format strings behind wprintf, for streams of wide characters.
// @flags /O1
#include "crt_lib.h"
#include <limits.h>

#pragma intrinsic(strlen)

extern "C" wchar_t __cdecl _putwc_lk(wchar_t, FILE *);

static void function_32399e(wchar_t c, FILE *stream, int *written)
{
	if ((stream->_flag & _IOSTRG) && stream->_base == 0)
	{
		++*written;                    // only the length is wanted
		return;
	}
	if (_putwc_lk(c, stream) == WEOF)
		*written = -1;
	else
		++*written;
}

static void function_3239c3(wchar_t c, int count, FILE *stream, int *written)
{
	while (count-- > 0)
	{
		function_32399e(c, stream, written);
		if (*written == -1)
			break;
	}
}

static void function_3239e8(const wchar_t *text, int length, FILE *stream, int *written)
{
	if ((stream->_flag & _IOSTRG) && stream->_base == 0)
	{
		*written += length;
		return;
	}
	while (length-- > 0)
	{
		function_32399e(*text++, stream, written);
		if (*written == -1)
			break;
	}
}

extern "C" int __cdecl _woutput(FILE *stream, const wchar_t *format, va_list arguments)
{
	int digit_offset;              // from '9' + 1 to the digit for ten
	wchar_t c;
	int flags;
	format_state state;
	int kind;
	int radix;
	int written;
	int width;
	int precision;
	wchar_t prefix[2];
	int prefix_length;
	int upper_case;
	int no_output;
	union { char *bytes; wchar_t *wide; } text;
	int length;
	int is_wide;
	union { char bytes[FORMAT_BUFFER]; wchar_t wide[FORMAT_BUFFER]; } buffer;
	char *allocated;               // for floating point numbers that are longer
	int padding;
	wchar_t character;
	s_double_bits floating;

	length = 0;
	written = 0;
	allocated = 0;
	state = IN_TEXT;
	while ((c = *format++) != 0 && written >= 0)
	{
		kind = FORMAT_CLASS(c);
		state = NEXT_STATE(kind, state);
		switch (state)
		{
		case IN_TEXT:
plain:
			is_wide = 1;
			function_32399e(c, stream, &written);
			break;

		case AFTER_PERCENT:
			prefix_length = width = no_output = upper_case = 0;
			flags = 0;
			precision = -1;
			is_wide = 0;
			break;

		case IN_FLAGS:
			switch (c)
			{
			case '-': flags |= FORMAT_LEFT; break;
			case '+': flags |= FORMAT_SIGN; break;
			case ' ': flags |= FORMAT_SPACE; break;
			case '#': flags |= FORMAT_ALTERNATE; break;
			case '0': flags |= FORMAT_ZEROS; break;
			}
			break;

		case IN_WIDTH:
			if (c == '*')
			{
				width = va_arg(arguments, int);
				if (width < 0)
				{
					flags |= FORMAT_LEFT;
					width = -width;
				}
			}
			else
				width = width * 10 + (c - '0');
			break;

		case AFTER_DOT:
			precision = 0;
			break;

		case IN_PRECISION:
			if (c == '*')
			{
				precision = va_arg(arguments, int);
				if (precision < 0)
					precision = -1;
			}
			else
				precision = precision * 10 + (c - '0');
			break;

		case IN_SIZE:
			switch (c)
			{
			case 'l':
				flags |= FORMAT_LONG;
				break;
			case 'I':
				if (*format == '6' && *(format + 1) == '4')
				{
					format += 2;
					flags |= FORMAT_64;
				}
				else if (*format == '3' && *(format + 1) == '2')
				{
					format += 2;
					flags &= ~FORMAT_64;
				}
				else if (*format == 'd' || *format == 'i' || *format == 'o' || *format == 'u' || *format == 'x' || *format == 'X')
				{
				}
				else
				{
					state = IN_TEXT;
					goto plain;
				}
				break;
			case 'h':
				flags |= FORMAT_SHORT;
				break;
			case 'w':
				flags |= FORMAT_WIDE;
				break;
			}
			break;

		case AT_TYPE:
			switch (c)
			{
			case 'C':
				if (!(flags & (FORMAT_SHORT | FORMAT_LONG | FORMAT_WIDE)))
					flags |= FORMAT_SHORT;
			case 'c':
				is_wide = 1;
				character = va_arg(arguments, wchar_t);
				if (flags & FORMAT_SHORT)
				{
					char bytes[2];
					bytes[0] = (char)(character & 0xff);
					bytes[1] = 0;
					if (mbtowc(buffer.wide, bytes, data_462388) < 0)
						no_output = 1;
				}
				else
					buffer.wide[0] = character;
				text.wide = buffer.wide;
				length = 1;
				break;

			case 'Z':
			{
				s_counted_string *string = va_arg(arguments, s_counted_string *);
				if (string == 0 || string->text == 0)
				{
					text.bytes = "(null)";
					length = strlen(text.bytes);
				}
				else if (flags & FORMAT_WIDE)
				{
					text.wide = (wchar_t *)string->text;
					length = string->length / (int)sizeof(wchar_t);
					is_wide = 1;
				}
				else
				{
					is_wide = 0;
					text.bytes = string->text;
					length = string->length;
				}
				break;
			}

			case 'S':
				if (!(flags & (FORMAT_SHORT | FORMAT_LONG | FORMAT_WIDE)))
					flags |= FORMAT_SHORT;
			case 's':
			{
				int left = precision == -1 ? INT_MAX : precision;
				text.bytes = va_arg(arguments, char *);
				if (flags & FORMAT_SHORT)
				{
					if (text.bytes == 0)
						text.bytes = "(null)";
					char *end = text.bytes;
					for (length = 0; length < left && *end; length++)
					{
						if (data_462380[(unsigned char)*end] & 0x8000)
							end++;
						end++;
					}
				}
				else
				{
					if (text.wide == 0)
						text.wide = L"(null)";
					is_wide = 1;
					wchar_t *end = text.wide;
					while (left-- && *end)
						end++;
					length = end - text.wide;
				}
				break;
			}

			case 'n':
			{
				void *target = va_arg(arguments, void *);
				if (flags & FORMAT_SHORT)
					*(short *)target = (short)written;
				else
					*(int *)target = written;
				no_output = 1;
				break;
			}

			case 'E':
			case 'G':
				upper_case = 1;
				c += 'a' - 'A';
			case 'e':
			case 'f':
			case 'g':
			{
				flags |= FORMAT_SIGNED;
				text.bytes = buffer.bytes;
				if (precision < 0)
					precision = 6;
				else if (precision == 0 && c == 'g')
					precision = 1;
				else
				{
					if (precision > FORMAT_BUFFER)
						precision = FORMAT_BUFFER;
					if (precision > FORMAT_BUFFER - FLOAT_LENGTH)
					{
						allocated = (char *)malloc(FLOAT_LENGTH + precision);
						if (allocated != 0)
							text.bytes = allocated;
						else
							precision = FORMAT_BUFFER - FLOAT_LENGTH;
					}
				}
				floating = va_arg(arguments, s_double_bits);
				data_462720(&floating, text.bytes, (char)c, precision, upper_case);
				if ((flags & FORMAT_ALTERNATE) && precision == 0)
					data_46272c(text.bytes);
				if (c == 'g' && !(flags & FORMAT_ALTERNATE))
					data_462724(text.bytes);
				if (*text.bytes == '-')
				{
					flags |= FORMAT_NEGATIVE;
					text.bytes++;
				}
				length = strlen(text.bytes);
				break;
			}

			case 'd':
			case 'i':
				flags |= FORMAT_SIGNED;
				radix = 10;
				goto integer;
			case 'u':
				radix = 10;
				goto integer;
			case 'p':
				precision = 8;
			case 'X':
				digit_offset = 'A' - '9' - 1;
				goto hexadecimal;
			case 'x':
				digit_offset = 'a' - '9' - 1;
hexadecimal:
				radix = 16;
				if (flags & FORMAT_ALTERNATE)
				{
					prefix[0] = '0';
					prefix[1] = (wchar_t)('x' - 'a' + '9' + 1 + digit_offset);
					prefix_length = 2;
				}
				goto integer;
			case 'o':
				radix = 8;
				if (flags & FORMAT_ALTERNATE)
					flags |= FORMAT_OCTAL_ZERO;
integer:
			{
				unsigned __int64 number;
				int digit;
				__int64 value;
				if (flags & FORMAT_64)
					value = va_arg(arguments, __int64);
				else if (flags & FORMAT_SHORT)
				{
					if (flags & FORMAT_SIGNED)
						value = (short)va_arg(arguments, int);
					else
						value = (unsigned short)va_arg(arguments, int);
				}
				else
				{
					if (flags & FORMAT_SIGNED)
						value = va_arg(arguments, int);
					else
						value = (unsigned int)va_arg(arguments, int);
				}
				if ((flags & FORMAT_SIGNED) && value < 0)
				{
					number = -value;
					flags |= FORMAT_NEGATIVE;
				}
				else
					number = value;
				if (!(flags & FORMAT_64))
					number &= 0xffffffff;
				if (precision < 0)
					precision = 1;
				else
				{
					flags &= ~FORMAT_ZEROS;
					if (precision > FORMAT_BUFFER)
						precision = FORMAT_BUFFER;
				}
				if (number == 0)
					prefix_length = 0;
				text.bytes = &buffer.bytes[FORMAT_BUFFER - 1];
				while (precision-- > 0 || number != 0)
				{
					digit = (int)(number % radix) + '0';
					number /= radix;
					if (digit > '9')
						digit += digit_offset;
					*text.bytes-- = (char)digit;
				}
				length = &buffer.bytes[FORMAT_BUFFER - 1] - text.bytes;
				text.bytes++;
				if ((flags & FORMAT_OCTAL_ZERO) && (*text.bytes != '0' || length == 0))
				{
					*--text.bytes = '0';
					length++;
				}
				break;
			}
			}

			if (!no_output)
			{
				if (flags & FORMAT_SIGNED)
				{
					if (flags & FORMAT_NEGATIVE)
					{
						prefix[0] = '-';
						prefix_length = 1;
					}
					else if (flags & FORMAT_SIGN)
					{
						prefix[0] = '+';
						prefix_length = 1;
					}
					else if (flags & FORMAT_SPACE)
					{
						prefix[0] = ' ';
						prefix_length = 1;
					}
				}
				padding = width - length - prefix_length;
				if (!(flags & (FORMAT_LEFT | FORMAT_ZEROS)))
					function_3239c3(' ', padding, stream, &written);
				function_3239e8(prefix, prefix_length, stream, &written);
				if ((flags & FORMAT_ZEROS) && !(flags & FORMAT_LEFT))
					function_3239c3('0', padding, stream, &written);
				if (!is_wide && length > 0)
				{
					char *p = text.bytes;
					int left = length;
					while (left-- > 0)
					{
						int size = mbtowc(&character, p, data_462388);
						if (size <= 0)
							break;
						function_32399e(character, stream, &written);
						p += size;
					}
				}
				else
					function_3239e8(text.wide, length, stream, &written);
				if (flags & FORMAT_LEFT)
					function_3239c3(' ', padding, stream, &written);
			}
			if (allocated)
			{
				free(allocated);
				allocated = 0;
			}
			break;
		}
	}
	return written;
}
