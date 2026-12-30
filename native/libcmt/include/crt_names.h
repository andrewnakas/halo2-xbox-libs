// Read after port.h in front of the sources of src/libcmt. They define functions that the C library of the host has, too, such as sprintf; here these
// get the prefix crt_, which the C versions in in_c/libcmt have as well. And they use words of the old compiler's own headers: the constants and
// records below, which Microsoft's documentation of its C library has made public.
#pragma once
#ifdef _WIN32
#include "names_on_windows.h"
#endif

// ---- names

#define _snprintf crt_snprintf
#define _vsnprintf crt_vsnprintf
#define sprintf crt_sprintf
#define vsprintf crt_vsprintf
#define _snwprintf crt_snwprintf
#define _vsnwprintf crt_vsnwprintf
#define swprintf crt_swprintf
#define printf crt_printf
#define fscanf crt_fscanf
#define atol crt_atol
#define atoi crt_atoi
#define _atoi64 crt_atoi64
#define fread crt_fread
#define fwrite crt_fwrite
#define fgets crt_fgets
#define fputs crt_fputs
#define ungetc crt_ungetc
#define tolower crt_tolower
#define toupper crt_toupper
#define towlower crt_towlower
#define iswspace crt_iswspace
#define iswalnum crt_iswalnum
#define iswctype crt_iswctype
#define mbtowc crt_mbtowc
#define wctomb crt_wctomb
#define _stricmp crt_stricmp
#define _strnicmp crt_strnicmp
#define __ascii_stricmp crt_ascii_stricmp
#define __ascii_strnicmp crt_ascii_strnicmp
#define strncmp crt_strncmp
#define strncpy crt_strncpy
#define strpbrk crt_strpbrk
#define strrchr crt_strrchr
#define strspn crt_strspn
#define strtok crt_strtok
#define wcscat crt_wcscat
#define wcschr crt_wcschr
#define wcscmp crt_wcscmp
#define wcscpy crt_wcscpy
#define _wcsicmp crt_wcsicmp
#define wcslen crt_wcslen
#define wcsncat crt_wcsncat
#define wcsncmp crt_wcsncmp
#define wcsncpy crt_wcsncpy
#define _wcsnicmp crt_wcsnicmp
#define wcsstr crt_wcsstr
#define qsort crt_qsort
#define ceil crt_ceil
#define floor crt_floor

// The sources undefine this one, so it gets its other name for the linker only.
extern "C" int isspace(int c) __THROW __asm__("crt_isspace");

// ---- a stream

#undef FILE
#undef stdin
#undef stdout
#undef stderr
#undef getc
#undef putc
#undef _IOFBF
#undef _IOLBF
#undef _IONBF
#define FILE crt_stream
struct crt_stream
{
	char *_ptr;                   // the next place in the buffer
	int _cnt;                     // bytes that are left there
	char *_base;                  // the buffer
	int _flag;                    // the constants below
	int _file;
	int _charbuf;
	int _bufsiz;
	char *_tmpfname;
};
#define _IOREAD 1                 // for reading
#define _IOWRT 2                  // for writing
#define _IONBF 4                  // without a buffer
#define _IOMYBUF 8                // the library has made the buffer
#define _IOEOF 0x10               // the end was reached
#define _IOERR 0x20               // there was an error
#define _IOSTRG 0x40              // the stream is a text in memory
#define _IOLBF 0x40               // for setvbuf: line by line
#define _IORW 0x80                // for both
#define _IOFBF 0                  // for setvbuf: with a buffer

extern "C" crt_stream _iob[];
extern "C" int _flsbuf(int c, crt_stream *stream);
extern "C" int _filbuf(crt_stream *stream);
#define stdin (&_iob[0])
#define stdout (&_iob[1])
#define stderr (&_iob[2])
#define putc(c, stream) (--(stream)->_cnt >= 0 ? 0xff & (*(stream)->_ptr++ = (char)(c)) : _flsbuf((c), (stream)))
#define getc(stream) (--(stream)->_cnt >= 0 ? 0xff & *(stream)->_ptr++ : _filbuf(stream))

// ---- characters. A wide one has 16 bits

#undef WEOF
#define wint_t unsigned short
#define wctype_t unsigned short
#define WEOF ((wint_t)0xffff)

extern "C" int crt_wctomb(char *to, wchar_t c);
extern "C" int crt_mbtowc(wchar_t *to, const char *from, size_t count);
extern "C" int crt_tolower(int c);
extern "C" wchar_t crt_towlower(wchar_t c);
extern "C" int crt_iswctype(wint_t c, wctype_t type);

enum                              // classes of characters
{
	_UPPER = 1, _LOWER = 2, _DIGIT = 4, _SPACE = 8, _PUNCT = 0x10, _CONTROL = 0x20, _BLANK = 0x40, _HEX = 0x80,
	_ALPHA = 0x100 | _UPPER | _LOWER, _LEADBYTE = 0x8000
};

// ---- floating point numbers

enum                              // for _controlfp: which exceptions are masked, how is rounded, how many bits a result has, and two infinities
{
	_EM_INEXACT = 1, _EM_UNDERFLOW = 2, _EM_OVERFLOW = 4, _EM_ZERODIVIDE = 8, _EM_INVALID = 0x10, _EM_DENORMAL = 0x80000,
	_MCW_RC = 0x300, _RC_NEAR = 0, _RC_DOWN = 0x100, _RC_UP = 0x200, _RC_CHOP = 0x300,
	_MCW_PC = 0x30000, _PC_64 = 0, _PC_53 = 0x10000, _PC_24 = 0x20000,
	_IC_AFFINE = 0x40000,
	_SW_INEXACT = 1, _SW_UNDERFLOW = 2, _SW_OVERFLOW = 4, _SW_ZERODIVIDE = 8, _SW_INVALID = 0x10, _SW_DENORMAL = 0x80000
};

enum                              // kinds of numbers, from _fpclass: N is a negative and P a positive one; normal, denormal, zero, infinite
{
	_FPCLASS_SNAN = 1, _FPCLASS_QNAN = 2, _FPCLASS_NINF = 4, _FPCLASS_NN = 8, _FPCLASS_ND = 0x10, _FPCLASS_NZ = 0x20,
	_FPCLASS_PZ = 0x40, _FPCLASS_PD = 0x80, _FPCLASS_PN = 0x100, _FPCLASS_PINF = 0x200
};

enum { _DOMAIN = 1, _SING, _OVERFLOW, _UNDERFLOW, _TLOSS, _PLOSS };        // kinds of errors of a mathematical function

struct _exception                 // such an error
{
	int type;
	char *name;
	double arg1, arg2, retval;
};
extern "C" int _matherr(_exception *error);

enum _FPIEEE_ROUNDING_MODE { _FpRoundNearest, _FpRoundMinusInfinity, _FpRoundPlusInfinity, _FpRoundChopped };
enum _FPIEEE_PRECISION { _FpPrecisionFull, _FpPrecision53, _FpPrecision24 };
enum _FPIEEE_FORMAT { _FpFormatFp32, _FpFormatFp64, _FpFormatFp80 };

struct _FPIEEE_EXCEPTION_FLAGS { unsigned int Inexact : 1, Underflow : 1, Overflow : 1, ZeroDivide : 1, InvalidOperation : 1; };
struct _FPIEEE_VALUE
{
	union { float Fp32Value; double Fp64Value; } Value;
	unsigned int OperandValid : 1, Format : 4;
};
struct _FPIEEE_RECORD             // the same error for the system
{
	unsigned int RoundingMode : 2, Precision : 3, Operation : 12;
	_FPIEEE_EXCEPTION_FLAGS Cause, Enable, Status;
	_FPIEEE_VALUE Operand1, Operand2, Result;
};
