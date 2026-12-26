// C runtime: operator new and its exception, the formatted printing into buffers, the wide strings, the exit list,
// ceil and floor, the control word of the floating point unit, and the numbers read by atol.
// @flags /O1 /GX
#include "crt_lib.h"
#include "crt_exception.h"

extern "C"
{
	int __cdecl __ascii_strnicmp(const char *, const char *, size_t);
	int __cdecl __ascii_stricmp(const char *, const char *);
	int __cdecl tolower(int);
	wchar_t __cdecl towlower(wchar_t);
	int __cdecl _ismbcspace(unsigned int);
}

// ---- what operator new throws

// @symbol ??_7bad_alloc@std@@6B@ 0x4155b4
// @symbol ??1bad_alloc@std@@UAE@XZ 0x3202df
// @symbol ??_Gbad_alloc@std@@UAEPAXI@Z 0x3202ea
// @symbol ??0bad_alloc@std@@QAE@ABV01@@Z 0x320306
// @symbol ?no_memory@?1??_Nomemory@std@@YAXXZ@4Vbad_alloc@2@B 0x480c80
// @symbol ?$S1@?1??_Nomemory@std@@YAXXZ@4IA 0x480c8c
namespace std
{
	class bad_alloc : public exception
	{
	public:
		bad_alloc(const char *text = "bad allocation") : exception(text) {}
		virtual ~bad_alloc() {}
	};

	void __cdecl _Nomemory()
	{
		static const bad_alloc no_memory;
		throw no_memory;
	}
}

// ---- formatted printing into memory: a stream that only has a buffer

extern "C" int __cdecl _snprintf(char *buffer, size_t count, const char *format, ...)
{
	FILE stream;
	va_list arguments;
	va_start(arguments, format);
	stream._cnt = count;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = buffer;
	int length = _output(&stream, format, arguments);
	if (buffer != 0)
		putc(0, &stream);
	return length;
}

extern "C" int __cdecl _strnicmp(const char *a, const char *b, size_t count)
{
	if (count)
	{
		if (data_480ce8 == 0)
			return __ascii_strnicmp(a, b, count);
		int x, y;
		do
		{
			x = tolower((unsigned char)*a++);
			y = tolower((unsigned char)*b++);
		} while (--count && x && x == y);
		return x - y;
	}
	return 0;
}

extern "C" int __cdecl _stricmp(const char *a, const char *b)
{
	if (data_480ce8 == 0)
		return __ascii_stricmp(a, b);
	int x, y;
	do
	{
		x = tolower((unsigned char)*a++);
		y = tolower((unsigned char)*b++);
	} while (x && x == y);
	return x - y;
}

extern "C" int __cdecl _snwprintf(wchar_t *buffer, size_t count, const wchar_t *format, ...)
{
	FILE stream;
	va_list arguments;
	va_start(arguments, format);
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = (char *)buffer;
	stream._cnt = count * sizeof(wchar_t);
	int length = _woutput(&stream, format, arguments);
	putc(0, &stream);
	putc(0, &stream);
	return length;
}

extern "C" int __cdecl sprintf(char *buffer, const char *format, ...)
{
	FILE stream;
	va_list arguments;
	va_start(arguments, format);
	stream._cnt = 0x7fffffff;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = buffer;
	int length = _output(&stream, format, arguments);
	if (buffer != 0)
		putc(0, &stream);
	return length;
}

// ---- wide strings

extern "C" wchar_t *__cdecl wcsncpy(wchar_t *to, const wchar_t *from, size_t count)
{
	wchar_t *start = to;
	while (count && (*to++ = *from++))
		count--;
	if (count)
		while (--count)
			*to++ = 0;
	return start;
}

extern "C" wchar_t *__cdecl wcscat(wchar_t *to, const wchar_t *from)
{
	wchar_t *end = to;
	while (*end)
		end++;
	while (*end++ = *from++)
		;
	return to;
}

extern "C" wchar_t *__cdecl wcscpy(wchar_t *to, const wchar_t *from)
{
	wchar_t *end = to;
	while (*end++ = *from++)
		;
	return to;
}

extern "C" size_t __cdecl wcslen(const wchar_t *text)
{
	const wchar_t *end = text;
	while (*end++)
		;
	return end - text - 1;
}

extern "C" int __cdecl wcscmp(const wchar_t *a, const wchar_t *b)
{
	int order = 0;
	while (!(order = (int)(*a - *b)) && *b)
		a++, b++;
	if (order < 0)
		order = -1;
	else if (order > 0)
		order = 1;
	return order;
}

extern "C" int __cdecl _wcsicmp(const wchar_t *a, const wchar_t *b)
{
	wchar_t x, y;
	if (data_480ce8 == 0)
	{
		do
		{
			x = ASCII_LOWER(*a);
			y = ASCII_LOWER(*b);
			a++;
			b++;
		} while (x && x == y);
	}
	else
	{
		do
		{
			x = towlower(*a++);
			y = towlower(*b++);
		} while (x && x == y);
	}
	return x - y;
}

// ---- the list of functions called at exit

typedef void (__cdecl *exit_function)();
extern "C" exit_function *data_563b6c;   // behind the last entry
extern "C" exit_function *data_563b70;   // the first

static _onexit_t function_320ed4(_onexit_t function)
{
	exit_function *grown;
	size_t size = _msize(data_563b70);
	if (size < (char *)data_563b6c - (char *)data_563b70 + sizeof(exit_function))
	{
		grown = (exit_function *)realloc(data_563b70, size + (size < 0x800 ? size : 0x800));
		if (grown == 0)
		{
			grown = (exit_function *)realloc(data_563b70, size + 0x10);
			if (grown == 0)
				return 0;
		}
		data_563b6c = grown + (data_563b6c - data_563b70);
		data_563b70 = grown;
	}
	*data_563b6c++ = (exit_function)function;
	return function;
}

extern "C" int __cdecl __onexitinit()
{
	data_563b70 = (exit_function *)malloc(0x80);
	if (data_563b70 == 0)
		return 0x18;
	*data_563b70 = 0;
	data_563b6c = data_563b70;
	return 0;
}

extern "C" _onexit_t __cdecl _onexit(_onexit_t function)
{
	_onexit_t result;
	function_3242d6();
	__try
	{
		result = function_320ed4(function);
	}
	__finally
	{
		function_3242df();
	}
	return result;
}

extern "C" int __cdecl atexit(exit_function function)
{
	return _onexit((_onexit_t)function) == 0 ? -1 : 0;
}

// ---- ceil and floor

extern "C"
{
	unsigned int __cdecl _ctrlfp(unsigned int, unsigned int);
	int __cdecl _sptype(double);
	double __cdecl _handle_qnan1(unsigned int, double, unsigned int);
	double __cdecl _except1(int, int, double, double, unsigned int);
	double __cdecl _frnd(double);
	extern unsigned int data_461f90, data_461f94;
}

extern "C" double __cdecl ceil(double x)
{
	double result;
	unsigned int control = _ctrlfp(data_461f90, 0xffff);
	if ((((unsigned short *)&x)[3] & 0x7ff0) == 0x7ff0)
	{
		switch (_sptype(x))
		{
		case 1:
		case 2:
			_ctrlfp(control, 0xffff);
			return x;
		case 3:
			return _handle_qnan1(12, x, control);
		default:
			return _except1(8, 12, x, x + 1.0, control);
		}
	}
	result = _frnd(x);
	if (result == x)
	{
		_ctrlfp(control, 0xffff);
		return result;
	}
	else
	{
		if (control & 0x20)
		{
			_ctrlfp(control, 0xffff);
			return result;
		}
		return _except1(0x10, 12, x, result, control);
	}
}

extern "C" double __cdecl floor(double x)
{
	double result;
	unsigned int control = _ctrlfp(data_461f94, 0xffff);
	if ((((unsigned short *)&x)[3] & 0x7ff0) == 0x7ff0)
	{
		switch (_sptype(x))
		{
		case 1:
		case 2:
			_ctrlfp(control, 0xffff);
			return x;
		case 3:
			return _handle_qnan1(11, x, control);
		default:
			return _except1(8, 11, x, x + 1.0, control);
		}
	}
	result = _frnd(x);
	if (result == x)
	{
		_ctrlfp(control, 0xffff);
		return result;
	}
	else
	{
		if (control & 0x20)
		{
			_ctrlfp(control, 0xffff);
			return result;
		}
		return _except1(0x10, 11, x, result, control);
	}
}

// ---- control word and status word of the floating point unit

static unsigned int function_32116c(unsigned short control)
{
	unsigned int result = 0;
	if (control & 1) result |= 0x10;
	if (control & 4) result |= 8;
	if (control & 8) result |= 4;
	if (control & 0x10) result |= 2;
	if (control & 0x20) result |= 1;
	if (control & 2) result |= 0x80000;
	switch (control & 0xc00)
	{
	case 0: result |= 0; break;
	case 0x400: result |= 0x100; break;
	case 0x800: result |= 0x200; break;
	case 0xc00: result |= 0x300; break;
	}
	switch (control & 0x300)
	{
	case 0: result |= 0x20000; break;
	case 0x200: result |= 0x10000; break;
	}
	if (control & 0x1000) result |= 0x40000;
	return result;
}

static unsigned int function_3211fe(unsigned int control)
{
	unsigned int result = 0;
	if (control & 0x10) result |= 1;
	if (control & 8) result |= 4;
	if (control & 4) result |= 8;
	if (control & 2) result |= 0x10;
	if (control & 1) result |= 0x20;
	if (control & 0x80000) result |= 2;
	switch (control & 0x300)
	{
	case 0: result |= 0; break;
	case 0x100: result |= 0x400; break;
	case 0x200: result |= 0x800; break;
	case 0x300: result |= 0xc00; break;
	}
	switch (control & 0x30000)
	{
	case 0: result |= 0x300; break;
	case 0x10000: result |= 0x200; break;
	}
	if (control & 0x40000) result |= 0x1000;
	return result;
}

unsigned int function_32128c(unsigned short status)
{
	unsigned int result = 0;
	if (status & 1) result |= 0x10;
	if (status & 4) result |= 8;
	if (status & 8) result |= 4;
	if (status & 0x10) result |= 2;
	if (status & 0x20) result |= 1;
	if (status & 2) result |= 0x80000;
	return result;
}

extern "C" unsigned int __cdecl _clearfp()
{
	unsigned short status;
	__asm
	{
		fnstsw status
		fnclex
	}
	return function_32128c(status);
}

extern "C" unsigned int __cdecl _control87(unsigned int value, unsigned int mask)
{
	unsigned int control, changed;
	unsigned int result;
	__asm fstcw word ptr control
	result = function_32116c(control);
	result = (value & mask) | (result & ~mask);
	changed = function_3211fe(result);
	__asm fldcw word ptr changed
	return result;
}

extern "C" unsigned int __cdecl _controlfp(unsigned int value, unsigned int mask)
{
	return _control87(value, mask & 0xfff7ffff);
}

extern "C" void (__cdecl *data_480c90)();

#pragma warning(disable: 4716)      // does not come back
extern "C" int __cdecl _purecall()
{
	if (data_480c90 != 0)
		data_480c90();
	_amsg_exit(25);
}

extern "C" int __cdecl printf(const char *format, ...)
{
	va_list arguments;
	int buffered;
	int length;
	va_start(arguments, format);
	function_324dd5(1, stdout);
	__try
	{
		buffered = _stbuf(stdout);
		length = _output(stdout, format, arguments);
		_ftbuf(buffered, stdout);
	}
	__finally
	{
		function_324e27(1, stdout);
	}
	return length;
}

// ---- numbers

#define DIGIT(c) ((c) >= '0' && (c) <= '9' ? (c) - '0' : -1)

extern "C" long __cdecl atol(const char *text)
{
	int c, sign;
	long total;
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
	if (sign == '-')
		return -total;
	return total;
}

int function_32173b(const char *text)
{
	return atol(text);
}

extern "C" __int64 __cdecl _atoi64(const char *text)
{
	int c, sign;
	__int64 total;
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
	if (sign == '-')
		return -total;
	return total;
}
