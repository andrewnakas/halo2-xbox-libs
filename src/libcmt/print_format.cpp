// The interpreter of format strings behind printf and its relatives for bytes. Begin with _output. Its sister for wide characters is in
// print_format_wide.cpp. The words are explained in crt_format.h.
// @flags /O1
#include "crt_files.h"
#include "crt_format.h"
#include <limits.h>

#pragma intrinsic(strlen)

// Prints a character and adds 1 to *written, or sets *written to -1 on failure.
// @retail 0x3230ca
static void print_character(char c, FILE *stream, int *written)
{
	if ((stream->_flag & _IOSTRG) && stream->_base == 0)
	{
		++*written;                    // there is no buffer: only the length is wanted
		return;
	}
	if (putc(c, stream) == EOF)
		*written = -1;
	else
		++*written;
}

// Prints a character `count` times and counts it in *written. Stops at a failure, with -1 in *written.
// @retail 0x3230fd
static void print_repeated(char c, int count, FILE *stream, int *written)
{
	while (count-- > 0)
	{
		print_character(c, stream, written);
		if (*written == -1)
			break;
	}
}

// Prints `length` characters and counts them in *written. Stops at a failure, with -1 in *written.
// @retail 0x323121
static void print_text(const char *text, int length, FILE *stream, int *written)
{
	if ((stream->_flag & _IOSTRG) && stream->_base == 0)
	{
		*written += length;
		return;
	}
	while (length-- > 0)
	{
		print_character(*text++, stream, written);
		if (*written == -1)
			break;
	}
}

// Interprets a format string and prints to a stream, which the caller has locked if others can use it too. Returns the number of
// characters, or -1 if printing fails. As in the original a failure is forgotten if a later piece of the same conversion gets
// through, such as the text after the sign: the count then goes on from 0, and only the stream still tells of it (_IOERR).
// _woutput does the same. A wide character that has no byte in the locale is no failure: %C leaves it out, and a wide string ends
// there.
//
// The state says which part of the format string a character belongs to; it follows from the state before and from the class of the
// character (g_format_table). At the letter of the type (_at_type) everything is known: the inner `switch` makes a text of the argument,
// `text` with `length`, and what comes in front of it, `prefix`; all whole numbers meet at the label `integer`. Behind it the text is
// printed, with the prefix and what fills up the width.
// %B has no case in the switch. It reuses `text` and `length` with a fresh prefix and width.
// @retail 0x323158
extern "C" int __cdecl _output(FILE *stream, const char *format, va_list arguments)
{
	int digit_offset;              // from the character after '9' to 'a' or 'A', the digit for ten
	char c;
	int flags;
	format_state state;
	int character_class;
	int radix;
	int written;
	int width;
	int precision;
	char prefix[2];
	int prefix_length;
	int upper_case;
	int no_output;
	union { char *bytes; wchar_t *wide; } text;
	int length;
	int is_wide;
	char buffer[k_format_buffer];
	char *allocated;               // for floating point numbers that are longer
	int padding;
	s_double_bits floating;

	length = 0;
	written = 0;
	allocated = 0;
	state = _in_text;
	// Read through the format until it ends or a write leaves the count negative.
	while ((c = *format++) != 0 && written >= 0)
	{
		// every character belongs to one part of a conversion, or to the text between two of them
		character_class = FORMAT_CLASS(c);
		state = NEXT_STATE(character_class, state);
		switch (state)
		{
		case _in_text:             // is printed as it is
plain:              // An unrecognized I modifier prints as plain text.
			is_wide = 0;           // without effect: the next conversion sets it again
			if (IS_LEAD_BYTE(c))       // the second byte of a character could be a %
			{
				print_character(c, stream, &written);
				c = *format++;
			}
			print_character(c, stream, &written);
			break;

		case _after_percent:       // a new conversion
			prefix_length = width = no_output = upper_case = 0;
			flags = 0;
			precision = k_no_precision;
			is_wide = 0;
			break;

		case _in_flags:
			switch (c)
			{
			case '-': flags |= _format_left; break;
			case '+': flags |= _format_sign; break;
			case ' ': flags |= _format_space; break;
			case '#': flags |= _format_alternate; break;
			case '0': flags |= _format_zeros; break;
			}
			break;

		// A negative width from an argument moves the padding to the right.
		case _in_width:
			if (c == '*')          // the width is an argument
			{
				width = va_arg(arguments, int);
				if (width < 0)
				{
					flags |= _format_left;
					width = -width;
				}
			}
			else
				width = width * 10 + (c - '0');
			break;

		// A dot alone gives zero precision. A negative argument cancels the precision.
		case _after_dot:
			precision = 0;
			break;

		case _in_precision:
			if (c == '*')
			{
				precision = va_arg(arguments, int);
				if (precision < 0)
					precision = k_no_precision;
			}
			else
				precision = precision * 10 + (c - '0');
			break;

		// The size letter tells how to read the argument when its type arrives.
		case _in_size:
			switch (c)
			{
			case 'l':
				flags |= _format_long;
				break;
			case 'I':
				if (*format == '6' && *(format + 1) == '4')
				{
					format += 2;
					flags |= _format_64;
				}
				else if (*format == '3' && *(format + 1) == '2')
				{
					format += 2;
					flags &= ~_format_64;
				}
				else if (*format == 'd' || *format == 'i' || *format == 'o' || *format == 'u' || *format == 'x' || *format == 'X')
				{                          // as large as a pointer: 32 bits
				}
				else
				{
					state = _in_text;
					goto plain;
				}
				break;
			case 'h':
				flags |= _format_short;
				break;
			case 'w':
				flags |= _format_wide;
				break;
			}
			break;

		case _at_type:             // makes the text of the argument, and prints it
			switch (c)
			{
			case 'C':              // %C is %c for a wide character, %S is %s for a wide string
				if (!(flags & k_text_sizes))
					flags |= _format_wide;
				// falls through to the next case
			case 'c':
				if (flags & (_format_long | _format_wide))
				{
					short wide = (short)va_arg(arguments, int);
					length = wctomb(buffer, wide);
					if (length < 0)
						no_output = 1;
				}
				else
				{
					buffer[0] = (char)va_arg(arguments, int);
					length = 1;
				}
				text.bytes = buffer;
				break;

			case 'Z':              // s_counted_string
			{
				s_counted_string *string = va_arg(arguments, s_counted_string *);
				if (string == 0 || string->text == 0)
				{
					text.bytes = "(null)";
					length = strlen(text.bytes);
				}
				else if (flags & _format_wide)
				{
					text.wide = (wchar_t *)string->text;
					length = string->length / (int)sizeof(wchar_t);
					is_wide = 1;
				}
				else
				{
					is_wide = 0;   // it is 0 already
					text.bytes = string->text;
					length = string->length;
				}
				break;
			}

			case 'S':
				if (!(flags & k_text_sizes))
					flags |= _format_wide;
				// falls through to the next case
			case 's':
			{
				// Measure the string up to its end or the precision, before adding padding.
				int left = precision == k_no_precision ? INT_MAX : precision;
				text.bytes = va_arg(arguments, char *);
				if (flags & (_format_long | _format_wide))
				{
					if (text.wide == 0)
						text.wide = L"(null)";
					is_wide = 1;
					wchar_t *end = text.wide;
					while (left-- && *end)
						end++;
					length = end - text.wide;
				}
				else
				{
					if (text.bytes == 0)
						text.bytes = "(null)";
					char *end = text.bytes;
					while (left-- && *end)
						end++;
					length = end - text.bytes;
				}
				break;
			}

			case 'n':              // stores how many characters there are so far
			{
				void *target = va_arg(arguments, void *);
				if (flags & _format_short)
					*(short *)target = (short)written;
				else
					*(int *)target = written;
				no_output = 1;
				break;
			}

			// floating point numbers: `format` writes the text into `buffer`, or into `allocated` if there are many decimals. A minus
			// is taken off again, so that zeros can be after it
			case 'E':
			case 'G':
				upper_case = 1;
				c += 'a' - 'A';
				// falls through to the next case
			case 'e':
			case 'f':
			case 'g':
			{
				flags |= _format_signed;
				text.bytes = buffer;
				if (precision < 0)
					precision = k_usual_precision;
				else if (precision == 0 && c == 'g')
					precision = 1;
				else
				{
					if (precision > k_format_buffer)
						precision = k_format_buffer;
					if (precision > k_format_buffer - k_float_length)
					{
						allocated = (char *)malloc(k_float_length + precision);
						if (allocated != 0)
							text.bytes = allocated;
						else                          // no memory: as many decimals as the buffer has room for
							precision = k_format_buffer - k_float_length;
					}
				}
				floating = va_arg(arguments, s_double_bits);
				g_float_functions.format(&floating, text.bytes, c, precision, upper_case);
				if ((flags & _format_alternate) && precision == 0)
					g_float_functions.add_decimal_point(text.bytes);
				if (c == 'g' && !(flags & _format_alternate))
					g_float_functions.drop_zeros(text.bytes);
				if (*text.bytes == '-')
				{
					flags |= _format_negative;
					text.bytes++;
				}
				length = strlen(text.bytes);
				break;
			}

			// whole numbers: here the radix and the prefix, after `integer` the value and its digits
			case 'd':
			case 'i':
				flags |= _format_signed;
				radix = 10;
				goto integer;
			case 'u':
				radix = 10;
				goto integer;
			case 'p':
				precision = k_pointer_digits;
				// falls through to the next case
			case 'X':
				digit_offset = 'A' - '9' - 1;
				goto hexadecimal;
			case 'x':
				digit_offset = 'a' - '9' - 1;
hexadecimal:        // Pointers and both hex letters share the prefix rule.
				radix = 16;
				if (flags & _format_alternate)
				{
					prefix[0] = '0';
					prefix[1] = (char)('x' - 'a' + '9' + 1 + digit_offset);     // 'x' or 'X'
					prefix_length = 2;
				}
				goto integer;
			case 'o':
				radix = 8;
				if (flags & _format_alternate)
					flags |= _format_octal_zero;
integer:            // All integer bases share the conversion from magnitude to digits.
			{
				unsigned __int64 number;
				int digit;
				__int64 value;
				// the value, in 64 bits whatever its size was
				if (flags & _format_64)
					value = va_arg(arguments, __int64);
				else if (flags & _format_short)
				{
					if (flags & _format_signed)
						value = (short)va_arg(arguments, int);
					else
						value = (unsigned short)va_arg(arguments, int);
				}
				else
				{
					if (flags & _format_signed)
						value = va_arg(arguments, int);
					else
						value = (unsigned int)va_arg(arguments, int);
				}
				if ((flags & _format_signed) && value < 0)
				{
					number = -value;
					flags |= _format_negative;
				}
				else
					number = value;
				if (!(flags & _format_64))
					number &= 0xffffffff;
				if (precision < 0)
					precision = 1;
				else
				{
					flags &= ~_format_zeros;                  // with a precision the '0' has no meaning
					if (precision > k_format_buffer)
						precision = k_format_buffer;
				}
				if (number == 0)
					prefix_length = 0;
				text.bytes = &buffer[k_format_buffer - 1];
				while (precision-- > 0 || number != 0)        // the digits, from the last one to the first
				{
					digit = (int)(number % radix) + '0';
					number /= radix;
					if (digit > '9')
						digit += digit_offset;
					*text.bytes-- = (char)digit;
				}
				length = &buffer[k_format_buffer - 1] - text.bytes;
				text.bytes++;
				if ((flags & _format_octal_zero) && (*text.bytes != '0' || length == 0))
				{
					*--text.bytes = '0';
					length++;
				}
				break;
			}
			}

			// prints the text: in front of it the sign or 0x, and spaces or zeros up to `width` on one of its sides
			if (!no_output)
			{
				if (flags & _format_signed)
				{
					if (flags & _format_negative)
					{
						prefix[0] = '-';
						prefix_length = 1;
					}
					else if (flags & _format_sign)
					{
						prefix[0] = '+';
						prefix_length = 1;
					}
					else if (flags & _format_space)
					{
						prefix[0] = ' ';
						prefix_length = 1;
					}
				}
				// Spaces can go on either side. Padding zeros go between the prefix and the digits.
				padding = width - length - prefix_length;
				if (!(flags & (_format_left | _format_zeros)))
					print_repeated(' ', padding, stream, &written);
				print_text(prefix, prefix_length, stream, &written);
				if ((flags & _format_zeros) && !(flags & _format_left))
					print_repeated('0', padding, stream, &written);
				if (is_wide && length > 0)
				{
					wchar_t *p = text.wide;
					int left = length;
					char bytes[MB_LEN_MAX + 1];       // the longest character, and room for a 0 that wctomb does not write
					// Convert one wide character at a time and stop at the first that has no byte representation.
					while (left--)
					{
						int size = wctomb(bytes, *p++);
						if (size <= 0)
							break;
						print_text(bytes, size, stream, &written);
					}
				}
				else
					print_text(text.bytes, length, stream, &written);
				if (flags & _format_left)
					print_repeated(' ', padding, stream, &written);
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
