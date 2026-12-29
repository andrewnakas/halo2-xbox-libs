// The interpreter of format strings behind fscanf. Begin with _input, at the end. The words are explained in crt_format.h.
// @flags /O1
#include "crt_files.h"
#include "crt_format.h"
#include <excpt.h>
// @symbol __alloca_probe 0x320560
#undef isspace                    // a macro of ctype.h; the function is called here

#pragma intrinsic(memset)

extern "C" int __cdecl isspace(int);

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

// the same two with a count of the characters in `position`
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

// Reads a whole number, whose first digit is in `c`, into `value`: with hexadecimal digits for the types x and p, octal ones for o, else
// decimal ones. It ends in front of the first character that is no such digit, or when the width is used up. Adds 1 to `started` for
// each digit.
template <class number> __forceinline void read_digits(number &value, int &c, int type, char &done, int &started, int width_given,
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
			started++;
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

// Interprets a format string and reads values from a stream that the caller has locked. Returns how many values were stored, without
// those of %n. Returns EOF if the input ended before any conversion found something, be it only to drop it (%*d).
//
// One round of the loop handles white space, a conversion, or a plain character, which must stand in the input too. A conversion takes the
// first character that it can use into `c` and then goes to one of three pieces of code: read_text for %c, %s and %[, read_number for
// whole numbers, and the last one collects the text of a floating point number. It ends the whole function if it finds nothing.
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
	int started;                   // not 0: a digit was found; a 0 at the start of a %x number counts twice
	int width_given, width, is_64;
	char inverted;                 // -1: [^...], all characters but these
	char negative;
	char suppressed;               // %*: the value is not stored
	char done;
	char to_wide;                  // store wide characters
	char wide;                     // more than 0: wide characters (l, w, %S, %C), less than 0: bytes
	char size;                     // 0: short; 1: int, float; 2: long, double; -1 (%hh): int, as in the original
	va_list this_argument;
	const unsigned char *listed;   // the next character between [ and ]
	unsigned char member, last;
	char *text;
	char bytes[2];
	wchar_t character;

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
			width = width_given = started = 0;
			wide = to_wide = done = suppressed = negative = inverted = 0;
			size = 1;
			is_64 = 0;
			while (!done)                      // what stands between % and the type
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
			if (!suppressed)
			{
				this_argument = arguments;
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
				case 'c':                      // one character, or as many as the width says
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
					memset(set, 0, k_set_size);
					if (type == '{')           // always so here, and once more below
					{
						if (*listed == ']')        // as the first one it belongs to the set
						{
							previous = ']';
							listed++;
							set[']' >> 3] = 1 << (']' & 7);
						}
					}
					while (*listed != ']')    // as in the original: without ']' it runs past the end of the format string
					{
						member = *listed++;
						if (member != '-' || !previous || *listed == ']')
							set[(previous = member) >> 3] |= 1 << (member & 7);
						else                       // a range like a-z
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
								set[member >> 3] |= 1 << (member & 7);
							previous = 0;
						}
					}
					if (!*listed)              // never: the loop ends only at a ']'
						goto finish;
					if (type == '{')
						format = listed;
read_text:
					// the text itself, up to the width. `target` moves along, or for %* `start`: so the two differ as soon as something
					// was found
					start = target;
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
				case 'x':
					read_sign(c, negative, done, width_given, width, position, stream);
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
							started = 1;
							if (type != 'x')
							{
								if (width_given && !--width)
									done++;        // as in the original: the character behind the 0 is lost (%1i)
								type = 'o';
							}
							else
							{
								PUT_BACK(c);
								c = '0';
							}
						}
					}
					goto read_number;

				case 'p':                      // hexadecimal, without 0x
					size = 1;
				case 'o':
				case 'u':
				case 'd':
					read_sign(c, negative, done, width_given, width, position, stream);
read_number:
					if (is_64)
					{
						read_digits(number_64, c, type, done, started, width_given, width, position, stream);
						if (negative)
							number_64 = (unsigned __int64)-(__int64)number_64;
					}
					else
					{
						read_digits(number, c, type, done, started, width_given, width, position, stream);
						if (negative)
							number = (unsigned long)-(long)number;
					}
					if (type == 'F')       // never: type is a small letter, as in the original
						started = 0;
					if (!started)
						goto finish;
					if (!suppressed)
					{
						assigned++;
store_number:
						if (is_64)
							*(unsigned __int64 *)target = number_64;
						else if (size)
							*(unsigned long *)target = number;
						else
							*(unsigned short *)target = (unsigned short)number;
					}
					break;

				case 'n':                      // the number of characters read so far
					number = position;     // as in the original: %I64n does not store this, but 0
					if (!suppressed)
						goto store_number;
					break;

				case 'e':
				case 'f':
				case 'g':                      // collects the text of a number, which g_parse_float reads then
					text = number_text;
					// sign, digits, point, digits
					if (c == '-')
					{
						*text++ = '-';
						goto after_sign_f;
					}
					if (c == '+')
					{
after_sign_f:
						width--;
						c = NEXT();
					}
					if (!width_given || width > k_float_length)
						width = k_float_length;
					while (IS_CLASS(c, _DIGIT) && width--)
					{
						started++;
						*text++ = (char)c;
						c = NEXT();
					}
					if (g_decimal_point == (char)c && width--)
					{
						c = NEXT();
						*text++ = g_decimal_point;
						while (IS_CLASS(c, _DIGIT) && width--)
						{
							started++;
							*text++ = (char)c;
							c = NEXT();
						}
					}
					// the exponent, only behind a digit
					if (started && (c == 'e' || c == 'E') && width--)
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
							if (!width--)          // no room for a digit behind the sign
								width++;
							else
								c = NEXT();
						}
						while (IS_CLASS(c, _DIGIT) && width--)
						{
							started++;
							*text++ = (char)c;
							c = NEXT();
						}
					}
					PUT_BACK(c);
					if (!started)
						goto finish;
					if (!suppressed)
					{
						assigned++;
						*text = 0;
						g_parse_float(size - 1, target, number_text);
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
		else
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
finish:
	if (set_allocated == 1)
		free(set);
	if (c == EOF)
		return assigned || matched ? assigned : EOF;
	return assigned;
}
