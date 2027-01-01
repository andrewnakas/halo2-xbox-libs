// Read after port.h in front of the sources of the base library. Its texts are printed and compared by the C library of the console, whose names begin
// with crt_ here. And the game's own function, which starts when the library is ready, is called title_main, because a program for a PC has a main already.
#pragma once
#include "sections.h"
#include "crt_names.h"

#define main title_main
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
