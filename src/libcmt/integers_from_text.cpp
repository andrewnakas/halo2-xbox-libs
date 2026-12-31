// Whole numbers from text: atol, atoi and _atoi64. Begin with read_number, which does the work for all three.
// @flags /O1
#include "crt_lib.h"

extern "C" int __cdecl _ismbcspace(unsigned int);    // character_classes.cpp

// Gives the value of a digit, -1 for any other character.
#define DIGIT(c) ((c) >= '0' && (c) <= '9' ? (c) - '0' : -1)

// Reads the decimal number at the start of a text into `total`, without its sign. White space and one sign may be in front of it.
// Returns true if the sign is a minus. `total` is 0 if there is no number.
template <class number> __forceinline bool read_number(const char *text, number &total)
{
	int c, sign;
	while (_ismbcspace((unsigned char)*text))
		text++;
	c = (unsigned char)*text++;
	sign = c;
	if (c == '-' || c == '+')
		c = (unsigned char)*text++;
	total = 0;
	while ((c = DIGIT(c)) != -1)
	{
		total = 10 * total + c;
		c = (unsigned char)*text++;
	}
	return sign == '-';
}

// Returns the decimal number at the start of a text, or 0 if there is none; white space and one sign may be in front of it. A number
// that is too large is not noticed: only its lowest 32 bits come back.
// @retail 0x3216e3
extern "C" long __cdecl atol(const char *text)
{
	long total;
	if (read_number(text, total))
		return -total;
	return total;
}

// Returns the decimal number at the start of a text, or 0 if there is none, just like atol: an int is as large as a long here.
// @retail 0x32173b
extern "C" int __cdecl atoi(const char *text)
{
	return atol(text);
}

// Returns the decimal number of 64 bits at the start of a text, or 0 if there is none; the rules are those of atol.
// @retail 0x321740
extern "C" __int64 __cdecl _atoi64(const char *text)
{
	__int64 total;
	if (read_number(text, total))
		return -total;
	return total;
}
