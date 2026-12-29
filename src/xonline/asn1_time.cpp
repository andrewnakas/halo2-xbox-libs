// Online library: times as text, as they stand in ASN.1 messages (GeneralizedTime). asn1_write_time calls asn1_time_to_text, asn1_read_time
// calls asn1_text_to_time; the others are small helpers. A text is YYYYMMDDhhmmss. A fraction can follow, and then Z for UTC or the offset
// from it. In a text that is read the seconds, or minutes and seconds, may be missing as well; a fraction belongs to the last part that is
// there, so without seconds to the minute.
// @flags /O1 /Oi
#include "xonline_asn1.h"

#define k_seconds_at  14                 // where the text goes on behind the seconds
#define k_shortest    10                 // characters of a time that ends with the hour

// Into how many parts an hour, a minute and a second are cut to read a fraction of it: seven, five and three digits. Further digits are
// passed over.
#define k_hour_parts   10000000
#define k_minute_parts 100000
#define k_second_parts 1000
#define k_offset_parts 10000             // an offset, hhmm, is read in the same way: so two digits alone stand for hours

extern "C"
{
	int __cdecl sprintf(char *, const char *, ...);
}

// The length of a string, 0 without one.
// @retail 0x3ca325
long __stdcall asn1_string_length(const char *text)
{
	if (text == 0)
		return 0;
	return strlen(text);
}

// 1 for a digit, else 0.
// @retail 0x3ca376
long __stdcall asn1_is_digit(char c)
{
	if (c >= '0' && c <= '9')
		return 1;
	return 0;
}

// The number that some digits stand for; ends early at a zero byte. That they are digits is not checked.
// @retail 0x3ca38e
long __stdcall asn1_parse_digits(const char *text, dword count)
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

// A time as text, YYYYMMDDhhmmss, with a fraction if there is one, then Z or the offset from UTC as hours or hours and minutes; nothing if
// that is 0. `text` needs room for 24 bytes. Returns 1, or 0 without text or time.
// @retail 0x3ca3b5
long __stdcall asn1_time_to_text(char *text, const s_asn1_time *time)
{
	if (text != 0 && time != 0)
	{
		sprintf(text, "%04d%02d%02d%02d%02d%02d", time->year, time->month, time->day, time->hour, time->minute, time->second);
		if (time->milliseconds != 0)
		{
			if (time->milliseconds % 100 == 0)
				sprintf(text + k_seconds_at, ".%01d", time->milliseconds / 100);
			else if (time->milliseconds % 10 == 0)
				sprintf(text + k_seconds_at, ".%02d", time->milliseconds / 10);
			else
				sprintf(text + k_seconds_at, ".%03d", time->milliseconds);
		}
		if (time->utc)
			strcpy(text + asn1_string_length(text), "Z");
		else if (time->offset > 0)
		{
			if (time->offset % 60 != 0)
				sprintf(text + asn1_string_length(text), "+%04d", time->offset / 60 * 100 + time->offset % 60);
			else
				sprintf(text + asn1_string_length(text), "+%02d", time->offset / 60);
		}
		else if (time->offset < 0)
		{
			if (time->offset % 60 != 0)
				sprintf(text + asn1_string_length(text), "-%04d", -(time->offset % 60) - time->offset / 60 * 100);
			else
				sprintf(text + asn1_string_length(text), "-%02d", time->offset / -60);
		}
		return 1;
	}
	return 0;
}

// Reads the digits of a fraction and gives how many parts it is of `scale`, a power of 10; digits that are too small for that are passed
// over. `end` gets what follows.
// @retail 0x3ca4dc
static dword __stdcall asn1_parse_fraction(const char *text, dword scale, const char **end)
{
	dword value = 0;
	while (asn1_is_digit(*text))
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

// Reads a time from its text. Minutes and seconds may be missing, and the last part may have a fraction. Returns 1, or 0 if the text is too
// short or does not end where it should; then the time stays as it was. Whether such a time exists is not checked. As in the original two
// digits are passed over even if only one is there at the end of the text, and the reading goes on behind its zero.
// @retail 0x3ca529
long __stdcall asn1_text_to_time(s_asn1_time *time, const char *text)
{
	if (time != 0 && text != 0)
	{
		long year, month, day, hour;
		long offset = 0, utc = 0, minute = 0, second = 0, milliseconds = 0;
		const char *at;
		dword value;
		if (asn1_string_length(text) >= k_shortest)
		{
			year = asn1_parse_digits(text, 4);
			month = asn1_parse_digits(text + 4, 2);
			day = asn1_parse_digits(text + 6, 2);
			hour = asn1_parse_digits(text + 8, 2);
			at = text + k_shortest;
			if (*at == '.' || *at == ',')
			{
				value = asn1_parse_fraction(at + 1, k_hour_parts, &at) * 60;
				minute = value / k_hour_parts;
				value = value % k_hour_parts * 60;
				second = value / k_hour_parts;
				milliseconds = value % k_hour_parts / (k_hour_parts / 1000);
			}
			else if (asn1_is_digit(*at))
			{
				minute = asn1_parse_digits(at, 2);
				at += 2;
				if (*at == '.' || *at == ',')
				{
					value = asn1_parse_fraction(at + 1, k_minute_parts, &at) * 60;
					second = value / k_minute_parts;
					milliseconds = value % k_minute_parts / (k_minute_parts / 1000);
				}
				else if (asn1_is_digit(*at))
				{
					second = asn1_parse_digits(at, 2);
					at += 2;
					if (*at == '.' || *at == ',')
						milliseconds = asn1_parse_fraction(at + 1, k_second_parts, &at);
				}
			}
			// UTC, or the offset from it, or neither of them
			if (*at == 'Z')
			{
				utc = 1;
				at++;
			}
			else if (*at == '+')
			{
				value = asn1_parse_fraction(at + 1, k_offset_parts, &at);
				offset = value / 100 * 60 + value % 100;
			}
			else if (*at == '-')
			{
				value = asn1_parse_fraction(at + 1, k_offset_parts, &at);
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
