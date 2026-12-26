// C runtime: the frame handler's first half, terminate, reading, seeking and flushing of file handles, and the text
// forms of floating point numbers.
// @flags /O1
#include "crt_lib.h"
#include "crt_eh.h"
#include <ctype.h>
#include <errno.h>

// @symbol _memmove 0x320890
#pragma intrinsic(strlen, strcpy, memset)

extern "C"
{
	void __cdecl __FrameUnwindToState(EHRegistrationNode *, void *dispatcher, const _s_FuncInfo *, int state);
	void __cdecl function_3271ca(EHExceptionRecord *, EHRegistrationNode *, void *context, void *dispatcher,
		const _s_FuncInfo *, int recursive, int depth, EHRegistrationNode *marker);     // looks for a handler
	__declspec(dllimport) __declspec(noreturn) void __stdcall KeBugCheck(unsigned long);
	extern void (__cdecl *data_462710)();               // called for damaged tables

	extern unsigned int data_563a44;                    // number of handles
	extern char data_46238c;                            // the decimal point
	unsigned long *__cdecl function_3250ee();           // address of the system's error
	void __cdecl _dosmaperr(unsigned long);
	long __cdecl _get_osfhandle(int);
	void __cdecl _lock_fhandle(int);
	void __cdecl _unlock_fhandle(int);
	int __stdcall ReadFile(long handle, void *buffer, unsigned long size, unsigned long *done, void *overlapped);
	unsigned long __stdcall SetFilePointer(long handle, long offset, long *high, unsigned long origin);
	int __stdcall FlushFileBuffers(long handle);
	unsigned long __stdcall GetLastError();
	int __cdecl _read_lk(int, void *, unsigned int);
	long __cdecl _lseek_lk(int, long, int);
}

#define FILE_HANDLE(file) (&data_563a60[(file) >> 5][(file) & 0x1f])     // nothing is inlined inside __try
#define IS_CLASS(c, bits) (data_462388 > 1 ? _isctype(c, bits) : (data_462380[c] & (bits)))

// ---- C++ exceptions

typedef int (__cdecl *catch_test)(EHExceptionRecord *, EHRegistrationNode *, void *context, void *dispatcher,
	const _s_FuncInfo *, int depth, EHRegistrationNode *marker, int recursive);
struct s_throw_info { unsigned long attributes; void *destroy; catch_test forward; };

extern "C" int __cdecl __InternalCxxFrameHandler(EHExceptionRecord *record, EHRegistrationNode *node, void *context,
	void *dispatcher, const _s_FuncInfo *info, int depth, EHRegistrationNode *marker, int recursive)
{
	if ((info->magic & 0x1fffffff) != 0x19930520)
		_inconsistency();
	if (record->flags & 0x66)
	{
		if (info->state_count != 0 && depth == 0)
			__FrameUnwindToState(node, dispatcher, info, -1);
	}
	else if (info->try_count != 0)
	{
		if (record->code == 0xe06d7363 && record->magic > 0x19930520)
		{
			catch_test forward = ((const s_throw_info *)record->throw_info)->forward;
			if (forward != 0)
				return forward(record, node, context, dispatcher, info, depth, marker, (unsigned char)recursive);
		}
		function_3271ca(record, node, context, dispatcher, info, recursive, depth, marker);
	}
	return 1;
}

#define TERMINATE_HANDLER (*(void (__cdecl **)())((char *)_getptd() + 0x68))

void __cdecl terminate()
{
	if (TERMINATE_HANDLER != 0)
	{
		__try
		{
			TERMINATE_HANDLER();
		}
		__except (1)
		{
		}
	}
	KeBugCheck(0xc0000144);
}

void __cdecl _inconsistency()
{
	void (__cdecl *handler)() = data_462710;
	if (handler != 0)
	{
		__try
		{
			handler();
		}
		__except (1)
		{
		}
	}
	terminate();
}

// ---- file handles. A function `_name_lk` works on a handle the caller has locked.

extern "C" int __cdecl _read_lk(int file, void *buffer, unsigned int count)
{
	int size = 0;
	unsigned long done;
	char next;
	char *to = (char *)buffer;
	char *from, *end;
	if (count == 0 || (FILE_HANDLE(file)->flags & 2))
		return 0;
	if ((FILE_HANDLE(file)->flags & 0x48) && FILE_HANDLE(file)->peeked != '\n')
	{
		*to++ = FILE_HANDLE(file)->peeked;
		size++;
		count--;
		FILE_HANDLE(file)->peeked = '\n';
	}
	if (!ReadFile(FILE_HANDLE(file)->os_handle, to, count, &done, 0))
	{
		unsigned long error = GetLastError();
		if (error == 5)
		{
			*function_3250e5() = EBADF;
			*function_3250ee() = error;
			return -1;
		}
		if (error == 0x6d)
			return 0;
		_dosmaperr(error);
		return -1;
	}
	size += done;
	if (FILE_HANDLE(file)->flags & 0x80)
	{
		if (done != 0 && *(char *)buffer == '\n')
			FILE_HANDLE(file)->flags |= 4;
		else
			FILE_HANDLE(file)->flags &= ~4;
		from = to = (char *)buffer;
		end = from + size;
		while (from < end)
		{
			if (*from == 0x1a)
			{
				if (!(FILE_HANDLE(file)->flags & 0x40))
					FILE_HANDLE(file)->flags |= 2;
				break;
			}
			else if (*from != '\r')
				*to++ = *from++;
			else if (from < end - 1)
			{
				if (from[1] == '\n')
				{
					from += 2;
					*to++ = '\n';
				}
				else
				{
					from++;
					*to++ = '\r';
				}
			}
			else
			{
				from++;
				if ((!ReadFile(FILE_HANDLE(file)->os_handle, &next, 1, &done, 0) && GetLastError() != 0) || done == 0)
					*to++ = '\r';
				else if (FILE_HANDLE(file)->flags & 0x48)
				{
					if (next == '\n')
						*to++ = '\n';
					else
					{
						*to++ = '\r';
						FILE_HANDLE(file)->peeked = next;
					}
				}
				else if (to == (char *)buffer && next == '\n')
					*to++ = '\n';
				else
				{
					_lseek_lk(file, -1, SEEK_CUR);
					if (next != '\n')
						*to++ = '\r';
				}
			}
		}
		size = to - (char *)buffer;
	}
	return size;
}

extern "C" int __cdecl function_3276e3(int file, void *buffer, unsigned int count)
{
	int result;
	if ((unsigned int)file < data_563a44 && (FILE_HANDLE(file)->flags & 1))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & 1)
				result = _read_lk(file, buffer, count);
			else
			{
				*function_3250e5() = EBADF;
				*function_3250ee() = 0;
				result = -1;
			}
		}
		__finally
		{
			_unlock_fhandle(file);
		}
		return result;
	}
	*function_3250e5() = EBADF;
	*function_3250ee() = 0;
	return -1;
}

extern "C" long __cdecl _lseek_lk(int file, long offset, int origin)
{
	long position;
	unsigned long error;
	long handle = _get_osfhandle(file);
	if (handle == -1)
	{
		*function_3250e5() = EBADF;
		return -1;
	}
	if ((position = SetFilePointer(handle, offset, 0, origin)) == -1)
		error = GetLastError();
	else
		error = 0;
	if (error != 0)
	{
		_dosmaperr(error);
		return -1;
	}
	FILE_HANDLE(file)->flags &= ~2;
	return position;
}

extern "C" long __cdecl function_327800(int file, long offset, int origin)
{
	long result;
	if ((unsigned int)file < data_563a44 && (FILE_HANDLE(file)->flags & 1))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & 1)
				result = _lseek_lk(file, offset, origin);
			else
			{
				*function_3250e5() = EBADF;
				*function_3250ee() = 0;
				result = -1;
			}
		}
		__finally
		{
			_unlock_fhandle(file);
		}
		return result;
	}
	*function_3250e5() = EBADF;
	*function_3250ee() = 0;
	return -1;
}

extern "C" int __cdecl _commit(int file)
{
	int result;
	if ((unsigned int)file < data_563a44 && (FILE_HANDLE(file)->flags & 1))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & 1)
			{
				if (!FlushFileBuffers(_get_osfhandle(file)))
					result = GetLastError();
				else
					result = 0;
				if (result == 0)
					goto done;
				*function_3250ee() = result;
			}
			*function_3250e5() = EBADF;
			result = -1;
done:		;
		}
		__finally
		{
			_unlock_fhandle(file);
		}
		return result;
	}
	*function_3250e5() = EBADF;
	return -1;
}

// ---- the text of floating point numbers

struct s_decimal                  // from _fltout2
{
	int sign;                     // '-' or ' '
	int exponent;                 // the decimal point stands behind so many digits
	int is_number;
	char *digits;
};

extern "C"
{
	int __cdecl function_328d2b(s_double_bits *, const char *);     // text to double
	int __cdecl function_328d58(unsigned long *, const char *);     // text to float
	s_decimal *__cdecl _fltout2(s_double_bits, s_decimal *, char *digits);
	void __cdecl _fptostr(char *to, int count, s_decimal *);        // rounds to `count` digits
}

// puts a decimal point behind the digits
extern "C" void __cdecl _forcdecpt(char *text)
{
	char previous, c;
	if (tolower(*text) != 'e')
	{
		do
			text++;
		while (IS_CLASS(*text, _DIGIT));
	}
	previous = *text;
	*text++ = data_46238c;
	do
	{
		c = *text;
		*text = previous;
		previous = c;
	} while (*text++);
}

// removes zeros at the end of the decimals
extern "C" void __cdecl _cropzeros(char *text)
{
	char *end;
	while (*text && *text != data_46238c)
		text++;
	if (*text++)
	{
		while (*text && *text != 'e' && *text != 'E')
			text++;
		end = text--;
		while (*text == '0')
			text--;
		if (*text == data_46238c)
			text--;
		while ((*++text = *end++) != 0)
			;
	}
}

extern "C" int __cdecl _positive(double *value)
{
	return *value >= 0.0;
}

extern "C" void __cdecl _fassign(int is_double, char *to, char *text)
{
	if (is_double)
	{
		s_double_bits value;
		function_328d2b(&value, text);
		*(s_double_bits *)to = value;
	}
	else
	{
		unsigned long value;
		function_328d58(&value, text);
		*(unsigned long *)to = value;
	}
}

static void __cdecl function_327a60(char *text, int distance)
{
	if (distance != 0)
		memmove(text + distance, text, strlen(text) + 1);
}

// completes the digits in the buffer to d.ddde+ddd; `rounded`: they already begin at the start
static char *__cdecl function_327a83(char *buffer, int precision, int upper_case, s_decimal *number, char in_place)
{
	char *p;
	int exponent;
	if (in_place)
		function_327a60(buffer + (number->sign == '-'), precision > 0);
	p = buffer;
	if (number->sign == '-')
		*p++ = '-';
	if (precision > 0)
	{
		*p = *(p + 1);
		*++p = data_46238c;
	}
	p = strcpy(p + precision + (in_place == 0), "e+000");
	if (upper_case)
		*p = 'E';
	p++;
	if (*number->digits != '0')
	{
		if ((exponent = number->exponent - 1) < 0)
		{
			exponent = -exponent;
			*p = '-';
		}
		p++;
		if (exponent >= 100)
		{
			*p += exponent / 100;
			exponent %= 100;
		}
		p++;
		if (exponent >= 10)
		{
			*p += exponent / 10;
			exponent %= 10;
		}
		*++p += exponent;
	}
	return buffer;
}

extern "C" char *__cdecl _cftoe(s_double_bits *value, char *buffer, int precision, int upper_case)
{
	s_decimal number;
	char digits[24];
	_fltout2(*value, &number, digits);
	_fptostr(buffer + (number.sign == '-') + (precision > 0), precision + 1, &number);
	function_327a83(buffer, precision, upper_case, &number, 0);
	return buffer;
}

static char *__cdecl function_327b8a(char *buffer, int precision, s_decimal *number, char in_place)
{
	char *p;
	int exponent = number->exponent - 1;
	if (in_place && exponent == precision)
	{
		p = buffer + exponent + (number->sign == '-');
		*p++ = '0';
		*p = 0;
	}
	p = buffer;
	if (number->sign == '-')
		*p++ = '-';
	if (number->exponent <= 0)
	{
		function_327a60(p, 1);
		*p++ = '0';
	}
	else
		p += number->exponent;
	if (precision > 0)
	{
		function_327a60(p, 1);
		*p++ = data_46238c;
		if ((exponent = number->exponent) < 0)
		{
			exponent = -exponent;
			if (in_place || precision >= exponent)
				precision = exponent;
			function_327a60(p, precision);
			memset(p, '0', precision);
		}
	}
	return buffer;
}

extern "C" char *__cdecl _cftof(s_double_bits *value, char *buffer, int precision)
{
	s_decimal number;
	char digits[24];
	_fltout2(*value, &number, digits);
	_fptostr(buffer + (number.sign == '-'), number.exponent + precision, &number);
	function_327b8a(buffer, precision, &number, 0);
	return buffer;
}

extern "C" char *__cdecl _cftog(s_double_bits *value, char *buffer, int precision, int upper_case)
{
	s_decimal number;
	char digits[24];
	int magnitude;
	char *p;
	char grown;
	_fltout2(*value, &number, digits);
	magnitude = number.exponent - 1;
	p = buffer + (number.sign == '-');
	_fptostr(p, precision, &number);
	grown = magnitude < number.exponent - 1;
	magnitude = number.exponent - 1;
	if (magnitude < -4 || magnitude >= precision)
		return function_327a83(buffer, precision, upper_case, &number, 1);
	if (grown)
	{
		while (*p++)
			;
		*(p - 2) = 0;
	}
	return function_327b8a(buffer, precision, &number, 1);
}

extern "C" char *__cdecl _cfltcvt(s_double_bits *value, char *buffer, int format, int precision, int upper_case)
{
	if (format == 'e' || format == 'E')
		return _cftoe(value, buffer, precision, upper_case);
	if (format == 'f')
		return _cftof(value, buffer, precision);
	return _cftog(value, buffer, precision, upper_case);
}
