// C runtime: the filter for exceptions nobody handled, the messages of fatal errors, calloc, the opening of files, and
// the critical sections of the library.
// @flags /O1
#include "crt_lib.h"
#include "crt_eh.h"
#include <ctype.h>
#include <errno.h>
#include <excpt.h>
#include <fcntl.h>
#include <sys/stat.h>

#define FILE_HANDLE(file) (&data_563a60[(file) >> 5][(file) & 0x1f])     // nothing is inlined inside __try
#define IS_CLASS(c, bits) (data_462388 > 1 ? _isctype(c, bits) : (data_462380[c] & (bits)))

struct _EXCEPTION_POINTERS { EHExceptionRecord *record; void *context; };
typedef long (__stdcall *exception_filter)(_EXCEPTION_POINTERS *);

struct s_runtime_message { unsigned int number; const char *text; };

extern "C"
{
	exception_filter __stdcall SetUnhandledExceptionFilter(exception_filter);
	void __stdcall OutputDebugStringA(const char *);
	void __stdcall SetLastError(unsigned long);
	unsigned long __stdcall GetLastError();
	long __stdcall CreateFileA(const char *name, unsigned long access, unsigned long share, void *security,
		unsigned long creation, unsigned long attributes, void *pattern);
	void *__stdcall RtlAllocateHeap(void *heap, unsigned long flags, size_t size);
	__declspec(dllimport) void __stdcall RtlInitializeCriticalSection(void *);
	void *__cdecl function_2d1529();                    // the process heap
	unsigned long *__cdecl function_3250ee();           // address of the system's error
	void __cdecl _dosmaperr(unsigned long);
	int __cdecl _alloc_osfhnd();
	int __cdecl _set_osfhnd(int, long);
	void __cdecl _unlock_fhandle(int);
	int __cdecl _read_lk(int, void *, unsigned int);
	long __cdecl _lseek_lk(int, long, int);
	int __cdecl _chsize_lk(int, long);
	int __cdecl _close_lk(int);

	extern exception_filter data_480edc;                // the filter that was set before ours
	extern s_runtime_message data_462800[19];
	extern void (__cdecl *data_480ee0)();               // called between the lines of a message
	extern int data_563a40;                             // kind of heap
	extern int data_480ed8;                             // calloc calls the new handler as well
	extern unsigned int data_563a44;                    // number of handles
	extern int data_480eec;                             // files are opened as text or binary
	extern int data_480d00;                             // permissions a new file does not get
	extern int (__stdcall *data_480ee4)(void *lock, unsigned long spin_count);
}

int __cdecl _ValidateExecute(int (__stdcall *)());

// ---- exceptions nobody handled

long __stdcall __CxxUnhandledExceptionFilter(_EXCEPTION_POINTERS *pointers)
{
	EHExceptionRecord *record = pointers->record;
	if (record->code == 0xe06d7363 && record->count == 3 && record->magic == 0x19930520)
		terminate();
	if (data_480edc != 0 && _ValidateExecute((int (__stdcall *)())data_480edc))
		return data_480edc(pointers);
	return 0;
}

int __cdecl function_328156()
{
	data_480edc = SetUnhandledExceptionFilter(__CxxUnhandledExceptionFilter);
	return 0;
}

void __cdecl function_328168()
{
	SetUnhandledExceptionFilter(data_480edc);
}

extern "C" int __cdecl _isatty(int file)
{
	if ((unsigned int)file >= data_563a44)
		return 0;
	return (char)FILE_HANDLE(file)->flags & 0x40;
}

// ---- messages of fatal errors

extern "C" void __cdecl _NMSG_WRITE(unsigned int number)
{
	unsigned int i;
	for (i = 0; i < 19; i++)
		if (number == data_462800[i].number)
			break;
	if (number == data_462800[i].number)
		OutputDebugStringA(data_462800[i].text);
}

extern "C" void __cdecl _FF_MSGBANNER()
{
	_NMSG_WRITE(252);
	if (data_480ee0 != 0)
		data_480ee0();
	_NMSG_WRITE(255);
}

extern "C" void *__cdecl calloc(size_t count, size_t size)
{
	void *memory;
	size *= count;
	if (size == 0)
		size = 1;
	do
	{
		memory = 0;
		if (size <= 0xffffffe0)
		{
			if (data_563a40 == 3)
				size = (size + 15) & ~15;
			memory = RtlAllocateHeap(function_2d1529(), 8, size);
		}
		if (memory != 0 || data_480ed8 == 0)
			return memory;
	} while (_callnewh(size));
	return 0;
}

extern "C" int __cdecl _fcloseall()
{
	int count = 0;
	int i;
	_lock(1);
	__try
	{
		for (i = 3; i < data_563b68; i++)
		{
			if (data_563b64[i] != 0)
			{
				if (data_563b64[i]->_flag & (_IOREAD | _IOWRT | _IORW))
				{
					if (fclose(data_563b64[i]) != EOF)
						count++;
				}
				if (i >= 20)
				{
					free(data_563b64[i]);
					data_563b64[i] = 0;
				}
			}
		}
	}
	__finally
	{
		_unlock(1);
	}
	return count;
}

// ---- opening files

// leaves the new handle locked; *opened tells whether there is one
static int __cdecl function_328354(int *opened, int *result, const char *name, int flags, int sharing, int mode)
{
	unsigned long access, share, creation, attributes;
	long position, handle;
	int file;
	char last;
	unsigned char kind = 0;
	if (!(flags & _O_BINARY))
	{
		bool text = (flags & _O_TEXT) || data_480eec != _O_BINARY;
		if (text)
			kind = 0x80;
	}
	switch (flags & (_O_WRONLY | _O_RDWR))
	{
	case 0:
		access = 0x80000000;
		break;
	case _O_WRONLY:
		access = 0x40000000;
		break;
	case _O_RDWR:
		access = 0xc0000000;
		break;
	default:
		*function_3250e5() = EINVAL;
		*function_3250ee() = 0;
		return -1;
	}
	switch (sharing)
	{
	case 0x10:
		share = 0;
		break;
	case 0x20:
		share = 1;
		break;
	case 0x30:
		share = 2;
		break;
	case 0x40:
		share = 3;
		break;
	default:
		*function_3250e5() = EINVAL;
		*function_3250ee() = 0;
		return -1;
	}
	switch (flags & (_O_CREAT | _O_TRUNC | _O_EXCL))
	{
	case 0:
	case _O_EXCL:
		creation = 3;
		break;
	case _O_CREAT:
		creation = 4;
		break;
	case _O_CREAT | _O_EXCL:
	case _O_CREAT | _O_TRUNC | _O_EXCL:
		creation = 1;
		break;
	case _O_TRUNC:
	case _O_TRUNC | _O_EXCL:
		creation = 5;
		break;
	case _O_CREAT | _O_TRUNC:
		creation = 2;
		break;
	default:
		*function_3250e5() = EINVAL;
		*function_3250ee() = 0;
		return -1;
	}
	attributes = 0x80;
	if (flags & _O_CREAT)
	{
		if (!(mode & ~data_480d00 & _S_IWRITE))
			attributes = 1;            // can only be read
	}
	if (flags & _O_TEMPORARY)
	{
		access |= 0x10000;
		attributes |= 0x4000000;
		share |= 4;
	}
	if (flags & _O_SHORT_LIVED)
		attributes |= 0x100;
	if (flags & _O_SEQUENTIAL)
		attributes |= 0x8000000;
	else if (flags & _O_RANDOM)
		attributes |= 0x10000000;
	if ((file = _alloc_osfhnd()) == -1)
	{
		*function_3250e5() = EMFILE;
		*function_3250ee() = 0;
		return -1;
	}
	*opened = 1;
	*result = file;
	if ((handle = CreateFileA(name, access, share, 0, creation, attributes, 0)) == -1)
	{
		unsigned long error = GetLastError();
		_dosmaperr(error);
		return -1;
	}
	_set_osfhnd(file, handle);
	kind |= 1;
	FILE_HANDLE(file)->flags = kind;
	if (!(kind & 0x48) && (kind & 0x80) && (flags & _O_RDWR))
	{
		// a text may end with the character 0x1a: it is cut off, so that something can be appended
		if ((position = _lseek_lk(file, -1, SEEK_END)) == -1)
		{
			if (*function_3250ee() != 0x83)
			{
				_close_lk(file);
				return -1;
			}
		}
		else
		{
			last = 0;
			if (_read_lk(file, &last, 1) == 0 && last == 0x1a)
			{
				if (_chsize_lk(file, position) == -1)
				{
					_close_lk(file);
					return -1;
				}
			}
			if (_lseek_lk(file, 0, SEEK_SET) == -1)
			{
				_close_lk(file);
				return -1;
			}
		}
	}
	if (!(kind & 0x48) && (flags & _O_APPEND))
		FILE_HANDLE(file)->flags |= 0x20;
	return file;
}

extern "C" int __cdecl _sopen(const char *name, int flags, int sharing, int mode)
{
	int opened = 0;
	int file;
	int result;
	__try
	{
		result = function_328354(&opened, &file, name, flags, sharing, mode);
	}
	__finally
	{
		if (opened)
			_unlock_fhandle(file);
	}
	return result;
}

// ---- critical sections

static int __stdcall function_32863f(void *lock, unsigned long)
{
	RtlInitializeCriticalSection(lock);
	return 1;
}

extern "C" int __cdecl __crtInitCritSecAndSpinCount(void *lock, unsigned long spin_count)
{
	unsigned long code;
	int result;
	if (data_480ee4 == 0)
		data_480ee4 = function_32863f;
	__try
	{
		result = data_480ee4(lock, spin_count);
	}
	__except (code = _exception_code(), 1)
	{
		if (code == 0xc0000017)
			SetLastError(8);
		result = 0;
	}
	return result;
}

extern "C" int __cdecl isspace(int c)
{
	return IS_CLASS(c, _SPACE);
}
