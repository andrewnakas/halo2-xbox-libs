// The C library: streams, and the file handles below them.
//
// Words:
//   a file handle    a small number that stands for an open file: its place in the table g_file_handles (s_file_handle), which has the
//                    handle of the system, as CreateFileA returns it. 0, 1 and 2 stand for standard input, output and error output.
//                    They start with console flags but no system handles
//   a stream         a file handle with a buffer in front of it (FILE of stdio.h). A stream with the flag _IOSTRG has no file: the
//                    functions of the printf family print into memory with such a one
//   a text file      a file that was not opened as binary. On reading, CR LF ("\r\n") becomes LF. A CR without LF stays.
//                    The character k_text_end ends the text, on the console only for the read that meets it
//
// The members of FILE: _base is the buffer and _bufsiz its size in bytes; _ptr is the next place in it, and _cnt how many bytes are left
// there to be read, or how many there is still room for. _file is the file handle, _flag has the flags, _charbuf is the room for a
// buffer inside of the stream, and _tmpfname a file name that _fclose_lk frees; it starts as a null pointer.
#pragma once
#include "crt_lib.h"
#include <errno.h>
#include <fcntl.h>
#include <share.h>
#include "layout_checks.h"

// @symbol __iob 0x462100

enum                              // flags of a stream beside the public ones of stdio.h
{
	_stream_lent_buffer = 0x100,   // the buffer is not from _getbuf (with _IOMYBUF it is)
	_stream_chosen_size = 0x400,   // the program has chosen the size of the buffer: it stays; nothing here sets this
	_stream_printf_buffer = 0x1000,                      // the buffer is there for one call of printf only
	_stream_ends_with_mark = 0x2000,                     // reading has met k_text_end
	_stream_commit = 0x4000        // a flush also makes the system write its buffers to the disk
};

enum                              // s_file_handle::flags
{
	_file_open = 1,
	_file_at_end = 2,              // k_text_end was read; reading gives nothing more until the position is set
	_file_begins_with_newline = 4, // what was read last began with a line feed: its carriage return may have been read before that
	_file_no_position = 8,         // the file has no position to set, like the console; nothing here sets this flag
	_file_append = 0x20,           // every write goes to the end
	_file_console = 0x40,
	_file_text = 0x80
};

enum
{
	k_standard_streams = 3,         // stdin, stdout and stderr; also the first three file handles
	k_file_of_stdout = 1,
	k_file_of_stderr = 2,
	k_nothing_peeked = '\n',        // s_file_handle::peeked
	k_streams = 20,                 // those with a place of their own, _iob; the others are allocated
	k_usual_streams = 512,          // entries of the table, unless the program asks for another number
	k_buffer_size = 0x1000,         // of a stream, in bytes
	k_small_buffer_size = 0x200,    // for the first read after a change of the position
	k_file_blocks = 64,             // the table of file handles has this many blocks,
	k_block_files = 32,             // ... with this many file handles in each,
	k_block_shift = 5,              // ... which is 2 to the power of 5
	k_text_end = 0x1a               // the character that ends a text file
};

struct s_file_handle              // 0x28 bytes
{
	intptr_t os_handle;           // 0x0: -1: none
	unsigned char flags;          // 0x4: _file_ bits above, including _file_text for CR LF translation
	char peeked;                  // 0x5: a character that was read too early and comes first in the next read, or k_nothing_peeked
	int lock_ready;               // 0x8: not 0: `lock` has been made
	unsigned char lock[k_critical_section_size];          // 0xc
};
CHECK_SIZE(s_file_handle, 0x28);

struct s_locked_stream { FILE stream; unsigned char lock[k_critical_section_size]; };          // a stream after the first 20
CHECK_SIZE(s_locked_stream, 0x3c);

extern "C"
{
	extern s_file_handle *g_file_handles[];             // blocks of handles
	extern unsigned int g_file_handle_count;
	extern s_file_handle g_no_file_handle;              // stands for handle -1
	extern FILE **g_streams;                            // the table of streams; 0: a place without a stream
	extern int g_stream_count;                          // its entries
	// grows when a stream is opened or gets a buffer, and with every printf to the console, buffer or not; nothing here reads it
	extern int g_stream_changes;

	FILE *__cdecl _getstream();
	FILE *__cdecl _openfile(const char *name, const char *mode, int sharing, FILE *stream);
	int __cdecl _fclose_lk(FILE *);
	int __cdecl _fcloseall();
	void __cdecl lock_stream(FILE *);
	void __cdecl unlock_stream(FILE *);
	void __cdecl lock_stream_number(int, void *);
	void __cdecl unlock_stream_number(int, void *);
	enum { _flush_written = 0, _flush_all = 1 };            // for flush_streams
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
	size_t __cdecl _fread_lk(void *buffer, size_t size, size_t count, FILE *stream);
	size_t __cdecl _fwrite_lk(const void *buffer, size_t size, size_t count, FILE *stream);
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
	int __cdecl _set_osfhnd(int, intptr_t);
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

// Gives the entry of a file handle. A macro, because from inside of a __try block an inline function would be called.
#define FILE_HANDLE(file) (&g_file_handles[(file) >> k_block_shift][(file) & (k_block_files - 1)])
#define FILE_FLAGS(file) (((file) != -1 ? FILE_HANDLE(file) : &g_no_file_handle)->flags)
#define IS_OPEN(file) ((unsigned int)(file) < g_file_handle_count && (FILE_HANDLE(file)->flags & _file_open))

#define IN_USE(stream) ((stream)->_flag & (_IOREAD | _IOWRT | _IORW))
#define HAS_BUFFER(stream) ((stream)->_flag & (_IOMYBUF | _IONBF | _stream_lent_buffer))      // any, even the two bytes inside the stream
#define HAS_BIG_BUFFER(stream) ((stream)->_flag & (_IOMYBUF | _stream_lent_buffer))
