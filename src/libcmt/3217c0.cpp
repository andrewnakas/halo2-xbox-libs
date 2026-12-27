// C runtime: upper and lower case, wide strings, random numbers, and the streams: open, close, read, write, position
// and flush. A function `_name_lk` works on a stream the caller has locked; `name` locks it around the call.
// @flags /O1
#include "crt_lib.h"
#include <ctype.h>
#include <errno.h>
#include <time.h>

#pragma intrinsic(memcpy)

extern "C"
{
	void __stdcall get_system_time_3303f3(unsigned __int64 *);     // the system time, in 100 ns since 1601
	int __cdecl _fclose_lk(FILE *);
	size_t __cdecl _fread_lk(void *, size_t, size_t, FILE *);
	size_t __cdecl _fwrite_lk(const void *, size_t, size_t, FILE *);
	int __cdecl _fseek_lk(FILE *, long, int);
	long __cdecl _ftell_lk(FILE *);
	int __cdecl _fflush_lk(FILE *);
	int __cdecl function_322992(int);
}

#define IN_USE(stream) ((stream)->_flag & (_IOREAD | _IOWRT | _IORW))
#define ANY_BUFFER(stream) ((stream)->_flag & (_IOMYBUF | _IONBF | 0x100))
#define IS_CLASS(c, bits) (data_462388 > 1 ? _isctype(c, bits) : (data_462380[c] & (bits)))
#define BIG_BUFFER(stream) ((stream)->_flag & (_IOMYBUF | 0x100))

extern "C" wchar_t __cdecl towlower(wchar_t c)
{
	if (c == WEOF)
		return WEOF;
	if (data_480ce8 == 0)
		return ASCII_LOWER(c);
	if (c < 256 && !iswctype(c, _UPPER))
		return c;
	return c;
}

extern "C" int __cdecl tolower(int c)
{
	return IS_CLASS(c, _UPPER) ? c + 0x20 : c;
}

extern "C" int __cdecl toupper(int c)
{
	return IS_CLASS(c, _LOWER) ? c - 0x20 : c;
}

extern "C" int __cdecl _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments)
{
	FILE stream;
	stream._cnt = count;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = buffer;
	int length = _output(&stream, format, arguments);
	if (buffer != 0)
		putc(0, &stream);
	return length;
}

extern "C" time_t __cdecl time(time_t *result)
{
	unsigned __int64 now;
	get_system_time_3303f3(&now);
	time_t seconds = (time_t)((now - 116444736000000000) / 10000000);
	if (result)
		*result = seconds;
	return seconds;
}

// ---- opening and closing

extern "C" FILE *__cdecl _fsopen(const char *name, const char *mode, int sharing)
{
	FILE *stream, *result;
	if ((stream = _getstream()) == 0)
	{
		*function_3250e5() = EMFILE;
		return 0;
	}
	__try
	{
		result = _openfile(name, mode, sharing, stream);
	}
	__finally
	{
		function_324df8(stream);
	}
	return result;
}

extern "C" FILE *__cdecl fopen(const char *name, const char *mode)
{
	return _fsopen(name, mode, 0x40);
}

extern "C" int __cdecl fscanf(FILE *stream, const char *format, ...)
{
	int result;
	va_list arguments;
	va_start(arguments, format);
	function_324da6(stream);
	__try
	{
		result = _input(stream, (const unsigned char *)format, arguments);
	}
	__finally
	{
		function_324df8(stream);
	}
	return result;
}

extern "C" char *__cdecl fgets(char *text, int count, FILE *file)
{
	char *end = text;
	char *result = text;
	FILE *stream;
	int c;
	if (count <= 0)
		return 0;
	stream = file;
	function_324da6(stream);
	__try
	{
		while (--count)
		{
			if ((c = getc(stream)) == EOF)
			{
				if (end == text)
				{
					result = 0;
					goto done;
				}
				break;
			}
			if ((*end++ = (char)c) == '\n')
				break;
		}
		*end = 0;
done:	;
	}
	__finally
	{
		function_324df8(stream);
	}
	return result;
}

extern "C" int __cdecl _fclose_lk(FILE *stream)
{
	int result = EOF;
	if (IN_USE(stream))
	{
		result = _flush(stream);
		_freebuf(stream);
		if (_close(stream->_file) < 0)
			result = EOF;
		else if (stream->_tmpfname != 0)
		{
			free(stream->_tmpfname);
			stream->_tmpfname = 0;
		}
	}
	stream->_flag = 0;
	return result;
}

extern "C" int __cdecl fclose(FILE *stream)
{
	int result = EOF;
	if (stream->_flag & _IOSTRG)
		stream->_flag = 0;
	else
	{
		function_324da6(stream);
		__try
		{
			result = _fclose_lk(stream);
		}
		__finally
		{
			function_324df8(stream);
		}
	}
	return result;
}

// ---- wide strings

extern "C" wchar_t *__cdecl wcschr(const wchar_t *text, wchar_t c)
{
	while (*text && *text != c)
		text++;
	if (*text == c)
		return (wchar_t *)text;
	return 0;
}

extern "C" int __cdecl wcsncmp(const wchar_t *a, const wchar_t *b, size_t count)
{
	if (!count)
		return 0;
	while (--count && *a && *a == *b)
	{
		a++;
		b++;
	}
	return *a - *b;
}

extern "C" wchar_t *__cdecl wcsstr(const wchar_t *text, const wchar_t *part)
{
	wchar_t *start = (wchar_t *)text;
	wchar_t *a, *b;
	if (!*part)
		return (wchar_t *)text;
	while (*start)
	{
		a = start;
		b = (wchar_t *)part;
		while (*a && *b && !(*a - *b))
			a++, b++;
		if (!*b)
			return start;
		start++;
	}
	return 0;
}

extern "C" int __cdecl _wcsnicmp(const wchar_t *a, const wchar_t *b, size_t count)
{
	wchar_t x, y;
	int result = 0;
	if (count)
	{
		if (data_480ce8 == 0)
		{
			do
			{
				x = ASCII_LOWER(*a);
				y = ASCII_LOWER(*b);
				a++;
				b++;
			} while (--count && x && x == y);
		}
		else
		{
			do
			{
				x = towlower(*a++);
				y = towlower(*b++);
			} while (--count && x && x == y);
		}
		result = x - y;
	}
	return result;
}

int function_321e15(wchar_t c)          // iswspace
{
	return iswctype(c, _SPACE);
}

extern "C" int __cdecl iswalnum(wchar_t c)
{
	return iswctype(c, _ALPHA | _DIGIT);
}

extern "C" wchar_t __cdecl _putwc_lk(wchar_t c, FILE *stream)
{
	if (!(stream->_flag & _IOSTRG))
	{
		if ((stream->_file != -1 ? file_handle(stream->_file) : &data_462500)->flags & 0x80)
		{
			char bytes[5];
			int size = wctomb(bytes, c);
			if (size == -1)
			{
				*function_3250e5() = EILSEQ;
				return WEOF;
			}
			for (int i = 0; i < size; i++)
				if (putc(bytes[i], stream) == EOF)
					return WEOF;
			return c;
		}
	}
	if ((stream->_cnt -= sizeof(wchar_t)) >= 0)
		return *(*(wchar_t **)&stream->_ptr)++ = c;
	return (wchar_t)_flswbuf(c, stream);
}

extern "C" int __cdecl _vsnwprintf(wchar_t *buffer, size_t count, const wchar_t *format, va_list arguments)
{
	FILE stream;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = (char *)buffer;
	stream._cnt = count * sizeof(wchar_t);
	int length = _woutput(&stream, format, arguments);
	putc(0, &stream);
	putc(0, &stream);
	return length;
}

extern "C" void __cdecl srand(unsigned int seed)
{
	_getptd()->random_seed = seed;
}

extern "C" int __cdecl rand()
{
	s_thread_data *thread = _getptd();
	return ((thread->random_seed = thread->random_seed * 214013 + 2531011) >> 16) & 0x7fff;
}

extern "C" wchar_t *__cdecl wcsncat(wchar_t *to, const wchar_t *from, size_t count)
{
	wchar_t *start = to;
	while (*to++)
		;
	to--;
	while (count--)
		if (!(*to++ = *from++))
			return start;
	*to = 0;
	return start;
}

// ---- reading and writing

extern "C" size_t __cdecl _fread_lk(void *buffer, size_t size, size_t count, FILE *stream)
{
	char *data = (char *)buffer;
	unsigned int total, left, buffer_size, part, done;
	int c;
	if ((left = total = size * count) == 0)
		return 0;
	if (ANY_BUFFER(stream))
		buffer_size = stream->_bufsiz;
	else
		buffer_size = 0x1000;
	while (left != 0)
	{
		if (ANY_BUFFER(stream) && stream->_cnt != 0)
		{
			part = left < (unsigned int)stream->_cnt ? left : stream->_cnt;
			memcpy(data, stream->_ptr, part);
			left -= part;
			stream->_cnt -= part;
			stream->_ptr += part;
			data += part;
		}
		else if (left >= buffer_size)
		{
			part = buffer_size ? left - left % buffer_size : left;
			done = function_3276e3(stream->_file, data, part);
			if (done == 0)
			{
				stream->_flag |= _IOEOF;
				return (total - left) / size;
			}
			else if (done == (unsigned int)-1)
			{
				stream->_flag |= _IOERR;
				return (total - left) / size;
			}
			left -= done;
			data += done;
		}
		else
		{
			if ((c = _filbuf(stream)) == EOF)
				return (total - left) / size;
			*data++ = (char)c;
			left--;
			buffer_size = stream->_bufsiz;
		}
	}
	return count;
}

extern "C" size_t __cdecl function_3224dd(void *buffer, size_t size, size_t count, FILE *stream)
{
	size_t result;
	function_324da6(stream);
	__try
	{
		result = _fread_lk(buffer, size, count, stream);
	}
	__finally
	{
		function_324df8(stream);
	}
	return result;
}

extern "C" int __cdecl _fseek_lk(FILE *stream, long offset, int origin)
{
	if (!IN_USE(stream) || (origin != SEEK_SET && origin != SEEK_CUR && origin != SEEK_END))
	{
		*function_3250e5() = EINVAL;
		return -1;
	}
	stream->_flag &= ~_IOEOF;
	if (origin == SEEK_CUR)
	{
		offset += _ftell_lk(stream);
		origin = SEEK_SET;
	}
	_flush(stream);
	if (stream->_flag & _IORW)
		stream->_flag &= ~(_IOWRT | _IOREAD);
	else if ((stream->_flag & _IOREAD) && (stream->_flag & _IOMYBUF) && !(stream->_flag & 0x400))
		stream->_bufsiz = 0x200;
	return function_327800(stream->_file, offset, origin) == -1 ? -1 : 0;
}

extern "C" int __cdecl fseek(FILE *stream, long offset, int origin)
{
	int result;
	function_324da6(stream);
	__try
	{
		result = _fseek_lk(stream, offset, origin);
	}
	__finally
	{
		function_324df8(stream);
	}
	return result;
}

extern "C" long __cdecl _ftell_lk(FILE *stream)
{
	unsigned int offset, buffered;
	long position;
	char *p, *end;
	int file = stream->_file;
	if (stream->_cnt < 0)
		stream->_cnt = 0;
	if ((position = function_327800(file, 0, SEEK_CUR)) < 0)
		return -1;
	if (!BIG_BUFFER(stream))
		return position - stream->_cnt;
	offset = stream->_ptr - stream->_base;
	if (stream->_flag & (_IOWRT | _IOREAD))
	{
		if (file_handle(file)->flags & 0x80)
			for (p = stream->_base; p < stream->_ptr; p++)
				if (*p == '\n')           // two characters in the file
					offset++;
	}
	else if (!(stream->_flag & _IORW))
	{
		*function_3250e5() = EINVAL;
		return -1;
	}
	if (position == 0)
		return offset;
	if (stream->_flag & _IOREAD)
	{
		if (stream->_cnt == 0)
			offset = 0;
		else
		{
			buffered = stream->_cnt + (stream->_ptr - stream->_base);
			if (file_handle(file)->flags & 0x80)
			{
				if (function_327800(file, 0, SEEK_END) == position)
				{
					end = stream->_base + buffered;
					for (p = stream->_base; p < end; p++)
						if (*p == '\n')
							buffered++;
					if (stream->_flag & 0x2000)
						buffered++;
				}
				else
				{
					function_327800(file, position, SEEK_SET);
					if (buffered <= 0x200 && (stream->_flag & _IOMYBUF) && !(stream->_flag & 0x400))
						buffered = 0x200;
					else
						buffered = stream->_bufsiz;
					if (file_handle(file)->flags & 4)
						buffered++;
				}
			}
			position -= buffered;
		}
	}
	return position + offset;
}

extern "C" long __cdecl ftell(FILE *stream)
{
	long result;
	function_324da6(stream);
	__try
	{
		result = _ftell_lk(stream);
	}
	__finally
	{
		function_324df8(stream);
	}
	return result;
}

extern "C" size_t __cdecl _fwrite_lk(const void *buffer, size_t size, size_t count, FILE *stream)
{
	const char *data = (const char *)buffer;
	unsigned int total, left, buffer_size, part, done;
	int c;
	if ((left = total = size * count) == 0)
		return 0;
	if (ANY_BUFFER(stream))
		buffer_size = stream->_bufsiz;
	else
		buffer_size = 0x1000;
	while (left != 0)
	{
		if (BIG_BUFFER(stream) && stream->_cnt != 0)
		{
			part = left < (unsigned int)stream->_cnt ? left : stream->_cnt;
			memcpy(stream->_ptr, data, part);
			left -= part;
			stream->_cnt -= part;
			stream->_ptr += part;
			data += part;
		}
		else if (left >= buffer_size)
		{
			if (BIG_BUFFER(stream) && _flush(stream))
				return (total - left) / size;
			part = buffer_size ? left - left % buffer_size : left;
			done = function_3269c1(stream->_file, data, part);
			if (done == (unsigned int)-1)
			{
				stream->_flag |= _IOERR;
				return (total - left) / size;
			}
			left -= done;
			data += done;
			if (done < part)
			{
				stream->_flag |= _IOERR;
				return (total - left) / size;
			}
		}
		else
		{
			c = *data;
			if (_flsbuf(c, stream) == EOF)
				return (total - left) / size;
			data++;
			left--;
			buffer_size = stream->_bufsiz > 0 ? stream->_bufsiz : 1;
		}
	}
	return count;
}

extern "C" size_t __cdecl function_3228bb(const void *buffer, size_t size, size_t count, FILE *stream)
{
	size_t result;
	function_324da6(stream);
	__try
	{
		result = _fwrite_lk(buffer, size, count, stream);
	}
	__finally
	{
		function_324df8(stream);
	}
	return result;
}

// ---- flushing

extern "C" int __cdecl _flush(FILE *stream)
{
	int result = 0;
	int size;
	if ((stream->_flag & (_IOREAD | _IOWRT)) == _IOWRT && BIG_BUFFER(stream) && (size = stream->_ptr - stream->_base) > 0)
	{
		if (function_3269c1(stream->_file, stream->_base, size) == size)
		{
			if (stream->_flag & _IORW)
				stream->_flag &= ~_IOWRT;
		}
		else
		{
			stream->_flag |= _IOERR;
			result = EOF;
		}
	}
	stream->_ptr = stream->_base;
	stream->_cnt = 0;
	return result;
}

extern "C" int __cdecl _fflush_lk(FILE *stream)
{
	if (_flush(stream) != 0)
		return EOF;
	if (stream->_flag & 0x4000)
		return _commit(stream->_file) ? EOF : 0;
	return 0;
}

// 1: flushes every stream and returns their number; 0: only those written to, returns EOF after a failure
extern "C" int __cdecl function_322992(int which)
{
	int count = 0;
	int result = 0;
	int i;
	_lock(1);
	__try
	{
		for (i = 0; i < data_563b68; i++)
		{
			if (data_563b64[i] != 0 && IN_USE(data_563b64[i]))
			{
				function_324dd5(i, data_563b64[i]);
				__try
				{
					if (IN_USE(data_563b64[i]))
					{
						if (which == 1)
						{
							if (_fflush_lk(data_563b64[i]) != EOF)
								count++;
						}
						else if (which == 0 && (data_563b64[i]->_flag & _IOWRT))
						{
							if (_fflush_lk(data_563b64[i]) == EOF)
								result = EOF;
						}
					}
				}
				__finally
				{
					function_324e27(i, data_563b64[i]);
				}
			}
		}
	}
	__finally
	{
		_unlock(1);
	}
	return which == 1 ? count : result;
}

extern "C" int __cdecl fflush(FILE *stream)
{
	int result;
	if (stream == 0)
		return function_322992(0);
	function_324da6(stream);
	__try
	{
		result = _fflush_lk(stream);
	}
	__finally
	{
		function_324df8(stream);
	}
	return result;
}

int function_322ab7()
{
	return function_322992(1);
}

// ---- the floating point part of printf and scanf, linked in through pointers

extern "C"
{
	void __cdecl _cfltcvt();
	void __cdecl _cropzeros();
	void __cdecl _fassign();
	void __cdecl _forcdecpt();
	void __cdecl _positive();
	void __cdecl _setdefaultprecision();
}

void function_322ac0()
{
	void (__cdecl **functions)() = (void (__cdecl **)())&data_462720;
	functions[0] = _cfltcvt;
	functions[1] = _cropzeros;
	functions[2] = _fassign;
	functions[3] = _forcdecpt;
	functions[4] = _positive;
	functions[5] = _cfltcvt;
}

extern "C" void __cdecl _fpmath(int set_precision)
{
	function_322ac0();
	if (set_precision)
		_setdefaultprecision();
	__asm fnclex
}
