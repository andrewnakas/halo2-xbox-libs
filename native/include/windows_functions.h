// The functions of Windows itself, for the few files that call them (NAME_on_windows.cpp). The other files must not read this: what they call by the same
// names, such as ReadFile, are functions of a made-up console. Read it behind the other headers.
#pragma once

// port.h has taken the meaning from these words
#undef __cdecl
#undef __stdcall
#undef __fastcall
#undef __declspec
#undef __try
#undef __except
#undef __finally
#define wcscpy wcscpy_of_the_system      // and this name
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef wcscpy
