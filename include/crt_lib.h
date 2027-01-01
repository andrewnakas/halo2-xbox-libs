// The C library (src/libcmt). This header has what several of its files share: the data of a thread, the numbered locks, errors, classes
// of characters, memory, and the functions of the system that the library calls. What the C standard makes public comes from the
// compiler's own headers. Streams and file handles are in crt_files.h, format strings in crt_format.h, exceptions in crt_eh.h and
// crt_exception.h, numbers as text in crt_float.h, and the mathematical functions in crt_math.h.
// Most files can be read on their own. Begin with heap.cpp (malloc); then streams.cpp, stream_data.cpp and files.cpp show how a file is read, from
// fopen down to the system. An exception begins in exception_objects.cpp with _CxxThrowException.
//
// Words that all files use:
//   the system         the console's kernel and, on top of it, src/xapilib, whose functions look like those of Windows
//   ..._lk             a function whose name ends in this way works on a stream or file that its caller has locked. Where there is a wrapper
//                      without this ending, it takes the lock, calls the function and releases the lock
//   a start function   src/xapilib/startup.cpp calls it before the program's main function: by way of its tables of initializers, and
//                      _fpmath by way of g_floating_point_initializer. In this order: _mtinit, _ioinit, _fpmath, __onexitinit,
//                      __initstdio, __initmbctable, install_exception_filter. Nobody looks at the results
//   a fatal message    the number of a text in g_fatal_messages, for an error that ends the program
//   the new handler    a function of the program that is called when there is no memory and may free some. This program sets none
//   the locale         whose rules for characters hold. Nothing in this program sets another than "C", the one that C begins with
#pragma once
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "win32_values.h"
#include "layout_checks.h"

// @symbol ??3@YAXPAX@Z 0x321379
// @symbol __except_handler3 0x320638
// @symbol _GetSystemTimeAsFileTime@4 0x3303f3
// @symbol _memmove 0x320890
// @symbol _strchr_and_exit 0x3219e0
// @symbol _strchr_loaded 0x3219f6

typedef void (__cdecl *exit_function)();

// ---- the data of a thread

struct EHRegistrationNode;
struct EHExceptionRecord;

struct FrameInfo                  // an exception that a catch block is handling
{
	void *object;
	FrameInfo *next;
};
CHECK_SIZE(FrameInfo, 0x8);

enum
{
	k_characters = 256,
	k_shared_case_infos = 5         // the first ones of s_code_page::case_info, which are copied for the threads
};

struct s_multibyte_data           // 0x220 bytes: a copy of the current code page for the threads, see code_pages.cpp
{
	int users;                    // 0x0: threads that use it; no thread here ever does
	int code_page;                // 0x4
	int is_multibyte;             // 0x8
	int locale;                   // 0xc
	unsigned short case_info[k_shared_case_infos + 1];    // 0x10: first k_shared_case_infos words of g_code_page_case_info. The last slot is unused
	unsigned char kinds[k_characters + 1];                // 0x1c: slot c + 1 holds the bits for character c, from -1 to 255
	unsigned char cases[k_characters];                    // 0x11d: indexed directly by byte value
};
CHECK_SIZE(s_multibyte_data, 0x220);

struct s_thread_data              // 0x88 bytes, from _getptd
{
	unsigned long id;             // 0x0
	long handle;                  // 0x4: -1, nothing here sets another
	int error;                    // 0x8: errno
	unsigned long os_error;       // 0xc: the last error of the system that this library has noted, *__doserrno(). GetLastError has its own
	unsigned int unknown_10;      // nothing here uses it
	unsigned int random_seed;     // 0x14
	unsigned char *next_token;    // 0x18: where strtok goes on
	unsigned int unknown_1c[2];   // nothing here uses them
	void *buffer_24;              // 0x24: this one and those below are freed with the thread; nothing here fills them
	int unknown_28;               // nothing here uses it
	void *buffer_2c;
	int unknown_30;               // nothing here uses it
	void *buffer_34;
	int unknown_38;               // nothing here uses it
	void *buffer_3c;
	int unknown_40;               // nothing here uses it
	void *buffer_44;
	void *buffer_48;
	unsigned int unknown_4c[2];   // nothing here uses them
	void *exception_actions;      // 0x54: the table g_exception_actions, or a copy of the thread's own; null in the first thread, see _mtinit
	unsigned int unknown_58[2];   // nothing here uses them
	s_multibyte_data *multibyte_data;                   // 0x60: nothing here sets it
	int unknown_64;               // nothing here uses it
	void (__cdecl *terminate_handler)();                // 0x68: what `terminate` calls first; 0: nothing
	int unknown_6c;               // nothing here uses it
	void (__cdecl *translator)(unsigned int, void *);   // 0x70: turns exceptions of the system into C++ ones
	int unknown_74;               // nothing here uses it
	EHExceptionRecord *current_exception;               // 0x78: that of the innermost catch block
	void *current_context;        // 0x7c: the processor's registers at the time of that exception, see crt_eh.h
	int unwinding;                // 0x80: number of unwinds under way
	FrameInfo *frame_chain;       // 0x84: the exceptions that are being handled
};
CHECK_SIZE(s_thread_data, 0x88);

// ---- numbered locks

enum
{
	k_lock_streams = 1,             // the table of streams
	k_lock_small_blocks = 4,        // the heap for small blocks, which is not linked in
	k_lock_exit_list = 8,
	k_lock_new_locks = 10,          // making a critical section that is made at its first use
	k_lock_file_handles = 11,       // finding a free file handle
	k_lock_code_page = 13,
	k_lock_type_names = 14,         // the readable names of type_info
	k_lock_first_stream = 16,       // one for each of the first 20 streams
	k_lock_count = 36,

	k_critical_section_size = 0x1c, // in bytes; the kernel knows what is in it
	k_spins = 4000                  // how often a lock is tried before the thread waits; the kernel has no use for it
};

enum                              // fatal messages
{
	k_message_no_float = 2,         // the conversions of floating point numbers are not linked in
	k_message_no_thread_data = 16,
	k_message_lock = 17,
	k_message_no_exit_list = 24,
	k_message_pure_call = 25,
	k_message_no_streams = 26,
	k_message_line_end = 252,
	k_message_runtime_error = 255
};

#define ERROR_BROKEN_PIPE 109      // an error of the system; the others are in win32_values.h

enum                              // g_heap_kind. Nobody sets it: it stays 0, which means the process heap, with the sizes of malloc rounded up
{
	_heap_of_system = 1,            // the process heap, with the sizes that were asked for
	_heap_small_blocks = 3          // a heap for small blocks in front of it, which is not linked in
};

enum { k_max_block_size = 0xffffffe0 };     // in bytes; for more than this malloc and its relatives do not even ask the heap

#define ROUND_TO_16(size) ((size) + 15 & ~15)

extern "C"
{
	extern int g_heap_kind;
	extern int g_malloc_calls_new_handler;
	extern char g_exit_returns;
	extern exit_function *g_exit_functions;             // the exit list
	extern exit_function *g_exit_functions_end;         // after its last entry
	extern const unsigned short *g_character_classes;   // _DIGIT, _SPACE, ... of each character; EOF (-1) can be an index too
	extern int g_longest_character;                     // of the locale, in bytes: 1
	extern unsigned long g_character_locale;            // 0: "C"
	extern char g_decimal_point;                        // '.'

	s_thread_data *__cdecl _getptd();
	void __stdcall _freefls(void *);
	void __cdecl _freeptd(s_thread_data *);
	int *__cdecl _errno();
	unsigned long *__cdecl __doserrno();
	void __cdecl _dosmaperr(unsigned long);

	void __cdecl _lock(int);
	void __cdecl _unlock(int);
	int __cdecl _mtinitlocks();
	void __cdecl _mtdeletelocks();
	int __cdecl _mtinitlocknum(int);
	int __cdecl __crtInitCritSecAndSpinCount(void *lock, unsigned long spin_count);

	int __cdecl _isctype(int, int);
	int __cdecl _callnewh(size_t);
	void __cdecl _amsg_exit(int message);
	void __cdecl lock_exit_list();
	void __cdecl unlock_exit_list();

	// src/xapilib and the kernel
	void *__stdcall GetProcessHeap();
	void *__stdcall RtlAllocateHeap(void *heap, unsigned long flags, size_t size);
	unsigned long __stdcall GetLastError();
	void __stdcall SetLastError(unsigned long);
	unsigned long __stdcall GetCurrentThreadId();
	void __stdcall RaiseException(unsigned long code, unsigned long flags, unsigned long count, const void *arguments);
	void __stdcall OutputDebugStringA(const char *);
	void __stdcall GetSystemTimeAsFileTime(unsigned __int64 *);             // in 100 ns since 1601
	__declspec(dllimport) void __stdcall RtlInitializeCriticalSection(void *);
	__declspec(dllimport) void __stdcall RtlEnterCriticalSection(void *);
	__declspec(dllimport) void __stdcall RtlLeaveCriticalSection(void *);
}

// Tells whether the character has one of the classes (_DIGIT, _SPACE, ...).
#define IS_CLASS(c, classes) (g_longest_character > 1 ? _isctype(c, classes) : (g_character_classes[c] & (classes)))
// Tells whether a character of two bytes begins with this one.
#define IS_LEAD_BYTE(c) (g_character_classes[(unsigned char)(c)] & _LEADBYTE)

// a set of characters: 32 bytes with a bit for each of the 256 characters
enum { k_set_size = 32 };
#define IN_SET(set, c) ((set)[(c) >> 3] & (1 << ((c) & 7)))
#define ADD_TO_SET(set, c) ((set)[(c) >> 3] |= 1 << ((c) & 7))

// Gives the small letter of A..Z, and any other character as it is. It evaluates its argument several times.
#define ASCII_LOWER(c) ((c) >= 'A' && (c) <= 'Z' ? (c) + ('a' - 'A') : (c))
