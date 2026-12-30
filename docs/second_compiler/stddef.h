// Stand-in for the compiler's own header: sizes and offsets.
#pragma once
typedef unsigned int size_t;
typedef int ptrdiff_t;
typedef int intptr_t;
typedef unsigned int uintptr_t;
typedef unsigned short wchar_t;      // the compiler of 2003 has no type of its own for it unless asked
#define NULL 0
#define offsetof(type, member) __builtin_offsetof(type, member)
