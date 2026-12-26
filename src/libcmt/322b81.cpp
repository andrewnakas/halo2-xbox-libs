// C runtime: vsprintf, construction and destruction of arrays, malloc, the exception class, throwing, and what
// putc does with a full buffer.
// @flags /O1 /GX
#include "crt_lib.h"
#include "crt_exception.h"
#include "crt_eh.h"

#pragma intrinsic(strlen, strcpy)

extern "C"
{
	void *__cdecl _heap_alloc(size_t);
	void *__cdecl _nh_malloc(size_t, int);
	void *__cdecl function_2d1529();                    // the process heap
	void *__stdcall RtlAllocateHeap(void *heap, unsigned long flags, size_t size);
	void __stdcall RaiseException(unsigned long, unsigned long, unsigned long, const unsigned long *);
	extern int data_563a40;                             // kind of heap; 1: the system's
	extern int data_480ed8;                             // malloc calls the new handler as well
	extern int (__cdecl *data_480cdc)(size_t);          // the new handler
}

extern "C" int __cdecl vsprintf(char *buffer, const char *format, va_list arguments)
{
	FILE stream;
	stream._cnt = 0x7fffffff;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = buffer;
	int length = _output(&stream, format, arguments);
	if (buffer != 0)
		putc(0, &stream);
	return length;
}

// ---- arrays of objects

struct s_exception_pointers { EHExceptionRecord *record; void *context; };
extern "C" void *__cdecl _exception_info();

struct __single_inheritance s_element;
typedef void (s_element::*element_function)();      // a constructor or destructor

// a C++ exception out of a destructor that runs because of another one ends the program
__forceinline int array_unwind_filter(s_exception_pointers *pointers)
{
	EHExceptionRecord *record = pointers->record;
	switch (record->code)
	{
	case 0xe06d7363:
		terminate();
	default:
		return 0;
	}
}

void __stdcall unwind_array_322ca3(void *element, unsigned int size, int count, element_function destroy)
{
	__try
	{
		while (--count >= 0)
		{
			element = (char *)element - size;
			((s_element *)element->*destroy)();
		}
	}
	__except (array_unwind_filter((s_exception_pointers *)_exception_info()))
	{
	}
}

void __stdcall destroy_array_322d01(void *element, unsigned int size, int count, element_function destroy)
{
	int complete = 0;
	element = (char *)element + size * count;
	__try
	{
		while (--count >= 0)
		{
			element = (char *)element - size;
			((s_element *)element->*destroy)();
		}
		complete = 1;
	}
	__finally
	{
		if (!complete)
			unwind_array_322ca3(element, size, count, destroy);
	}
}

void __stdcall construct_array_322d61(void *element, unsigned int size, int count, element_function construct,
	element_function destroy)
{
	int i;
	int complete = 0;
	__try
	{
		for (i = 0; i < count; i++)
		{
			((s_element *)element->*construct)();
			element = (char *)element + size;
		}
		complete = 1;
	}
	__finally
	{
		if (!complete)
			unwind_array_322ca3(element, size, i, destroy);
	}
}

// ---- memory

extern "C" void *__cdecl _heap_alloc(size_t size)
{
	if (size == 0)
		size = 1;
	if (data_563a40 != 1)
		size = (size + 15) & ~15;
	return RtlAllocateHeap(function_2d1529(), 0, size);
}

extern "C" void *__cdecl _nh_malloc(size_t size, int call_handler)
{
	void *memory;
	if (size <= 0xffffffe0)
	{
		do
		{
			memory = _heap_alloc(size);
			if (memory != 0 || call_handler == 0)
				return memory;
		} while (_callnewh(size));
	}
	return 0;
}

extern "C" void *__cdecl malloc(size_t size)
{
	return _nh_malloc(size, data_480ed8);
}

extern "C" int __cdecl _callnewh(size_t size)
{
	if (data_480cdc == 0 || data_480cdc(size) == 0)
		return 0;
	return 1;
}

// ---- the base of the library exceptions

exception::exception(const char *const &what)
{
	text = (char *)malloc(strlen(what) + 1);
	if (text != 0)
		strcpy((char *)text, what);
	owns_text = 1;
}

exception::exception(const exception &other)
{
	owns_text = other.owns_text;
	if (owns_text)
	{
		text = (char *)malloc(strlen(other.text) + 1);
		if (text != 0)
			strcpy((char *)text, other.text);
	}
	else
		text = other.text;
}

exception::~exception()
{
	if (owns_text)
		free((void *)text);
}

const char *exception::what() const
{
	if (text != 0)
		return text;
	return "Unknown exception";
}

type_info::~type_info()
{
	_lock(14);
	__try
	{
		if (name != 0)
			free(name);
	}
	__finally
	{
		_unlock(14);
	}
}

extern "C" void __stdcall _CxxThrowException(void *object, const _s__ThrowInfo *info)
{
	static const EHExceptionRecord base = { 0xe06d7363, 1, 0, 0, 3, 0x19930520, 0, 0 };
	EHExceptionRecord record = base;
	record.object = object;
	record.throw_info = info;
	RaiseException(record.code, record.flags, record.count, &record.magic);
}

// ---- putc into a full buffer, or into none

extern "C" int __cdecl _flsbuf(int c, FILE *stream)
{
	int file = stream->_file;
	int size, written;
	if (!(stream->_flag & (_IOWRT | _IORW)) || (stream->_flag & _IOSTRG))
	{
		stream->_flag |= _IOERR;
		return EOF;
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
			return EOF;
		}
	}
	stream->_flag |= _IOWRT;
	stream->_flag &= ~_IOEOF;
	written = size = stream->_cnt = 0;
	if (!(stream->_flag & (_IOMYBUF | _IONBF | 0x100)))
	{
		if (!((stream == stdout || stream == stderr) && _isatty(file)))
			_getbuf(stream);
	}
	if (stream->_flag & (_IOMYBUF | 0x100))
	{
		size = stream->_ptr - stream->_base;
		stream->_ptr = stream->_base + 1;
		stream->_cnt = stream->_bufsiz - 1;
		if (size > 0)
			written = function_3269c1(file, stream->_base, size);
		else if ((file != -1 ? file_handle(file) : &data_462500)->flags & 0x20)
			function_327800(file, 0, SEEK_END);
		*stream->_base = (char)c;
	}
	else
	{
		size = 1;
		written = function_3269c1(file, &c, size);
	}
	if (written != size)
	{
		stream->_flag |= _IOERR;
		return EOF;
	}
	return c & 0xff;
}
