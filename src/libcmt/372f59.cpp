// C runtime: the class of a floating point number, swprintf, strtok, and pow for infinite arguments.
// @flags /O1
#include "crt_lib.h"
#include <float.h>

#pragma intrinsic(memset)

struct s_strtok_data { unsigned char unknown_0[0x18]; unsigned char *next_token; };   // of the thread

extern "C"
{
	int __cdecl _sptype(double);                        // 1: infinite, 2: the same, negative, 3: no number
	double __cdecl _frnd(double);                       // rounds to a whole number
	int __cdecl _flsbuf(int, FILE *);
	extern double data_4620b8;                          // infinity
	extern double data_4620c0;                          // the result of an invalid operation
	extern double data_4620d8;                          // -0.0
}

#define HIGH_LONG(x) (((unsigned long *)&(x))[1])
#define LOW_LONG(x) (((unsigned long *)&(x))[0])
#define TOP_WORD(x) (((unsigned short *)&(x))[3])
#define IS_INFINITE(x) (HIGH_LONG(x) == 0x7ff00000 && LOW_LONG(x) == 0)
#define IS_NEGATIVE_INFINITE(x) (HIGH_LONG(x) == 0xfff00000 && LOW_LONG(x) == 0)

extern "C" int __cdecl _fpclass(double x)
{
	int sign;
	if ((TOP_WORD(x) & 0x7ff0) == 0x7ff0)
	{
		switch (_sptype(x))
		{
		case 1:
			return _FPCLASS_PINF;
		case 2:
			return _FPCLASS_NINF;
		case 3:
			return _FPCLASS_QNAN;
		default:
			return _FPCLASS_SNAN;
		}
	}
	sign = TOP_WORD(x) & 0x8000;
	if ((TOP_WORD(x) & 0x7ff0) == 0 && ((HIGH_LONG(x) & 0xfffff) != 0 || LOW_LONG(x) != 0))
		return sign ? _FPCLASS_ND : _FPCLASS_PD;
	if (x == 0.0)
		return sign ? _FPCLASS_NZ : _FPCLASS_PZ;
	return sign ? _FPCLASS_NN : _FPCLASS_PN;
}

extern "C" int __cdecl swprintf(wchar_t *buffer, const wchar_t *format, ...)
{
	FILE stream;
	va_list arguments;
	va_start(arguments, format);
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = (char *)buffer;
	stream._cnt = 0x7fffffff;
	int length = _woutput(&stream, format, arguments);
	putc(0, &stream);
	putc(0, &stream);
	return length;
}

#define IN_SET(set, c) ((set)[(c) >> 3] & (1 << ((c) & 7)))

extern "C" char *__cdecl strtok(char *text, const char *delimiters)
{
	unsigned char *p;
	const unsigned char *d = (const unsigned char *)delimiters;
	unsigned char *token;
	unsigned char set[32];
	int i;
	s_strtok_data *thread = (s_strtok_data *)_getptd();
	for (i = 0; i < 32; i++)
		set[i] = 0;
	do
		set[*d >> 3] |= 1 << (*d & 7);
	while (*d++);
	if (text)
		p = (unsigned char *)text;
	else
		p = thread->next_token;
	while (IN_SET(set, *p) && *p)
		p++;
	token = p;
	for (; *p; p++)
	{
		if (IN_SET(set, *p))
		{
			*p++ = 0;
			break;
		}
	}
	thread->next_token = p;
	if (token == p)
		return 0;
	return (char *)token;
}

// ---- pow

// 0: x is no whole number, 1: it is odd, 2: it is even
extern "C" int __cdecl _d_inttype(double x)
{
	double half, whole;
	if (_fpclass(x) & (_FPCLASS_ND | _FPCLASS_PD))
		return 0;
	whole = _frnd(x);
	if (whole == x)
	{
		half = x / 2;
		if (_frnd(half) == half)
			return 2;
		return 1;
	}
	return 0;
}

// x to the power of y if one of them is infinite; returns 1 if there is no result
extern "C" int __cdecl _powhlp(double x, double y, double *result)
{
	int error = 0;
	double size = x < 0.0 ? -x : x;
	if (IS_INFINITE(y))
	{
		if (size > 1.0)
			*result = data_4620b8;
		else if (size < 1.0)
			*result = 0.0;
		else
		{
			*result = data_4620c0;
			error = 1;
		}
	}
	else if (IS_NEGATIVE_INFINITE(y))
	{
		if (size > 1.0)
			*result = 0.0;
		else if (size < 1.0)
			*result = data_4620b8;
		else
		{
			*result = data_4620c0;
			error = 1;
		}
	}
	else if (IS_INFINITE(x))
	{
		if (y > 0.0)
			*result = data_4620b8;
		else if (y < 0.0)
			*result = 0.0;
		else
			*result = 1.0;
	}
	else if (IS_NEGATIVE_INFINITE(x))
	{
		int type = _d_inttype(y);
		if (y > 0.0)
			*result = type == 1 ? -data_4620b8 : data_4620b8;
		else if (y < 0.0)
			*result = type == 1 ? data_4620d8 : 0.0;
		else
			*result = 1.0;
	}
	return error;
}
