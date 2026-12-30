// C++ exceptions as objects: std::bad_alloc, the class `exception`, type_info, throwing, and arrays of objects whose constructors
// or destructors throw. Begin with _CxxThrowException, at the end. What happens after it is in frame_handler.cpp. As in the
// original an exception object that found no memory for its text cannot be copied: its copy constructor then reads from address
// 0.
// @flags /O1 /GX
#include "crt_lib.h"
#include "crt_exception.h"
#include "crt_eh.h"
#include <excpt.h>

#pragma intrinsic(strlen, strcpy)

// ---- what operator new throws

// @symbol ??_7bad_alloc@std@@6B@ 0x4155b4
// @symbol ??1bad_alloc@std@@UAE@XZ 0x3202df
// @symbol ??_Gbad_alloc@std@@UAEPAXI@Z 0x3202ea
// @symbol ??0bad_alloc@std@@QAE@ABV01@@Z 0x320306
// @symbol ?no_memory@?1??_Nomemory@std@@YAXXZ@4Vbad_alloc@2@B 0x480c80
// @symbol ?$S1@?1??_Nomemory@std@@YAXXZ@4IA 0x480c8c
// @symbol _$E2 0x379bfa
namespace std
{
	class bad_alloc : public exception
	{
	public:
		bad_alloc(const char *text = "bad allocation") : exception(text) {}
		virtual ~bad_alloc() {}
	};

	// Throws a std::bad_alloc: a copy of the one that is made at the first call. Does not return.
	void __cdecl _Nomemory()
	{
		static const bad_alloc no_memory;
		throw no_memory;
	}
}

// ---- arrays of objects. The compiler calls these functions for arrays whose elements have constructors or destructors

struct __single_inheritance s_element;              // of any class; the keyword makes a pointer to a member function a plain address
typedef void (s_element::*element_function)();      // a constructor or destructor

// Destroys the `count` elements in front of `element`, the last one first. Both go down with each one, so that they say what is left if
// a destructor throws. A macro, because from inside of a __try block an inline function would be called.
#define DESTROY_ELEMENTS(element, size, count, destroy) \
	while (--count >= 0) \
	{ \
		element = (char *)element - size; \
		((s_element *)element->*destroy)(); \
	}

// Ends the program if a destructor that runs because of an exception throws a C++ exception itself. Any other goes on its way. A filter
// of __except.
__forceinline int array_unwind_filter(_EXCEPTION_POINTERS *pointers)
{
	EHExceptionRecord *record = pointers->record;
	switch ((int)record->code)
	{
	case k_cxx_exception:
		terminate();
	default:
		return EXCEPTION_CONTINUE_SEARCH;
	}
}

// Destroys the `count` elements in front of `element`, the last one first, because an exception has interrupted the work on an
// array. If a destructor throws a C++ exception, the program ends. `size` is that of an element, in bytes.
// @retail 0x322ca3
void __stdcall unwind_array(void *element, unsigned int size, int count, element_function destroy)
{
	__try
	{
		DESTROY_ELEMENTS(element, size, count, destroy);
	}
	__except (array_unwind_filter((_EXCEPTION_POINTERS *)_exception_info()))
	{
	}
}

// Destroys the elements of an array, the last one first. If a destructor throws, unwind_array still destroys the others, before the
// exception goes on its way. `element` is the first one.
// @retail 0x322d01
void __stdcall destroy_array(void *element, unsigned int size, int count, element_function destroy)
{
	int complete = 0;
	element = (char *)element + size * count;
	__try
	{
		DESTROY_ELEMENTS(element, size, count, destroy);
		complete = 1;
	}
	__finally
	{
		if (!complete)
			unwind_array(element, size, count, destroy);
	}
}

// Constructs the elements of an array. If a constructor throws, unwind_array destroys those that are complete, before the exception
// goes on its way. `element` is the first one.
// @retail 0x322d61
void __stdcall construct_array(void *element, unsigned int size, int count, element_function construct,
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
			unwind_array(element, size, i, destroy);
	}
}

// ---- the class that every exception of the library comes from

// Keeps a copy of the text. If there is no memory for the copy, what() returns "Unknown exception".
exception::exception(const char *const &what) throw()
{
	text = (char *)malloc(strlen(what) + 1);
	if (text != 0)
		strcpy((char *)text, what);
	owns_text = 1;
}

// Takes a copy of the text if the other object owns its text, else the same text. An object that had no memory for its text
// counts as the owner too: see the first lines of this file.
exception::exception(const exception &other) throw()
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

// Frees the text if the object owns it.
exception::~exception() throw()
{
	if (owns_text)
		free((void *)text);
}

// Returns the text of the exception, or "Unknown exception" if it has none.
const char *exception::what() const throw()
{
	if (text != 0)
		return text;
	return "Unknown exception";
}

// Frees the readable name, if it was ever made.
type_info::~type_info()
{
	_lock(k_lock_type_names);
	__try
	{
		if (name != 0)
			free(name);
	}
	__finally
	{
		_unlock(k_lock_type_names);
	}
}

// ---- throwing

struct _s__ThrowInfo;             // what the compiler writes for each `throw`; its members are in s_throw_info, see frame_handler.cpp

// Throws a C++ exception: hands the object and its description to the system, which asks the handler frames. `throw;` passes null for
// both. Does not return.
// @retail 0x322f78
extern "C" void __stdcall _CxxThrowException(void *object, const _s__ThrowInfo *info)
{
	static const EHExceptionRecord base = { k_cxx_exception, EXCEPTION_NONCONTINUABLE, 0, 0, k_cxx_arguments, k_cxx_magic, 0, 0 };
	EHExceptionRecord record = base;
	record.object = object;
	record.throw_info = info;
	RaiseException(record.code, record.flags, record.count, &record.magic);
}
