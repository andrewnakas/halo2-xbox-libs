// The functions of Windows itself, for the few files that call them (NAME_on_windows.cpp). The other files must not read this: what they call by the same
// names, such as ReadFile, are functions of a made-up console. Read it behind the other headers.
#pragma once

// port.h has taken the meaning from these words. The first four are macros for gcc
#pragma pop_macro("__cdecl")
#pragma pop_macro("__stdcall")
#pragma pop_macro("__fastcall")
#pragma pop_macro("__declspec")
#undef __try
#undef __except
#undef __finally
// and these names, which the headers of Windows use themselves; the last two only with 64 bits
#define wcscpy wcscpy_of_the_system
#define wcslen wcslen_of_the_system
#define wcschr wcschr_of_the_system
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef wcscpy
#undef wcslen
#undef wcschr
