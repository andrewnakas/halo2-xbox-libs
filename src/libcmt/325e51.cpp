// C runtime: filling the buffer of a stream, closing, the data of a thread, one wide character in or out of a stream,
// the table of file handles, writing to a handle, and the numbered locks.
// @flags /O1
#include "crt_lib.h"
#include "crt_thread.h"
#include <errno.h>

// @symbol __tls_array 0x4
// @symbol __tls_index 0x480100

struct s_notification { void *next, *previous; void (__stdcall *routine)(unsigned long); };
struct s_numbered_lock { void *lock; int kind; };      // kind 1: made when the program starts

extern "C"
{
	__declspec(dllimport) void __stdcall KeBugCheck(unsigned long);
	__declspec(dllimport) void __stdcall RtlEnterCriticalSection(void *);
	__declspec(dllimport) void __stdcall RtlLeaveCriticalSection(void *);
	int __cdecl __crtInitCritSecAndSpinCount(void *lock, unsigned long spins);
	unsigned long __stdcall GetCurrentThreadId();
	unsigned long __stdcall GetLastError();
	int __stdcall CloseHandle(long);
	int __stdcall WriteFile(long handle, const void *buffer, unsigned long size, unsigned long *done, void *overlapped);
	void __stdcall XRegisterThreadNotifyRoutine(s_notification *, int add);
	void __stdcall _mtxthreadnotification(unsigned long);

	unsigned long *__cdecl function_3250ee();           // address of the system's error
	void __cdecl _dosmaperr(unsigned long);
	__int64 __cdecl _lseeki64_lk(int, __int64, int);
	long __cdecl _get_osfhandle(int);
	int __cdecl _free_osfhnd(int);
	int __cdecl _lock_fhandle(int);
	void __cdecl _unlock_fhandle(int);
	int __cdecl _close_lk(int);
	int __cdecl _write_lk(int, const void *, unsigned int);
	void __stdcall _freefls(void *);
	int __cdecl _mtinitlocks();
	void __cdecl _mtdeletelocks();
	int __cdecl _mtinitlocknum(int);

	extern unsigned int data_563a44;                    // number of handles
	extern int data_480d20;                             // changes when a buffer may be left to flush
	extern s_thread_state *data_563b60;                 // the data of threads without local storage
	extern unsigned char data_462778[];                 // exceptions and the signals they become
	extern int *data_5637e4;                            // the current multibyte data
	extern s_notification data_480d2c;
	extern s_numbered_lock data_4625e0[36];
	extern unsigned char data_480d50[][0x1c];           // critical sections for those of kind 1
}

__declspec(thread) unsigned long thread_unknown[2];
__declspec(thread) s_thread_state *thread_data;

__forceinline unsigned char current_irql() { __asm movzx eax, byte ptr fs:[0x24] }
__forceinline char *current_thread() { __asm mov eax, fs:[0x28] }

// where the pointer to the data of this thread stands
__forceinline s_thread_state **thread_data_place()
{
	if (current_irql() >= 2)
		KeBugCheck(10);
	if (*(void **)(current_thread() + 0x28) != 0)
		return &thread_data;
	return &data_563b60;
}

__forceinline void begin_thread_data(s_thread_state *thread)
{
	thread->exception_actions = data_462778;
	thread->random_seed = 1;
}

#pragma auto_inline(off)

#define IN_USE(stream) ((stream)->_flag & (_IOREAD | _IOWRT | _IORW))
#define ANY_BUFFER(stream) ((stream)->_flag & (_IOMYBUF | _IONBF | 0x100))
#define FILE_HANDLE(file) (&data_563a60[(file) >> 5][(file) & 0x1f])     // nothing is inlined inside __try
#define FILE_FLAGS(file) (((file) != -1 ? FILE_HANDLE(file) : &data_462500)->flags)
enum { FIRST_SPINS = 4000, BLOCKS = 64, BLOCK_HANDLES = 32 };

extern "C" int __cdecl _filbuf(FILE *stream)
{
	if (!IN_USE(stream) || (stream->_flag & _IOSTRG))
		return EOF;
	if (stream->_flag & _IOWRT)
	{
		stream->_flag |= _IOERR;
		return EOF;
	}
	stream->_flag |= _IOREAD;
	if (!ANY_BUFFER(stream))
		_getbuf(stream);
	else
		stream->_ptr = stream->_base;
	stream->_cnt = function_3276e3(stream->_file, stream->_base, stream->_bufsiz);
	if (stream->_cnt == 0 || stream->_cnt == -1)
	{
		stream->_flag |= stream->_cnt ? _IOERR : _IOEOF;
		stream->_cnt = 0;
		return EOF;
	}
	if (!(stream->_flag & (_IOWRT | _IORW)) && (FILE_FLAGS(stream->_file) & 0x82) == 0x82)
		stream->_flag |= 0x2000;
	if (stream->_bufsiz == 0x200 && (stream->_flag & _IOMYBUF) && !(stream->_flag & 0x400))
		stream->_bufsiz = 0x1000;
	stream->_cnt--;
	return *(unsigned char *)stream->_ptr++;
}

// ---- closing

extern "C" int __cdecl _close_lk(int file)
{
	unsigned long os_error;
	if (_get_osfhandle(file) == -1
		|| ((file == 1 || file == 2) && _get_osfhandle(1) == _get_osfhandle(2))
		|| CloseHandle(_get_osfhandle(file)))
		os_error = 0;
	else
		os_error = GetLastError();
	_free_osfhnd(file);
	FILE_HANDLE(file)->flags = 0;
	if (os_error)
	{
		_dosmaperr(os_error);
		return -1;
	}
	return 0;
}

extern "C" int __cdecl _close(int file)
{
	int result;
	if ((unsigned int)file < data_563a44 && (FILE_HANDLE(file)->flags & 1))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & 1)
				result = _close_lk(file);
			else
			{
				*function_3250e5() = EBADF;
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

extern "C" void __cdecl _freebuf(FILE *stream)
{
	if (IN_USE(stream) && (stream->_flag & _IOMYBUF))
	{
		free(stream->_base);
		stream->_flag &= ~(_IOMYBUF | 0x400);
		stream->_base = stream->_ptr = 0;
		stream->_cnt = 0;
	}
}

// ---- the data of a thread

extern "C" s_thread_data *__cdecl _getptd()
{
	s_thread_state **place = thread_data_place();
	s_thread_state *thread = *place;
	if (thread == 0)
	{
		if ((thread = (s_thread_state *)calloc(1, sizeof(s_thread_state))) != 0)
		{
			*place = thread;
			begin_thread_data(thread);
			thread->id = GetCurrentThreadId();
			thread->handle = -1;
		}
		else
			_amsg_exit(16);
	}
	return (s_thread_data *)thread;
}

extern "C" void __stdcall _freefls(void *data)
{
	s_thread_state *thread = (s_thread_state *)data;
	int *multibyte_data;
	if (thread != 0)
	{
		if (thread->buffer_24)
			free(thread->buffer_24);
		if (thread->buffer_2c)
			free(thread->buffer_2c);
		if (thread->buffer_34)
			free(thread->buffer_34);
		if (thread->buffer_3c)
			free(thread->buffer_3c);
		if (thread->buffer_44)
			free(thread->buffer_44);
		if (thread->buffer_48)
			free(thread->buffer_48);
		if (thread->exception_actions != data_462778)
			free(thread->exception_actions);
		_lock(13);
		__try
		{
			multibyte_data = thread->multibyte_data;
			if (multibyte_data != 0 && --*multibyte_data == 0 && multibyte_data != data_5637e4)
				free(multibyte_data);
		}
		__finally
		{
			_unlock(13);
		}
		free(thread);
	}
}

extern "C" void __cdecl _freeptd(s_thread_data *thread)
{
	s_thread_state **place = thread_data_place();
	if (thread == 0)
		thread = (s_thread_data *)*place;
	_freefls(thread);
	*place = 0;
}

extern "C" int __cdecl _mtinit()
{
	s_thread_state *thread;
	if (!_mtinitlocks())
	{
		_mtdeletelocks();
		return 0;
	}
	thread = (s_thread_state *)calloc(1, sizeof(s_thread_state));
	thread_data = thread;
	if (thread == 0)
		begin_thread_data(thread);
	thread->id = GetCurrentThreadId();
	thread->handle = -1;
	data_480d2c.routine = _mtxthreadnotification;
	XRegisterThreadNotifyRoutine(&data_480d2c, 1);
	return 0;
}

// ---- characters

extern "C" int __cdecl mbtowc(wchar_t *to, const char *from, size_t count)
{
	if (from == 0 || count == 0)
		return 0;
	if (*from == 0)
	{
		if (to != 0)
			*to = 0;
		return 0;
	}
	if (to != 0)
		*to = (unsigned char)*from;
	return 1;
}

extern "C" int __cdecl _ungetc_lk(int c, FILE *stream)
{
	if (c == EOF || !((stream->_flag & _IOREAD) || ((stream->_flag & _IORW) && !(stream->_flag & _IOWRT))))
		return EOF;
	if (stream->_base == 0)
		_getbuf(stream);
	if (stream->_ptr == stream->_base)
	{
		if (stream->_cnt)
			return EOF;
		stream->_ptr++;
	}
	if (stream->_flag & _IOSTRG)
	{
		if (*--stream->_ptr != (char)c)
		{
			++stream->_ptr;
			return EOF;
		}
	}
	else
		*--stream->_ptr = (char)c;
	stream->_cnt++;
	stream->_flag &= ~_IOEOF;
	stream->_flag |= _IOREAD;
	return c & 0xff;
}

extern "C" int __cdecl _ioinit()
{
	s_file_handle *handle;
	int i;
	if ((handle = (s_file_handle *)malloc(BLOCK_HANDLES * sizeof(s_file_handle))) == 0)
		return -1;
	data_563a60[0] = handle;
	data_563a44 = BLOCK_HANDLES;
	for (; handle < data_563a60[0] + BLOCK_HANDLES; handle++)
	{
		handle->flags = 0;
		handle->os_handle = -1;
		handle->peeked = '\n';
		handle->lock_ready = 0;
	}
	for (i = 0; i < 3; i++)
	{
		handle = data_563a60[0] + i;
		handle->flags = 0x81;
		handle->flags |= 0x40;
	}
	return 0;
}

extern "C" int __cdecl _flswbuf(int c, FILE *stream)
{
	int file = stream->_file;
	int size, written;
	if (!(stream->_flag & (_IOWRT | _IORW)) || (stream->_flag & _IOSTRG))
	{
		stream->_flag |= _IOERR;
		return WEOF;
	}
	if (stream->_flag & _IOREAD)
	{
		stream->_cnt = 0;
		if (stream->_flag & _IOEOF)
		{
			stream->_ptr = stream->_base;
			stream->_flag &= ~_IOREAD;
		}
		else
		{
			stream->_flag |= _IOERR;
			return WEOF;
		}
	}
	stream->_flag |= _IOWRT;
	stream->_flag &= ~_IOEOF;
	written = size = stream->_cnt = 0;
	if (!ANY_BUFFER(stream))
	{
		if (!((stream == stdout || stream == stderr) && _isatty(file)))
			_getbuf(stream);
	}
	if (stream->_flag & (_IOMYBUF | 0x100))
	{
		size = stream->_ptr - stream->_base;
		stream->_ptr = stream->_base + sizeof(wchar_t);
		stream->_cnt = stream->_bufsiz - sizeof(wchar_t);
		if (size > 0)
			written = function_3269c1(file, stream->_base, size);
		else if (FILE_FLAGS(file) & 0x20)
			function_327800(file, 0, SEEK_END);
		*(wchar_t *)stream->_base = (wchar_t)c;
	}
	else
	{
		wchar_t text[2];
		text[0] = (wchar_t)c;
		size = sizeof(wchar_t);
		written = function_3269c1(file, text, size);
	}
	if (written != size)
	{
		stream->_flag |= _IOERR;
		return WEOF;
	}
	return c & 0xffff;
}

extern "C" int __cdecl wctomb(char *to, wchar_t c)
{
	if (to == 0)
		return 0;
	if (c > 255)
	{
		*function_3250e5() = EILSEQ;
		return -1;
	}
	*to = (char)c;
	return 1;
}

extern "C" void __cdecl _getbuf(FILE *stream)
{
	data_480d20++;
	if ((stream->_base = (char *)malloc(0x1000)) != 0)
	{
		stream->_flag |= _IOMYBUF;
		stream->_bufsiz = 0x1000;
	}
	else
	{
		stream->_flag |= _IONBF;
		stream->_base = (char *)&stream->_charbuf;
		stream->_bufsiz = 2;
	}
	stream->_ptr = stream->_base;
	stream->_cnt = 0;
}

// ---- the table of file handles

extern "C" int __cdecl _set_osfhnd(int file, long os_handle)
{
	if ((unsigned int)file < data_563a44 && FILE_HANDLE(file)->os_handle == -1)
	{
		FILE_HANDLE(file)->os_handle = os_handle;
		return 0;
	}
	*function_3250e5() = EBADF;
	*function_3250ee() = 0;
	return -1;
}

extern "C" int __cdecl _free_osfhnd(int file)
{
	if ((unsigned int)file < data_563a44 && (FILE_HANDLE(file)->flags & 1) && FILE_HANDLE(file)->os_handle != -1)
	{
		FILE_HANDLE(file)->os_handle = -1;
		return 0;
	}
	*function_3250e5() = EBADF;
	*function_3250ee() = 0;
	return -1;
}

extern "C" long __cdecl _get_osfhandle(int file)
{
	if ((unsigned int)file < data_563a44 && (FILE_HANDLE(file)->flags & 1))
		return FILE_HANDLE(file)->os_handle;
	*function_3250e5() = EBADF;
	*function_3250ee() = 0;
	return -1;
}

extern "C" int __cdecl _lock_fhandle(int file)
{
	s_file_handle *handle = FILE_HANDLE(file);
	if (handle->lock_ready == 0)
	{
		_lock(10);
		__try
		{
			if (handle->lock_ready == 0)
			{
				if (!__crtInitCritSecAndSpinCount(handle->lock, FIRST_SPINS))
					return 0;
				handle->lock_ready++;
			}
		}
		__finally
		{
			_unlock(10);
		}
	}
	RtlEnterCriticalSection(FILE_HANDLE(file)->lock);
	return 1;
}

extern "C" void __cdecl _unlock_fhandle(int file)
{
	RtlLeaveCriticalSection(FILE_HANDLE(file)->lock);
}

// finds a free handle and locks it
extern "C" int __cdecl _alloc_osfhnd()
{
	int result = -1;
	int i;
	s_file_handle *handle;
	if (!_mtinitlocknum(11))
		return -1;
	_lock(11);
	__try
	{
		for (i = 0; i < BLOCKS; i++)
		{
			if (data_563a60[i] != 0)
			{
				for (handle = data_563a60[i]; handle < data_563a60[i] + BLOCK_HANDLES; handle++)
				{
					if (!(handle->flags & 1))
					{
						if (handle->lock_ready == 0)
						{
							_lock(10);
							__try
							{
								if (handle->lock_ready == 0)
								{
									if (!__crtInitCritSecAndSpinCount(handle->lock, FIRST_SPINS))
										return -1;
									handle->lock_ready++;
								}
							}
							__finally
							{
								_unlock(10);
							}
						}
						RtlEnterCriticalSection(handle->lock);
						if (handle->flags & 1)
						{
							RtlLeaveCriticalSection(handle->lock);
							continue;
						}
						handle->os_handle = -1;
						result = i * BLOCK_HANDLES + (handle - data_563a60[i]);
						break;
					}
				}
				if (result != -1)
					break;
			}
			else
			{
				if ((handle = (s_file_handle *)malloc(BLOCK_HANDLES * sizeof(s_file_handle))) != 0)
				{
					data_563a60[i] = handle;
					data_563a44 += BLOCK_HANDLES;
					for (; handle < data_563a60[i] + BLOCK_HANDLES; handle++)
					{
						handle->flags = 0;
						handle->os_handle = -1;
						handle->peeked = '\n';
						handle->lock_ready = 0;
					}
					result = i * BLOCK_HANDLES;
					if (!_lock_fhandle(result))
						result = -1;
				}
				break;
			}
		}
	}
	__finally
	{
		_unlock(11);
	}
	return result;
}

// ---- writing to a handle

extern "C" int __cdecl _write_lk(int file, const void *buffer, unsigned int count)
{
	int total = 0;                 // bytes that reached the file
	int newlines = 0;              // characters added
	unsigned long os_error;
	unsigned long written;
	const char *from;
	char *to;
	int size;
	char c;
	char text[1028];
	if (count == 0)
		return 0;
	if (FILE_HANDLE(file)->flags & 0x20)
		_lseeki64_lk(file, 0, SEEK_END);
	if (FILE_HANDLE(file)->flags & 0x80)
	{
		from = (const char *)buffer;
		os_error = 0;
		while ((unsigned int)(from - (const char *)buffer) < count)
		{
			to = text;
			size = 0;
			while (size < 1024 && (unsigned int)(from - (const char *)buffer) < count)
			{
				c = *from++;
				if (c == '\n')
				{
					newlines++;
					*to++ = '\r';
					size++;
				}
				*to++ = c;
				size++;
			}
			if (WriteFile(FILE_HANDLE(file)->os_handle, text, to - text, &written, 0))
			{
				total += written;
				if ((int)written < to - text)
					break;
			}
			else
			{
				os_error = GetLastError();
				break;
			}
		}
	}
	else
	{
		if (WriteFile(FILE_HANDLE(file)->os_handle, buffer, count, &written, 0))
		{
			os_error = 0;
			total = written;
		}
		else
			os_error = GetLastError();
	}
	if (total == 0)
	{
		if (os_error != 0)
		{
			if (os_error == 5)
			{
				*function_3250e5() = EBADF;
				*function_3250ee() = os_error;
			}
			else
				_dosmaperr(os_error);
			return -1;
		}
		if ((FILE_HANDLE(file)->flags & 0x40) && *(const char *)buffer == 0x1a)
			return 0;
		*function_3250e5() = ENOSPC;
		*function_3250ee() = 0;
		return -1;
	}
	return total - newlines;
}

extern "C" int __cdecl function_3269c1(int file, const void *buffer, unsigned int count)
{
	int result;
	if ((unsigned int)file < data_563a44 && (FILE_HANDLE(file)->flags & 1))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & 1)
				result = _write_lk(file, buffer, count);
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

// ---- numbered locks

extern "C" int __cdecl _mtinitlocks()
{
	int i;
	unsigned char (*next)[0x1c];
	for (i = 0, next = data_480d50; i < 36; i++)
	{
		if (data_4625e0[i].kind == 1)
		{
			data_4625e0[i].lock = next++;
			if (!__crtInitCritSecAndSpinCount(data_4625e0[i].lock, FIRST_SPINS))
			{
				data_4625e0[i].lock = 0;
				return 0;
			}
		}
	}
	return 1;
}

extern "C" void __cdecl _mtdeletelocks()
{
	int i;
	for (i = 0; i < 36; i++)
	{
		if (data_4625e0[i].lock != 0 && data_4625e0[i].kind != 1)
		{
			free(data_4625e0[i].lock);
			data_4625e0[i].lock = 0;
		}
	}
}

extern "C" void __cdecl _unlock(int number)
{
	RtlLeaveCriticalSection(data_4625e0[number].lock);
}

extern "C" int __cdecl _mtinitlocknum(int number)
{
	void *lock;
	if (data_4625e0[number].lock != 0)
		return 1;
	if ((lock = malloc(0x1c)) == 0)
	{
		*function_3250e5() = ENOMEM;
		return 0;
	}
	_lock(10);
	__try
	{
		if (data_4625e0[number].lock == 0)
		{
			if (!__crtInitCritSecAndSpinCount(lock, FIRST_SPINS))
			{
				free(lock);
				*function_3250e5() = ENOMEM;
				return 0;
			}
			data_4625e0[number].lock = lock;
		}
		else
			free(lock);
	}
	__finally
	{
		_unlock(10);
	}
	return 1;
}

extern "C" void __cdecl _lock(int number)
{
	if (data_4625e0[number].lock == 0)
		if (!_mtinitlocknum(number))
			_amsg_exit(17);
	RtlEnterCriticalSection(data_4625e0[number].lock);
}
