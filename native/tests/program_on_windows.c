// What each program for Windows has besides: native/build.py links this file with it.
#include "windows_functions.h"
#include <fcntl.h>
#include <io.h>
#include <stdlib.h>

// Runs before `main`. Lets the program read and write bytes as they are: the C library of Windows takes the standard input and output for texts otherwise,
// puts a second byte in front of each end of a line, and sees the end of the input in a byte 1a. And a program that crashes ends at once: no window asks
// what to do about it.
__attribute__((constructor)) static void begin(void)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	_setmode(_fileno(stdin), _O_BINARY);
	_setmode(_fileno(stdout), _O_BINARY);
}

// The table of a class that is only a base for others leads here. The library of C++ has this function, but MinGW can be there without that library, and
// nothing else of it is needed.
void __cxa_pure_virtual(void) { abort(); }
