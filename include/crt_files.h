// C library: streams (FILE) and the file handles below them. A stream has a buffer and a file handle; a file handle is a number that
// stands for a handle of the system and knows whether the file is text.
#pragma once
#include "crt_lib.h"
#include <errno.h>
#include <fcntl.h>
#include <share.h>
#include "layout_checks.h"

// @symbol __iob 0x462100

enum                              // flags of a stream beside the public ones of stdio.h
{
	_stream_lent_buffer = 0x100,   // the buffer is not from _getbuf
	k_stream_chosen_size = 0x400,   // the size of the buffer is not to be changed; nobody here sets it
	_stream_printf_buffer = 0x1000,                      // the buffer is there for one call of printf only
	_stream_ends_with_mark = 0x2000,                     // the text ended with the character 0x1a
	_stream_commit = 0x4000        // a flush goes on to the disk
};

enum                              // s_file_handle::flags
{
	FILE_OPEN = 1,
	_file_at_end = 2,              // the character 0x1a was read
	_file_begins_with_newline = 4, // what was read last begins with a line feed; its carriage return was read before
	_file_kind_8 = 8,              // treated like the console by some functions; nobody here sets it
	_file_append = 0x20,
	_file_console = 0x40,
	_file_text = 0x80
};

enum
{
	k_standard_streams = 3,         // stdin, stdout and stderr; also the first three file handles
	k_streams = 20,                 // those with a place of their own: _iob
	k_max_streams = 512,
	k_buffer_size = 0x1000,
	k_small_buffer_size = 0x200,
	k_file_blocks = 64,             // of file handles
	k_block_files = 32,             // file handles in each
	k_text_end = 0x1a               // the character that ends a text file
};

struct s_file_handle              // 0x28 bytes
{
	long os_handle;               // 0x0: -1: none
	unsigned char flags;          // 0x4
	char peeked;                  // 0x5: a character that was read too early, '\n': none
	int lock_ready;               // 0x8
	unsigned char lock[k_critical_section_size];          // 0xc
};
CHECK_SIZE(s_file_handle, 0x28);

struct s_locked_stream { FILE stream; unsigned char lock[k_critical_section_size]; };          // a stream behind the first 20
CHECK_SIZE(s_locked_stream, 0x3c);

extern "C"
{
	extern s_file_handle *g_file_handles[];             // blocks of handles
	extern unsigned int g_file_handle_count;
	extern s_file_handle g_no_file_handle;              // stands for handle -1
	extern FILE **g_streams;
	extern int g_stream_count;
	extern int g_stream_changes;

	FILE *__cdecl _getstream();
	FILE *__cdecl _openfile(const char *, const char *, int, FILE *);
	int __cdecl _fclose_lk(FILE *);
	int __cdecl _fcloseall();
	void __cdecl lock_stream(FILE *);
	void __cdecl unlock_stream(FILE *);
	void __cdecl lock_stream_number(int, void *);
	void __cdecl unlock_stream_number(int, void *);
	int __cdecl flush_streams(int which);
	int __cdecl _flushall();

	void __cdecl _getbuf(FILE *);
	void __cdecl _freebuf(FILE *);
	int __cdecl _stbuf(FILE *);
	void __cdecl _ftbuf(int, FILE *);
	int __cdecl _flush(FILE *);
	int __cdecl _fflush_lk(FILE *);
	int __cdecl _flswbuf(int, FILE *);
	int __cdecl _ungetc_lk(int, FILE *);
	wchar_t __cdecl _putwc_lk(wchar_t, FILE *);
	size_t __cdecl _fread_lk(void *, size_t, size_t, FILE *);
	size_t __cdecl _fwrite_lk(const void *, size_t, size_t, FILE *);
	int __cdecl _fseek_lk(FILE *, long, int);
	long __cdecl _ftell_lk(FILE *);

	int __cdecl _close(int);
	int __cdecl _read(int, void *, unsigned int);
	int __cdecl _write(int, const void *, unsigned int);
	long __cdecl _lseek(int, long, int);
	int __cdecl _commit(int);
	int __cdecl _isatty(int);
	intptr_t __cdecl _get_osfhandle(int);

	int __cdecl _alloc_osfhnd();
	int __cdecl _set_osfhnd(int, long);
	int __cdecl _free_osfhnd(int);
	int __cdecl _lock_fhandle(int);
	void __cdecl _unlock_fhandle(int);
	int __cdecl _close_lk(int);
	int __cdecl _read_lk(int, void *, unsigned int);
	int __cdecl _write_lk(int, const void *, unsigned int);
	long __cdecl _lseek_lk(int, long, int);
	__int64 __cdecl _lseeki64_lk(int, __int64, int);
	int __cdecl _chsize_lk(int, long);
	int __cdecl _setmode_lk(int, int);
}

#define FILE_HANDLE(file) (&g_file_handles[(file) >> 5][(file) & 0x1f])     // a macro, as the compiler inlines nothing inside of __try
#define FILE_FLAGS(file) (((file) != -1 ? FILE_HANDLE(file) : &g_no_file_handle)->flags)
#define IS_OPEN(file) ((unsigned int)(file) < g_file_handle_count && (FILE_HANDLE(file)->flags & FILE_OPEN))

#define IN_USE(stream) ((stream)->_flag & (_IOREAD | _IOWRT | _IORW))
#define HAS_BUFFER(stream) ((stream)->_flag & (_IOMYBUF | _IONBF | _stream_lent_buffer))      // or is known to have none
#define HAS_BIG_BUFFER(stream) ((stream)->_flag & (_IOMYBUF | _stream_lent_buffer))
