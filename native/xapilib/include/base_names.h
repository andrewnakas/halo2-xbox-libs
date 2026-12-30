// Read after port.h in front of the sources of the base library, and of those that are built with it. Texts are compared by the C library of the console,
// whose names begin with crt_ here.
#pragma once
#include "crt_names.h"

// Variables of which each thread has its own: the sources say so with __declspec(thread). Other words in these parentheses are left out.
#undef __declspec
#define __declspec(what) declspec_##what
#define declspec_thread __thread
#define declspec_dllimport
#define declspec_noinline
#define declspec_noreturn

#define _exception_code crt_exception_code
#define _exception_info crt_exception_info

// The public header of the kernel takes a wide character for an `unsigned short`, which for a compiler of today is not the type of L"text".
#define WCHAR wide_character_of_the_kernel
#define PWSTR wide_text_of_the_kernel
#include <xboxkrnl/xboxdef.h>
#undef WCHAR
#undef PWSTR
#define WCHAR wchar_t
typedef wchar_t *PWSTR;
