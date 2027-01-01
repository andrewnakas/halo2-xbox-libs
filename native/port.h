// Read in front of every source of src/ when a compiler of today builds it (native/build.py): the words of Visual C++ that gcc and clang do not
// know outside of Windows, and the types whose size the sources rely on.
#pragma once

// The headers of the system come first, because further down `long` gets another meaning. They declare some names that the sources have, too, in
// another form or for another function. These get other names here. The last eight only matter on Windows.
#define __NO_CTYPE 1              // isspace and the others shall be plain functions
#define _GLIBCXX_INCLUDE_NEXT_C_HEADERS    // in C++, too, the plain headers of C: those of C++ do not go with -malign-double (build.py)
#define select select_of_the_system
#define strchr strchr_of_the_system
#define towlower towlower_of_the_system
#define sprintf sprintf_of_the_system
#define wcslen wcslen_of_the_system
#define wcscpy wcscpy_of_the_system
#define wcsncpy wcsncpy_of_the_system
#define wcscat wcscat_of_the_system
#define wcschr wcschr_of_the_system
#define _snwprintf _snwprintf_of_the_system
#define swprintf swprintf_of_the_system
#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <malloc.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>
#undef select
#undef strchr
#undef towlower
#undef sprintf
#undef wcslen
#undef wcscpy
#undef wcsncpy
#undef wcscat
#undef wcschr
#undef _snwprintf
#undef swprintf

// What these words mean on Windows comes back in native/include/windows_functions.h, for the few files that read its headers.
#pragma push_macro("__cdecl")
#pragma push_macro("__stdcall")
#pragma push_macro("__fastcall")
#pragma push_macro("__declspec")

// The calling conventions: functions that are built together and call each other all have the usual one.
#define __cdecl
#define __stdcall
#define __fastcall
#define __single_inheritance
#define __forceinline inline __attribute__((always_inline))
#define __declspec(what)

#define _alloca __builtin_alloca

// The name that the linker and assembly have for a C function, as a text: with a leading underscore on 32-bit Windows. LINKED_AS gives a function this name;
// it stands behind the declaration.
#define SYMBOL(name) SYMBOL_WITH(__USER_LABEL_PREFIX__, name)
#define SYMBOL_WITH(prefix, name) SYMBOL_OF(prefix, name)
#define SYMBOL_OF(prefix, name) #prefix #name
#define LINKED_AS(name) __asm__(SYMBOL(name))

// Some sources declare the functions for memory themselves, with 32 bits for a size, as the old compiler has it; so they get functions of that form
// here. The memcpy of the original is its memmove, too, and some sources rely on that: they move a part of an array by a few places.
#if !defined(k_long_as_it_is)
#ifdef __cplusplus
extern "C" {
#endif
static inline void *memmove_32(void *to, const void *from, unsigned int size) { return memmove(to, from, size); }
static inline void *memset_32(void *to, int value, unsigned int size) { return memset(to, value, size); }
static inline int memcmp_32(const void *a, const void *b, unsigned int size) { return memcmp(a, b, size); }
static inline unsigned int strlen_32(const char *text) { return (unsigned int)strlen(text); }
static inline void *malloc_32(unsigned int size) { return malloc(size); }
static inline void *calloc_32(unsigned int count, unsigned int size) { return calloc(count, size); }
#ifdef __cplusplus
}
#endif
#define memcpy memmove_32
#define memmove memmove_32
#define memset memset_32
#define memcmp memcmp_32
#define strlen strlen_32
#define malloc malloc_32
#define calloc calloc_32
#endif

// The block behind __try catches what the processor reports, such as an access to an address that is not there. That is a matter of the system:
// here nothing is caught, and the block behind __except never runs. The one behind __finally always does, unless a `return` leaves the block behind __try: that
// is so at one place, for which native/crt/instead/locks.cpp has a line more.
#undef __try
#undef __except
#undef __finally
#define __try if (1)
#define __except(...) else
#define __finally

// The sources take `long` for 32 bits, as the old compiler does. Where it has 64, on Linux with addresses of 64 bits, it becomes `int` except for
// zlib. build.py changes `long long` to __int64 first. __int64 is a word of clang itself (-fms-extensions), for gcc it is a type that is made here,
// or on Windows a macro of the headers there. To such a type nobody can say `unsigned`, so build.py makes unsigned_int64 of `unsigned __int64`.
typedef unsigned long long unsigned_int64;
#if !defined(__clang__) && !defined(__int64)
typedef long long __int64;
#endif
#if __SIZEOF_LONG__ == 8 && !defined(k_long_as_it_is)
#define long int
#endif

// The old compiler makes one instruction of each of these four.
#define _lrotl rotate_left        // clang knows the first two names itself, with a `long` of another size, and the headers of Windows the others
#define _rotr rotate_right
#define _byteswap_ulong swap_bytes_32
#define _byteswap_ushort swap_bytes_16
#ifdef __cplusplus
extern "C" {
#endif
static inline unsigned long rotate_left(unsigned long number, int bits) { return number << (bits & 31) | number >> (-bits & 31); }
static inline unsigned int rotate_right(unsigned int number, int bits) { return number >> (bits & 31) | number << (-bits & 31); }
static inline unsigned long _byteswap_ulong(unsigned long number) { return __builtin_bswap32(number); }
static inline unsigned short _byteswap_ushort(unsigned short number) { return __builtin_bswap16(number); }
#ifdef __cplusplus
}
#endif
