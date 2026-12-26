// C runtime: fatal errors, free, the table of streams with its locks, buffers for the console, character classes,
// opening a stream, and error numbers.
// @flags /O1
#include "crt_lib.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>

#pragma auto_inline(off)

struct s_locked_stream { FILE stream; unsigned char lock[0x1c]; };
struct s_error_number { unsigned long os_error; int error; };

extern "C"
{
	void __cdecl _FF_MSGBANNER();
	void __cdecl _NMSG_WRITE(int);
	void *__cdecl function_2d1529();                    // the process heap
	int __stdcall HeapFree(void *heap, unsigned long flags, void *block);
	__declspec(dllimport) void __stdcall RtlEnterCriticalSection(void *);
	__declspec(dllimport) void __stdcall RtlLeaveCriticalSection(void *);
	int __cdecl __crtInitCritSecAndSpinCount(void *lock, unsigned long spins);
	int __cdecl _mtinitlocknum(int);
	int function_322ab7();                              // flushes every stream

	extern void (__cdecl *data_4620f8)(int);            // leaves the program
	extern int data_563a40;                             // kind of heap; 3: with small blocks (not linked in)
	extern char data_480d04;                            // the caller of exit wants to go on
	extern int data_480d20;                             // changes when a buffer may be left to flush
	extern char *data_480d24[2];                        // buffers of stdout and stderr on the console
	extern int data_480d48;                             // flags every stream begins with
	extern const unsigned short *data_462384;           // classes of wide characters
	extern const s_error_number data_462398[0x2d];
}

#define IN_USE(stream) ((stream)->_flag & (_IOREAD | _IOWRT | _IORW))
#define ANY_BUFFER(stream) ((stream)->_flag & (_IOMYBUF | _IONBF | 0x100))
#define IS_CLASS(c, bits) (data_462388 > 1 ? _isctype(c, bits) : (data_462380[c] & (bits)))
#define LOCK_OF(stream) (((s_locked_stream *)(stream))->lock)
enum { STREAMS = 20, STREAM_LOCKS = 16 };              // streams in the table, number of the lock of the first one

extern "C" void __cdecl _amsg_exit(int message)
{
	_FF_MSGBANNER();
	_NMSG_WRITE(message);
	data_4620f8(255);
}

extern "C" void __cdecl free(void *block)
{
	int handled;
	if (block == 0)
		return;
	if (data_563a40 == 3)
	{
		_lock(4);
		__try
		{
			handled = 0;
		}
		__finally
		{
			_unlock(4);
		}
		if (handled == 0)
			HeapFree(function_2d1529(), 0, block);
	}
	else
		HeapFree(function_2d1529(), 0, block);
}

// ---- the table of streams

extern "C" int __cdecl __initstdio()
{
	int i;
	if (data_563b68 == 0)
		data_563b68 = 512;
	else if (data_563b68 < STREAMS)
		data_563b68 = STREAMS;
	if ((data_563b64 = (FILE **)calloc(data_563b68, sizeof(FILE *))) == 0)
	{
		data_563b68 = STREAMS;
		if ((data_563b64 = (FILE **)calloc(data_563b68, sizeof(FILE *))) == 0)
			return 26;
	}
	for (i = 0; i < STREAMS; i++)
		data_563b64[i] = &_iob[i];
	for (i = 0; i < 3; i++)
		if (file_handle(i)->os_handle == -1 || file_handle(i)->os_handle == 0)
			_iob[i]._file = -1;
	return 0;
}

extern "C" void __cdecl __endstdio()
{
	function_322ab7();
	if (data_480d04)
		_fcloseall();
}

extern "C" void __cdecl function_324da6(FILE *stream)
{
	if (stream >= _iob && stream <= &_iob[STREAMS - 1])
		_lock((stream - _iob) + STREAM_LOCKS);
	else
		RtlEnterCriticalSection(LOCK_OF(stream));
}

extern "C" void __cdecl function_324dd5(int index, void *stream)
{
	if (index < STREAMS)
		_lock(index + STREAM_LOCKS);
	else
		RtlEnterCriticalSection(LOCK_OF(stream));
}

extern "C" void __cdecl function_324df8(FILE *stream)
{
	if (stream >= _iob && stream <= &_iob[STREAMS - 1])
		_unlock((stream - _iob) + STREAM_LOCKS);
	else
		RtlLeaveCriticalSection(LOCK_OF(stream));
}

extern "C" void __cdecl function_324e27(int index, void *stream)
{
	if (index < STREAMS)
		_unlock(index + STREAM_LOCKS);
	else
		RtlLeaveCriticalSection(LOCK_OF(stream));
}

// gives stdout or stderr a buffer for one call of printf, when they are the console
extern "C" int __cdecl _stbuf(FILE *stream)
{
	int index;
	if (!_isatty(stream->_file))
		return 0;
	if (stream == stdout)
		index = 0;
	else if (stream == stderr)
		index = 1;
	else
		return 0;
	data_480d20++;
	if (ANY_BUFFER(stream))
		return 0;
	if (data_480d24[index] == 0 && (data_480d24[index] = (char *)malloc(0x1000)) == 0)
	{
		stream->_ptr = stream->_base = (char *)&stream->_charbuf;
		stream->_cnt = stream->_bufsiz = 2;
	}
	else
	{
		stream->_ptr = stream->_base = data_480d24[index];
		stream->_cnt = stream->_bufsiz = 0x1000;
	}
	stream->_flag |= _IOWRT | 0x100 | 0x1000;
	return 1;
}

extern "C" void __cdecl _ftbuf(int buffered, FILE *stream)
{
	if (buffered)
	{
		if (stream->_flag & 0x1000)
		{
			_flush(stream);
			stream->_flag &= ~(0x100 | 0x1000);
			stream->_bufsiz = 0;
			stream->_base = stream->_ptr = 0;
		}
	}
}

// ---- character classes

extern "C" int __cdecl _ismbcspace(unsigned int c)
{
	if (c > 255)
		return 0;
	return IS_CLASS(c, _SPACE);
}

extern "C" int __cdecl iswctype(wint_t c, wctype_t type)
{
	unsigned short bits;
	if (c != WEOF && c < 256)
		bits = data_462384[c];
	else
		bits = 0;
	return bits & type;
}

extern "C" int __cdecl _isctype(int c, int bits)
{
	if ((unsigned int)(c + 1) <= 256)
		return data_462380[c] & bits;
	return 0;
}

// ---- opening a stream

extern "C" FILE *__cdecl _openfile(const char *name, const char *mode, int sharing, FILE *stream)
{
	int flags = data_480d48;
	int open_flags;
	int commit_given = 0;
	int access_given = 0;
	int go_on, file;
	switch (*mode)
	{
	case 'r':
		open_flags = _O_RDONLY;
		flags |= _IOREAD;
		break;
	case 'w':
		open_flags = _O_WRONLY | _O_CREAT | _O_TRUNC;
		flags |= _IOWRT;
		break;
	case 'a':
		open_flags = _O_WRONLY | _O_CREAT | _O_APPEND;
		flags |= _IOWRT;
		break;
	default:
		return 0;
	}
	go_on = 1;
	while (*++mode && go_on)
	{
		switch (*mode)
		{
		case '+':
			if (open_flags & _O_RDWR)
				go_on = 0;
			else
			{
				open_flags |= _O_RDWR;
				open_flags &= ~_O_WRONLY;
				flags |= _IORW;
				flags &= ~(_IOREAD | _IOWRT);
			}
			break;
		case 'b':
			if (open_flags & (_O_TEXT | _O_BINARY))
				go_on = 0;
			else
				open_flags |= _O_BINARY;
			break;
		case 't':
			if (open_flags & (_O_TEXT | _O_BINARY))
				go_on = 0;
			else
				open_flags |= _O_TEXT;
			break;
		case 'c':
			if (commit_given)
				go_on = 0;
			else
			{
				commit_given = 1;
				flags |= 0x4000;
			}
			break;
		case 'n':
			if (commit_given)
				go_on = 0;
			else
			{
				commit_given = 1;
				flags &= ~0x4000;
			}
			break;
		case 'S':
			if (access_given)
				go_on = 0;
			else
			{
				access_given = 1;
				open_flags |= _O_SEQUENTIAL;
			}
			break;
		case 'R':
			if (access_given)
				go_on = 0;
			else
			{
				access_given = 1;
				open_flags |= _O_RANDOM;
			}
			break;
		case 'T':
			if (open_flags & _O_SHORT_LIVED)
				go_on = 0;
			else
				open_flags |= _O_SHORT_LIVED;
			break;
		case 'D':
			if (open_flags & _O_TEMPORARY)
				go_on = 0;
			else
				open_flags |= _O_TEMPORARY;
			break;
		default:
			go_on = 0;
			break;
		}
	}
	if ((file = _sopen(name, open_flags, sharing, 0644)) < 0)
		return 0;
	data_480d20++;
	stream->_flag = flags;
	stream->_cnt = 0;
	stream->_ptr = 0;
	stream->_base = 0;
	stream->_tmpfname = 0;
	stream->_file = file;
	return stream;
}

// ---- error numbers

extern "C" int *__cdecl function_3250e5()
{
	return &_getptd()->error;
}

extern "C" unsigned long *__cdecl function_3250ee()
{
	return &_getptd()->os_error;
}

extern "C" void __cdecl _dosmaperr(unsigned long os_error)
{
	unsigned int i;
	_getptd()->os_error = os_error;
	for (i = 0; i < 0x2d; i++)
	{
		if (os_error == data_462398[i].os_error)
		{
			_getptd()->error = data_462398[i].error;
			return;
		}
	}
	if (os_error >= 19 && os_error <= 36)
		_getptd()->error = EACCES;
	else if (os_error >= 188 && os_error <= 202)
		_getptd()->error = ENOEXEC;
	else
		_getptd()->error = EINVAL;
}

// ---- finds a free stream and locks it

extern "C" FILE *__cdecl _getstream()
{
	FILE *result = 0;
	int i;
	_lock(1);
	__try
	{
		for (i = 0; i < data_563b68; i++)
		{
			if (data_563b64[i] != 0)
			{
				if (!IN_USE(data_563b64[i]))
				{
					if (i > 2 && i < STREAMS)
						if (!_mtinitlocknum(i + STREAM_LOCKS))
							break;
					function_324dd5(i, data_563b64[i]);
					if (IN_USE(data_563b64[i]))
					{
						function_324e27(i, data_563b64[i]);
						continue;
					}
					result = data_563b64[i];
					break;
				}
			}
			else
			{
				if ((data_563b64[i] = (FILE *)malloc(sizeof(s_locked_stream))) != 0)
				{
					if (!__crtInitCritSecAndSpinCount(LOCK_OF(data_563b64[i]), 4000))
					{
						free(data_563b64[i]);
						data_563b64[i] = 0;
						break;
					}
					RtlEnterCriticalSection(LOCK_OF(data_563b64[i]));
					result = data_563b64[i];
				}
				break;
			}
		}
		if (result != 0)
		{
			result->_cnt = 0;
			result->_flag = 0;
			result->_base = 0;
			result->_ptr = 0;
			result->_tmpfname = 0;
			result->_file = -1;
		}
	}
	__finally
	{
		_unlock(1);
	}
	return result;
}
