// Stand-in for the compiler's own header: classes of characters.
#pragma once
#include <stddef.h>
typedef unsigned short wint_t, wctype_t;
#define WEOF ((wint_t)0xffff)
#define _UPPER 0x01
#define _LOWER 0x02
#define _DIGIT 0x04
#define _SPACE 0x08
#define _PUNCT 0x10
#define _CONTROL 0x20
#define _BLANK 0x40
#define _HEX 0x80
#define _LEADBYTE 0x8000
#define _ALPHA (0x0100 | _UPPER | _LOWER)
#ifdef __cplusplus
extern "C" {
#endif
int __cdecl tolower(int);
wchar_t __cdecl towlower(wchar_t);
int __cdecl iswctype(wint_t, wctype_t);
#ifdef __cplusplus
}
#endif
