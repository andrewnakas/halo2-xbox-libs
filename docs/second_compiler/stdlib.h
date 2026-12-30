// Stand-in for the compiler's own header: memory, and characters of several bytes.
#pragma once
#include <stddef.h>
#define RAND_MAX 0x7fff
typedef int (__cdecl *_onexit_t)(void);
#ifdef __cplusplus
extern "C" {
#endif
void *__cdecl malloc(size_t);
void *__cdecl calloc(size_t, size_t);
void *__cdecl realloc(void *, size_t);
void __cdecl free(void *);
int __cdecl mbtowc(wchar_t *, const char *, size_t);
int __cdecl wctomb(char *, wchar_t);
#ifdef __cplusplus
}
#endif
