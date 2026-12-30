// Stand-in for the compiler's own header: streams.
#pragma once
#include <stddef.h>
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define _IOREAD 0x01          // the flags of a stream
#define _IOWRT 0x02
#define _IONBF 0x04
#define _IOMYBUF 0x08
#define _IOEOF 0x10
#define _IOERR 0x20
#define _IOSTRG 0x40
#define _IORW 0x80
typedef struct
{
	char *_ptr;
	int _cnt;
	char *_base;
	int _flag, _file, _charbuf, _bufsiz;
	char *_tmpfname;
} FILE;
#ifdef __cplusplus
extern "C" {
#endif
extern FILE _iob[];
int __cdecl getc(FILE *);
int __cdecl putc(int, FILE *);
int __cdecl _filbuf(FILE *);
int __cdecl _flsbuf(int, FILE *);
#ifdef __cplusplus
}
#endif
#define stdin (&_iob[0])
#define stdout (&_iob[1])
#define stderr (&_iob[2])
