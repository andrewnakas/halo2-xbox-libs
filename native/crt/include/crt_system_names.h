// Read after port.h in front of the sources of src/libcmt that need the base library. They define functions that the C library of the host has, too; here
// these get the prefix crt_, as those of native/libcmt/include/crt_names.h.
#pragma once
// The headers of the system that the sources read. They come before `time` gets its other name, because on Windows this one has more than its declaration; and
// they need the `long` of the compiler, for which port.h has another meaning with 64 bits.
#pragma push_macro("long")
#undef long
#include <signal.h>
#include <time.h>
#ifndef _WIN32
#include <fcntl.h>      // these two of Windows come after the numbers further down, because they make macros of their names
#include <sys/stat.h>
#endif
#pragma pop_macro("long")
#define malloc crt_malloc
#define free crt_free
#define realloc crt_realloc
#define calloc crt_calloc
#define fopen crt_fopen
#define fclose crt_fclose
#define fseek crt_fseek
#define ftell crt_ftell
#define fflush crt_fflush
#define atexit crt_atexit
#define rand crt_rand
#define srand crt_srand
#define time crt_time
#include "sections.h"
#include "crt_names.h"

// The host's headers declare them under their own names only.
extern "C"
{
	void *malloc(size_t size);
	void free(void *block);
	void *realloc(void *block, size_t size);
	void *calloc(size_t count, size_t size);
	int atexit(void (*function)(void));
	int fseek(crt_stream *stream, long offset, int origin);
	int fflush(crt_stream *stream);
	int fclose(crt_stream *stream);
	crt_stream *fopen(const char *name, const char *mode);
	long ftell(crt_stream *stream);
	size_t _msize(void *block);
}
// No macro can give these two another name, but the linker sees them under one: else they would be the `new` and `delete` of the whole program.
void *operator new(size_t size) LINKED_AS(crt_new);
void operator delete(void *memory) throw() LINKED_AS(crt_delete);
typedef int (*_onexit_t)();      // a function that is called at the end of the program

// Numbers of the old compiler's C library, from its public documentation, where Linux has others or none
#undef RAND_MAX
#define RAND_MAX 0x7fff
#include <errno.h>
#undef ENOTEMPTY
#undef EDEADLOCK
#define ENOTEMPTY 41
#define EDEADLOCK 36
enum                              // for _sopen: how a file is opened
{
	_O_RDONLY = 0, _O_WRONLY = 1, _O_RDWR = 2, _O_APPEND = 8, _O_RANDOM = 0x10, _O_SEQUENTIAL = 0x20, _O_TEMPORARY = 0x40, _O_NOINHERIT = 0x80,
	_O_CREAT = 0x100, _O_TRUNC = 0x200, _O_EXCL = 0x400, _O_SHORT_LIVED = 0x1000, _O_TEXT = 0x4000, _O_BINARY = 0x8000
};
enum { _SH_COMPAT = 0, _SH_DENYRW = 0x10, _SH_DENYWR = 0x20, _SH_DENYRD = 0x30, _SH_DENYNO = 0x40 };      // what others may do with it
enum { _S_IWRITE = 0x80, _S_IREAD = 0x100 };      // whether a new file may be written later
