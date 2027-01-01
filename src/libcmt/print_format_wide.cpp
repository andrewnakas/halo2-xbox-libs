// The interpreter of format strings behind _snwprintf and its relatives for wide characters. Begin with _woutput. It is _output of
// print_format.cpp once more and differs from it in few places. The words are explained in crt_format.h.
// @flags /O1
#include "crt_files.h"
#include "crt_format.h"
#include <limits.h>

#pragma intrinsic(strlen)

// Prints a character and adds 1 to *written, or sets *written to -1 on failure.
// @retail 0x32399e
static void print_wide_character(wchar_t c, FILE *stream, int *written)
{
	if ((stream->_flag & _IOSTRG) && stream->_base == 0)
	{
		++*written;                    // there is no buffer: only the length is wanted
		return;
	}
	if (_putwc_lk(c, stream) == WEOF)
		*written = -1;
	else
		++*written;
}

// Prints a character `count` times and counts it in *written. Stops at a failure, with -1 in *written.
// @retail 0x3239c3
static void print_wide_repeated(wchar_t c, int count, FILE *stream, int *written)
{
	while (count-- > 0)
	{
		print_wide_character(c, stream, written);
		if (*written == -1)
			break;
	}
}

// Prints `length` characters and counts them in *written. Stops at a failure, with -1 in *written.
// @retail 0x3239e8
static void print_wide_text(const wchar_t *text, int length, FILE *stream, int *written)
{
	if ((stream->_flag & _IOSTRG) && stream->_base == 0)
	{
		*written += length;
		return;
	}
	while (length-- > 0)
	{
		print_wide_character(*text++, stream, written);
		if (*written == -1)
			break;
	}
}

// Interprets a format string of wide characters and prints to a stream, which the caller has locked if others can use it too. Returns
// the number of characters, or -1 if printing fails. A failure can be forgotten, see _output. %c and %s stand for wide text here, %C
// and %S for bytes; in _output it is the other way round.
//
// The state says which part of the format string a character belongs to; it follows from the state before and from the class of the character
// (g_format_table). At the letter of the type (_at_type) everything is known: the inner `switch` makes a text of the argument, `text` with
// `length`, and what comes in front of it, `prefix`; all whole numbers meet at the label `integer`. Behind it the text is printed, with the
// prefix and what fills up the width. `is_wide` says whether the text is made of wide characters; that of a number is made of bytes, as in
// _output, and becomes wide only when it is printed. %B has no case in the switch. It reuses `text` and `length` with a fresh
// prefix and width. As `is_wide` is 0 then, a wide text would be read as bytes.
// @retail 0x323a25
extern "C" int __cdecl _woutput(FILE *stream, const wchar_t *format, va_list arguments)
{
	int digit_offset;              // from the character after '9' to 'a' or 'A', the digit for ten
	wchar_t c;
	int flags;
	format_state state;
	int character_class;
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
	union { char bytes[k_format_buffer]; wchar_t wide[k_format_buffer]; } buffer;
	char *allocated;               // for floating point numbers that are longer
	int padding;
	wchar_t character;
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
			is_wide = 1;           // without effect: the next conversion sets it again
			print_wide_character(c, stream, &written);
			break;

		case _after_percent:       // Reset the field settings. text and length survive until a conversion replaces them.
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

		case _at_type:             // The type selects the argument. With no matching case, the old text is read as bytes.
			switch (c)
			{
			case 'C':              // %C is %c for a byte, %S is %s for a string of bytes
				if (!(flags & k_text_sizes))
					flags |= _format_short;
				// falls through to the next case
			case 'c':
				is_wide = 1;
				character = (wchar_t)va_arg(arguments, int);
				if (flags & _format_short)
				{
					char bytes[2];
					bytes[0] = (char)(character & 0xff);
					bytes[1] = 0;
					if (mbtowc(buffer.wide, bytes, g_longest_character) < 0)          // never with this mbtowc
						no_output = 1;
				}
				else
					buffer.wide[0] = character;
				text.wide = buffer.wide;
				length = 1;
				break;

			case 'Z':              // s_counted_string. Text in bytes ends at a 0 inside of it, because mbtowc does; wide text goes on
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
					flags |= _format_short;
				// falls through to the next case
			case 's':
			{
				// Count characters up to the precision or the end. A pair of bytes can count as one.
				int left = precision == k_no_precision ? INT_MAX : precision;
				text.bytes = va_arg(arguments, char *);
				if (flags & _format_short)
				{
					if (text.bytes == 0)
						text.bytes = "(null)";
					char *end = text.bytes;
					for (length = 0; length < left && *end; length++)
					{
						if (IS_LEAD_BYTE(*end))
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
				text.bytes = buffer.bytes;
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
				g_float_functions.format(&floating, text.bytes, (char)c, precision, upper_case);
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
					prefix[1] = (wchar_t)('x' - 'a' + '9' + 1 + digit_offset);     // 'x' or 'X'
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
				text.bytes = &buffer.bytes[k_format_buffer - 1];
				while (precision-- > 0 || number != 0)        // the digits, from the last one to the first
				{
					digit = (int)(number % radix) + '0';
					number /= radix;
					if (digit > '9')
						digit += digit_offset;
					*text.bytes-- = (char)digit;
				}
				length = &buffer.bytes[k_format_buffer - 1] - text.bytes;
				text.bytes++;
				if ((flags & _format_octal_zero) && (*text.bytes != '0' || length == 0))
				{
					*--text.bytes = '0';
					length++;
				}
				break;
			}
			}

			// %n skips this step after saving the count.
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
				padding = width - length - prefix_length;     // Spaces precede the prefix or follow the text. Zeros follow the prefix.
				if (!(flags & (_format_left | _format_zeros)))
					print_wide_repeated(' ', padding, stream, &written);
				print_wide_text(prefix, prefix_length, stream, &written);
				if ((flags & _format_zeros) && !(flags & _format_left))
					print_wide_repeated('0', padding, stream, &written);
				if (!is_wide && length > 0)     // Convert byte text one character at a time. Wide text goes straight to the stream.
				{
					char *p = text.bytes;
					int left = length;
					while (left-- > 0)
					{
						int size = mbtowc(&character, p, g_longest_character);
						if (size <= 0)
							break;
						print_wide_character(character, stream, &written);
						p += size;
					}
				}
				else
					print_wide_text(text.wide, length, stream, &written);
				if (flags & _format_left)
					print_wide_repeated(' ', padding, stream, &written);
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
