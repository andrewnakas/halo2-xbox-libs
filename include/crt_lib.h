// Shared declarations of the C runtime (src/libcmt): the public ones come from the compiler's own headers.
#pragma once
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

// @symbol __iob 0x462100
// @symbol ??3@YAXPAX@Z 0x321379
// @symbol __except_handler3 0x320638
// @symbol _towlower 0x321846
// @symbol _tolower 0x32188d
// @symbol _toupper 0x3218be
// @symbol _strspn 0x3218f0
// @symbol _strpbrk 0x321940
// @symbol __vsnprintf 0x321980
// @symbol _strchr 0x3219f0

typedef int bool32;

struct FrameInfo                  // a C++ exception being handled
{
	void *object;
	FrameInfo *next;
};

struct s_thread_data              // one per thread, from _getptd
{
	unsigned long id;             // 0x0
	unsigned long handle;         // 0x4
	int error;                    // 0x8
	unsigned long os_error;       // 0xc
	unsigned int field_10;
	unsigned int random_seed;     // 0x14
	unsigned char unknown_18[0x70 - 0x18];
	void (__cdecl *translator)(unsigned int, void *);   // 0x70
	unsigned char unknown_74[0x84 - 0x74];
	FrameInfo *frame_chain;            // 0x84
};

struct s_file_handle              // 0x28 bytes, 32 to a block
{
	long os_handle;               // 0x0
	unsigned char flags;          // 0x4: 1 open, 4 newline pending, 0x20 append, 0x80 text
	char peeked;                  // 0x5
	int lock_ready;               // 0x8
	unsigned char lock[0x1c];     // 0xc
};

extern "C"
{
	s_thread_data *__cdecl _getptd();

	extern s_file_handle *data_563a60[];                // blocks of handles
	extern s_file_handle data_462500;                   // stands for handle -1
	extern FILE **data_563b64;                          // every open stream
	extern int data_563b68;                             // their number
	extern const unsigned short *data_462380;           // character classes
	extern int data_462388;                             // longest multibyte character
	extern unsigned long data_480ce8;                   // locale of the character classes, 0: "C"

	int __cdecl _isctype(int, int);
	int __cdecl _output(FILE *, const char *, va_list);
	int __cdecl _woutput(FILE *, const wchar_t *, va_list);
	int __cdecl _input(FILE *, const unsigned char *, va_list);
	int __cdecl _stbuf(FILE *);
	void __cdecl _ftbuf(int, FILE *);
	int __cdecl _flswbuf(int, FILE *);
	int __cdecl _flush(FILE *);
	void __cdecl _freebuf(FILE *);
	void __cdecl _getbuf(FILE *);
	FILE *__cdecl _getstream();
	FILE *__cdecl _openfile(const char *, const char *, int, FILE *);
	int __cdecl _close(int);
	int __cdecl _isatty(int);
	int __cdecl _commit(int);
	int __cdecl _callnewh(size_t);
	void __cdecl _amsg_exit(int);
	void __cdecl _lock(int);
	void __cdecl _unlock(int);

	void __cdecl function_3242d6();                     // takes the lock of the exit list
	void __cdecl function_3242df();                     // releases it
	int *__cdecl function_3250e5();                     // address of errno
	void __cdecl function_324da6(FILE *);               // locks a stream
	void __cdecl function_324dd5(int, void *);          // locks a stream of the table by number
	void __cdecl function_324df8(FILE *);               // unlocks a stream
	void __cdecl function_324e27(int, void *);          // unlocks a stream of the table by number
	int __cdecl function_3269c1(int, const void *, unsigned int);   // locked write to a handle
	int __cdecl function_3276e3(int, void *, unsigned int);         // locked read from a handle
	long __cdecl function_327800(int, long, int);                   // locked seek of a handle
}

inline s_file_handle *file_handle(int handle)
{
	return &data_563a60[handle >> 5][handle & 0x1f];
}

// evaluates its argument several times
#define ASCII_LOWER(c) ((c) >= 'A' && (c) <= 'Z' ? (c) + 0x20 : (c))
