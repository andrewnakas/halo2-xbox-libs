// The interpreter of format strings behind scanf. Begin with _input.
// @flags /O1
#include "crt_files.h"
#include "crt_format.h"
// @symbol __alloca_probe 0x320560
#undef isspace

#pragma intrinsic(memset)

extern "C" int __cdecl isspace(int);

enum { k_set_size = 32 };            // bytes of a set of characters, with a bit for each

// Turns A..F and a..f into the characters behind '9', so that '0' subtracted gives the value. Digits stay.
// @retail 0x32528c
static int hex_digit(int c)
{
	return IS_CLASS(c, _DIGIT) ? c : (c & ~0x20) - 7;
}

// The next character of the input, EOF at its end.
// @retail 0x3252be
static int next_character(FILE *stream)
{
	return getc(stream);
}

// Puts a character back into the input; EOF is left out.
static void put_back(int c, FILE *stream)
{
	if (c != EOF)
		_ungetc_lk(c, stream);
}

// The next character that is not a space, EOF at the end; counts what it reads.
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

// both keep count of the characters read
#define NEXT() (++position, next_character(stream))
#define PUT_BACK(c) (--position, put_back(c, stream))

// Interprets a format string and reads values from a stream that the caller has locked. Returns how many were stored, or EOF if
// the input ended before the first one.
// @retail 0x3252d4
extern "C" int __cdecl _input(FILE *stream, const unsigned char *format, va_list arguments)
{
	char number_text[k_float_length + 1];
	char *table = 0;               // of the characters in [], a bit for each
	int table_allocated = 0;
	void *target = 0;
	void *start;
	int c = 0;
	char matched = 0;              // conversions that found something, with those that store nothing (%*)
	int position = 0;              // characters read
	int assigned = 0;
	int type;
	unsigned long number;
	unsigned __int64 number_64;
	unsigned char previous;
	int started, width_given, width, is_64;
	char inverted, negative, suppressed, done, to_wide, wide;
	char size;                     // 0: short; 1: int, float; 2: long, double; -1 (%hh): int, as in the original
	va_list this_argument;
	const unsigned char *set;
	unsigned char in_set, last;
	char *text;
	char bytes[2];
	wchar_t character;

	while (*format)
	{
		if (IS_CLASS(*format, _SPACE))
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
			if (!wide)
			{
				if (*format == 'S' || *format == 'C')
					wide++;
				else
					wide--;
			}
			type = *format | 0x20;     // a small letter; '[' becomes '{'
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
				case 'c':
					if (!width_given)
					{
						width_given++;
						width++;
					}
					if (wide > 0)
						to_wide = 1;
					goto read_text;

				case 's':
					if (wide > 0)
						to_wide = 1;
					goto read_text;

				case '{':
					if (wide > 0)
						to_wide = 1;
					set = ++format;
					if (*set == '^')
					{
						set++;
						inverted--;
					}
					if (table == 0)
					{
						__try
						{
							table = (char *)_alloca(k_set_size);
						}
						__except (1)
						{
							if ((table = (char *)malloc(k_set_size)) == 0)
								goto finish;
							table_allocated = 1;
						}
					}
					memset(table, 0, k_set_size);
					if (type == '{')
					{
						if (*set == ']')
						{
							previous = ']';
							set++;
							table[']' >> 3] = 1 << (']' & 7);
						}
					}
					while (*set != ']')    // as in the original: without ']' it runs past the end of the format string
					{
						in_set = *set++;
						if (in_set != '-' || !previous || *set == ']')
							table[(previous = in_set) >> 3] |= 1 << (in_set & 7);
						else
						{
							in_set = *set++;
							if (previous < in_set)
								last = in_set;
							else
							{
								last = previous;
								previous = in_set;
							}
							for (in_set = previous; in_set <= last; in_set++)
								table[in_set >> 3] |= 1 << (in_set & 7);
							previous = 0;
						}
					}
					if (!*set)
						goto finish;
					if (type == '{')
						format = set;
read_text:
					start = target;
					PUT_BACK(c);
					while (!width_given || width--)
					{
						c = NEXT();
						if (c != EOF && (type == 'c' || (type == 's' && !(c >= '\t' && c <= '\r') && c != ' ')
							|| (type == '{' && ((table[c >> 3] ^ inverted) & (1 << (c & 7))))))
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

				case 'i':
					type = 'd';
				case 'x':
					if (c == '-')
					{
						negative = 1;
						goto after_sign_x;
					}
					if (c == '+')
					{
after_sign_x:
						if (!--width && width_given)
							done = 1;
						else
							c = NEXT();
					}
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

				case 'p':
					size = 1;
				case 'o':
				case 'u':
				case 'd':
					if (c == '-')
					{
						negative = 1;
						goto after_sign;
					}
					if (c == '+')
					{
after_sign:
						if (!--width && width_given)
							done = 1;
						else
							c = NEXT();
					}
read_number:
					if (is_64)
					{
						while (!done)
						{
							if (type == 'x' || type == 'p')
							{
								if (IS_CLASS(c, _HEX))
								{
									number_64 <<= 4;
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
										number_64 <<= 3;
									else
										done++;
								}
								else
									number_64 *= 10;
							}
							else
								done++;
							if (!done)
							{
								started++;
								number_64 += c - '0';
								if (width_given && !--width)
									done = 1;
								else
									c = NEXT();
							}
							else
								PUT_BACK(c);
						}
						if (negative)
							number_64 = (unsigned __int64)-(__int64)number_64;
					}
					else
					{
						while (!done)
						{
							if (type == 'x' || type == 'p')
							{
								if (IS_CLASS(c, _HEX))
								{
									number <<= 4;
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
										number <<= 3;
									else
										done++;
								}
								else
									number *= 10;
							}
							else
								done++;
							if (!done)
							{
								started++;
								number += c - '0';
								if (width_given && !--width)
									done = 1;
								else
									c = NEXT();
							}
							else
								PUT_BACK(c);
						}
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

				case 'n':
					number = position;     // as in the original: %I64n does not store this, but 0
					if (!suppressed)
						goto store_number;
					break;

				case 'e':
				case 'f':
				case 'g':
					text = number_text;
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
							if (!width--)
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

				default:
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
			else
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
		if (c == EOF && (*format != '%' || format[1] != 'n'))
			break;
	}
finish:
	if (table_allocated == 1)
		free(table);
	if (c == EOF)
		return assigned || matched ? assigned : EOF;
	return assigned;
}
