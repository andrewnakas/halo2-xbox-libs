// The interpreter of format strings behind fscanf. Begin with _input, at the end. The words are explained in crt_format.h.
// @flags /O1
#include "crt_files.h"
#include "crt_format.h"
#include <excpt.h>
// @symbol __alloca_probe 0x320560
#undef isspace                    // a macro of ctype.h; the function is called here

#pragma intrinsic(memset)

extern "C" int __cdecl isspace(int);    // character_classes.cpp

// Returns a character whose distance from '0' is the value of the hexadecimal digit `c`. '0'..'9' come back as they are; for A..F and
// a..f it is one of the six characters that follow '9'.
// @retail 0x32528c
static int hex_digit(int c)
{
	return IS_CLASS(c, _DIGIT) ? c : (c & ~('a' - 'A')) - ('A' - '9' - 1);
}

// Reads the next character of the input. Returns it, or EOF at the end.
// @retail 0x3252be
static int next_character(FILE *stream)
{
	return getc(stream);
}

// Puts a character back into the input. With EOF nothing happens.
static void put_back(int c, FILE *stream)
{
	if (c != EOF)
		_ungetc_lk(c, stream);
}

// Reads up to the next character that is not white space. Returns that character, or EOF at the end. Adds 1 to *position for each read,
// also for the last one, whatever it gives.
static int skip_space(int *position, FILE *stream)
{
	int c;
	do
	{
		++*position;
		c = next_character(stream);
	} while (isspace(c));
	return c;
}

// Do the same as next_character and put_back, and count the characters in `position`, even an EOF.
#define NEXT() (++position, next_character(stream))
#define PUT_BACK(c) (--position, put_back(c, stream))

// Takes the sign of a whole number off the input, if `c` is one, and reads the next character into `c`; or sets `done` if the width is
// used up.
__forceinline void read_sign(int &c, char &negative, char &done, int width_given, int &width, int &position, FILE *stream)
{
	if (c == '-')
		negative = 1;
	else if (c != '+')
		return;
	if (!--width && width_given)
		done = 1;
	else
		c = NEXT();
}

// Reads a whole number into `value`: with hexadecimal digits for the types x and p, octal ones for o, else decimal ones. Its first character
// is in `c` already. It ends in front of the first character that is no such digit, which is put back, or when the width is used up. Adds
// 1 to `digits_seen` for each digit.
template <class number> __forceinline void read_digits(number &value, int &c, int type, char &done, int &digits_seen, int width_given,
	int &width, int &position, FILE *stream)
{
	while (!done)
	{
		if (type == 'x' || type == 'p')
		{
			if (IS_CLASS(c, _HEX))
			{
				value <<= 4;
				c = hex_digit(c);
			}
			else
				done++;
		}
		else if (IS_CLASS(c, _DIGIT))
		{
			if (type == 'o')
			{
				if (c < '8')
					value <<= 3;
				else
					done++;
			}
			else
				value *= 10;
		}
		else
			done++;
		if (!done)
		{
			digits_seen++;
			value += c - '0';
			if (width_given && !--width)
				done = 1;
			else
				c = NEXT();
		}
		else
			PUT_BACK(c);
	}
}

// Copies the digits of a floating point number to the end of `text`, up to `width` of them. `c` is the first character that may be one, and
// then the one after them.
__forceinline void copy_digits(int &c, char *&text, int &digits_seen, int &width, int &position, FILE *stream)
{
	while (IS_CLASS(c, _DIGIT) && width--)
	{
		digits_seen++;
		*text++ = (char)c;
		c = NEXT();
	}
}

// Collects the text of a floating point number at `text`, which moves along. The field width includes the sign. After the sign
// the width is capped at k_float_length. An exponent's minus sign is copied before the width test. `c` is the first
// character, and then the one after the number. `digits_seen` counts the digits.
__forceinline void collect_float(int &c, char *&text, int &digits_seen, int width_given, int &width, int &position, FILE *stream)
{
	// sign, digits, point, digits
	if (c == '-')
		*text++ = '-';
	if (c == '-' || c == '+')
	{
		width--;
		c = NEXT();
	}
	if (!width_given || width > k_float_length)
		width = k_float_length;
	copy_digits(c, text, digits_seen, width, position, stream);
	if (g_decimal_point == (char)c && width--)
	{
		c = NEXT();
		*text++ = g_decimal_point;
		copy_digits(c, text, digits_seen, width, position, stream);
	}
	// the exponent, only after a digit
	if (digits_seen && (c == 'e' || c == 'E') && width--)
	{
		*text++ = 'e';
		c = NEXT();
		if (c == '-')
		{
			*text++ = '-';
			goto after_sign_e;
		}
		if (c == '+')
		{
after_sign_e:
			if (!width--)          // no room for the sign itself
				width++;
			else
				c = NEXT();
		}
		copy_digits(c, text, digits_seen, width, position, stream);
	}
}

// Reads what stands between % and the letter of a conversion: the width, the sizes, and * (`suppressed`). `format` points to the letter
// then, `type` is that letter, and `done` is not 0.
__forceinline void read_modifiers(const unsigned char *&format, int &type, int &width_given, int &width, char &size, char &wide,
	char &suppressed, int &is_64, unsigned __int64 &number_64, char &done)
{
	while (!done)
	{
		type = *++format;
		if (IS_CLASS((unsigned char)type, _DIGIT))
		{
			width_given++;
			width = width * 10 + (type - '0');
		}
		else
		{
			switch (type)
			{
			case 'F':          // far and near pointers: no meaning here
			case 'N':
				break;
			case 'h':
				size--;
				wide--;
				break;
			case 'I':
				if (format[1] == '6' && format[2] == '4')
				{
					format += 2;
					is_64++;
					number_64 = 0;
					break;
				}
				if (format[1] == '3' && format[2] == '2')
				{
					format += 2;
					break;
				}
				if (format[1] == 'd' || format[1] == 'i' || format[1] == 'o' || format[1] == 'x' || format[1] == 'X')
					break;
				goto unknown;
			case 'L':
				size++;
				break;
			case 'l':
				size++;
				// falls through to the next case
			case 'w':
				wide++;
				break;
			case '*':
				suppressed++;
				break;
			default:
unknown:
				done++;
				break;
			}
		}
	}
}

// Reads what is in front of the digits for the types x and i: 0x, or a 0, after which %i takes octal digits. `c` is the first character, and
// then the one with which the digits begin; `type` becomes x or o if the text says so.
__forceinline void read_prefix(int &c, int &type, char &done, int &digits_seen, int width_given, int &width, int &position, FILE *stream)
{
	if (c == '0')
	{
		c = NEXT();
		if ((char)c == 'x' || (char)c == 'X')
		{
			c = NEXT();
			if (width_given)
			{
				width -= 2;
				if (width < 1)
					done++;
			}
			type = 'x';
		}
		else
		{
			digits_seen = 1;
			if (type != 'x')
			{
				if (width_given && !--width)
					done++;        // as in the original the character after the 0 is lost here: %1i takes two characters
				type = 'o';
			}
			else
			{
				PUT_BACK(c);
				c = '0';
			}
		}
	}
}

// Stores a whole number at `target` in the size that the conversion asks for (`size` as in _input).
__forceinline void store_value(void *target, char size, int is_64, unsigned long number, unsigned __int64 number_64)
{
	if (is_64)
		*(unsigned __int64 *)target = number_64;
	else if (size)
		*(unsigned long *)target = number;
	else
		*(unsigned short *)target = (unsigned short)number;
}

// Makes the set of the characters that are listed between [ and ]. `listed` is the first of them, after a ^ if there is one, and then the ].
// `previous` is scratch, and 0 at the beginning.
__forceinline void fill_set(char *set, const unsigned char *&listed, int type, unsigned char &previous)
{
	unsigned char member, last;
	memset(set, 0, k_set_size);
	if (type == '{')               // always so, here and in _input
	{
		if (*listed == ']')    // as the first one it belongs to the set
		{
			previous = ']';
			listed++;
			set[']' >> 3] = 1 << (']' & 7);
		}
	}
	while (*listed != ']')         // as in the original this runs past the end of a format string that has no ']'
	{
		member = *listed++;
		if (member != '-' || !previous || *listed == ']')
		{
			previous = member;
			ADD_TO_SET(set, member);
		}
		else                   // a range like a-z
		{
			member = *listed++;
			if (previous < member)
				last = member;
			else
			{
				last = previous;
				previous = member;
			}
			for (member = previous; member <= last; member++)
				ADD_TO_SET(set, member);
			previous = 0;
		}
	}
}

// Reads the text for %c, %s and %[, up to the width, and stores it at `target`, which moves along; for %* `start` does so in its place, and
// nothing is stored. Stops at the first character that does not belong to the text, and puts it back. `inverted` and `to_wide` are as in
// _input.
__forceinline void copy_text(void *&target, void *&start, int &c, int type, char *set, char inverted, char suppressed, char to_wide,
	int width_given, int &width, int &position, FILE *stream)
{
	char bytes[2];
	wchar_t character;
	PUT_BACK(c);
	while (!width_given || width--)
	{
		c = NEXT();
		if (c != EOF && (type == 'c' || (type == 's' && !(c >= '\t' && c <= '\r') && c != ' ')
			|| (type == '{' && ((set[c >> 3] ^ inverted) & (1 << (c & 7))))))
		{
			if (!suppressed)
			{
				if (to_wide)
				{
					bytes[0] = (char)c;
					if (IS_LEAD_BYTE(c))
						bytes[1] = (char)NEXT();
					mbtowc(&character, bytes, g_longest_character);
					*(wchar_t *)target = character;
					target = (wchar_t *)target + 1;
				}
				else
				{
					*(char *)target = (char)c;
					target = (char *)target + 1;
				}
			}
			else
				start = (char *)start + 1;
		}
		else
		{
			PUT_BACK(c);
			break;
		}
	}
}

// Interprets a format string and reads values from a stream that the caller has locked. Returns how many values were stored, without
// those of %n. Returns EOF if the input ended before any conversion found something, even if only to drop it (%*d). With a
// width of 0 the conversion fails. Otherwise %n needs no input. Spaces in the format do not notice the end of the input.
// If there is nothing else, 0 comes back.
//
// One round of the loop handles white space, a conversion, or a plain character, which must be in the input too. The steps of a conversion:
//   read_modifiers   takes what is between % and the letter: width, size and *
//   the first character that the conversion can use goes into `c`, and its place in `arguments` into `target`
//   the text         copy_text for %c, %s and %[, after fill_set for the last; read_sign, read_prefix and read_digits for whole numbers;
//                    collect_float for the others
//   the value        store_value for whole numbers and %n; text is stored while it is read
// If a conversion finds nothing, or a plain character does not fit, that ends the whole function.
// @retail 0x3252d4
extern "C" int __cdecl _input(FILE *stream, const unsigned char *format, va_list arguments)
{
	char number_text[k_float_length + 1];
	char *set = 0;                 // of the characters between [ and ], see k_set_size
	int set_allocated = 0;
	void *target = 0;
	void *start;
	int c = 0;
	char matched = 0;              // conversions that found something, with those that store nothing (%*)
	int position = 0;              // characters read
	int assigned = 0;              // values stored
	int type;                      // the letter of the conversion, as a small letter
	unsigned long number;
	unsigned __int64 number_64;
	unsigned char previous;
	int digits_seen;               // not 0: a digit was found; a 0 at the start of a %x number counts twice, unless it is that of 0x
	int width_given, width, is_64;
	char inverted;                 // -1: [^...], all characters but these
	char negative;
	char suppressed;               // %*: the value is not stored
	char done;
	char to_wide;                  // store wide characters
	char wide;                     // more than 0: wide characters (l, w, %S, %C), less than 0: bytes
	char size;                     // 0: short; 1: int, float; 2: long, double; -1: int. So, as in the original, %hhd stores 4 bytes and not the one of a char
	va_list this_argument;
	const unsigned char *listed;   // the next character between [ and ]
	char *text;

	// Match the format in order. A mismatch ends the scan and leaves earlier assignments in place.
	while (*format)
	{
		if (IS_CLASS(*format, _SPACE))         // stands for any white space, also none
		{
			position--;
			put_back(skip_space(&position, stream), stream);
			while (isspace(*++format))
				;
			continue;
		}
		if (*format == '%')
		{
			number = 0;
			previous = 0;
			width = width_given = digits_seen = 0;
			wide = to_wide = done = suppressed = negative = inverted = 0;
			size = 1;
			is_64 = 0;
			// Read the field width and size before taking a destination. A suppressed field needs none.
			read_modifiers(format, type, width_given, width, size, wide, suppressed, is_64, number_64, done);
			if (!suppressed)
			{
				va_copy(this_argument, arguments);
				target = va_arg(arguments, void *);
			}
			done = 0;
			if (!wide)                         // no size was given: %S and %C are wide, all others are not
			{
				if (*format == 'S' || *format == 'C')
					wide++;
				else
					wide--;
			}
			type = *format | 0x20;             // a small letter; '[' becomes '{'
			// Look ahead one character except for %n. Only %c and a set take leading spaces as data.
			if (type != 'n')
			{
				if (type != 'c' && type != '{')
					c = skip_space(&position, stream);
				else
					c = NEXT();
			}
			if (!width_given || width)
			{
				switch (type)
				{
				case 'c':                      // one character, or up to as many as the width says
					if (!width_given)
					{
						width_given++;
						width++;
					}
					if (wide > 0)
						to_wide = 1;
					goto read_text;

				case 's':                      // up to the next white space
					if (wide > 0)
						to_wide = 1;
					goto read_text;

				case '{':                      // %[: as long as the characters belong to the set, which is made first
					if (wide > 0)
						to_wide = 1;
					listed = ++format;
					if (*listed == '^')
					{
						listed++;
						inverted--;
					}
					if (set == 0)
					{
						__try
						{
							set = (char *)_alloca(k_set_size);
						}
						__except (EXCEPTION_EXECUTE_HANDLER)
						{
							if ((set = (char *)malloc(k_set_size)) == 0)
								goto finish;
							set_allocated = 1;
						}
					}
					fill_set(set, listed, type, previous);
					if (!*listed)              // never: the loop ends only at a ']'
						goto finish;
					if (type == '{')
						format = listed;
read_text:          // Characters, strings and sets share the same test for an empty match.
					// `target` and `start` differ as soon as something was found
					start = target;
					copy_text(target, start, c, type, set, inverted, suppressed, to_wide, width_given, width, position, stream);
					if (start == target)
						goto finish;
					if (!suppressed)
					{
						assigned++;
						if (type != 'c')
						{
							if (to_wide)
								*(wchar_t *)target = 0;
							else
								*(char *)target = 0;
						}
					}
					break;

				case 'i':                      // decimal, or as 0x.. or 0.. at the start say
					type = 'd';
					// falls through to the next case
				case 'x':
					read_sign(c, negative, done, width_given, width, position, stream);
					read_prefix(c, type, done, digits_seen, width_given, width, position, stream);
					goto read_number;

				case 'p':                      // hexadecimal, without 0x
					size = 1;
					// falls through to the next case
				case 'o':
				case 'u':
				case 'd':
					read_sign(c, negative, done, width_given, width, position, stream);
read_number:        // All integer conversions arrive here after the sign and any prefix.
					if (is_64)
					{
						read_digits(number_64, c, type, done, digits_seen, width_given, width, position, stream);
						if (negative)
							number_64 = (unsigned __int64)-(__int64)number_64;
					}
					else
					{
						read_digits(number, c, type, done, digits_seen, width_given, width, position, stream);
						if (negative)
							number = (unsigned long)-(long)number;
					}
					if (type == 'F')       // never true, because type is a small letter: as in the original the test has no effect
						digits_seen = 0;
					if (!digits_seen)
						goto finish;
					if (!suppressed)
					{
						assigned++;
store_number:       // %n joins the integers here without counting as an assignment.
						store_value(target, size, is_64, number, number_64);
					}
					break;

				case 'n':                      // the number of characters read so far
					number = position;     // as in the original %I64n does not store this, but 0
					if (!suppressed)
						goto store_number;
					break;

				case 'e':
				case 'f':
				case 'g':                      // collects the text of a number, which g_float_functions.parse reads then
					text = number_text;
					collect_float(c, text, digits_seen, width_given, width, position, stream);
					PUT_BACK(c);
					if (!digits_seen)
						goto finish;
					if (!suppressed)
					{
						assigned++;
						*text = 0;
						g_float_functions.parse(size - 1, target, number_text);
					}
					break;

				default:                       // no type: %% and the like stand for the character itself
					if (*format != c)
					{
						put_back(c, stream);
						goto finish;
					}
					matched--;
					if (!suppressed)
						arguments = this_argument;
					break;
				}
				matched++;
				format++;
			}
			else                               // a width of 0: nothing can be found
			{
				put_back(c, stream);
				goto finish;
			}
		}
		else                                   // a plain character, or the two bytes of one
		{
			c = NEXT();
			if (*format++ != c)
			{
				put_back(c, stream);
				goto finish;
			}
			if (IS_LEAD_BYTE(c))
			{
				int second = NEXT();
				if (*format++ != second)
				{
					put_back(second, stream);
					put_back(c, stream);
					goto finish;
				}
				position--;
			}
		}
		if (c == EOF && (*format != '%' || format[1] != 'n'))      // at the end of the input only %n can follow
			break;
	}
finish:             // Free the set even when a mismatch ends the scan early.
	if (set_allocated == 1)
		free(set);
	if (c == EOF)
		return assigned || matched ? assigned : EOF;
	return assigned;
}
