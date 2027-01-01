// What each program for Windows has besides: native/build.py links this file with it.
#include "windows_functions.h"
#include <fcntl.h>
#include <float.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include "program_on_windows.h"

// Runs before `main`. Lets the program read and write bytes as they are: the C library of Windows takes the standard input and output for texts otherwise,
// puts a second byte in front of each end of a line, and sees the end of the input in a byte 1a. And a program that crashes ends at once: no window asks
// what to do about it.
__attribute__((constructor)) static void begin(void)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	_setmode(_fileno(stdin), _O_BINARY);
	_setmode(_fileno(stdout), _O_BINARY);
}

// A call through a pure virtual entry in a class table can lead here. The library of C++ has this function, but MinGW can be there without that library, and
// nothing else of it is needed.
void __cxa_pure_virtual(void) { abort(); }

#ifndef _WIN64
void free_low_addresses(void) {}
#else
// ---- with 64 bits: stacks above the first 4 gigabytes
//
// A source that keeps an address in 32 bits is wrong, but it works by chance if the address has no more of them. Where a stack lies is up to Windows: it can be
// as low as that. The program tries to reserve up to k_most_gaps free regions below 4 gigabytes. It starts a new thread and checks that its stack
// lies higher before calling `main`. A console can release the reservations with free_low_addresses.

enum { k_most_gaps = 64, k_unit = 0x10000 };           // Windows gives out addresses in units of 64 KB
static const size_t k_4_gigabytes = (size_t)1 << 32;
static void *g_gaps[k_most_gaps];                      // where nothing was, and what is taken now

static void take_low_addresses(void)
{
	MEMORY_BASIC_INFORMATION found;
	int count = 0;

	for (size_t at = k_unit; at < k_4_gigabytes && VirtualQuery((void *)at, &found, sizeof(found)) != 0; at = (size_t)found.BaseAddress + found.RegionSize)
	{
		const size_t first = (at + k_unit - 1) & ~(size_t)(k_unit - 1), end = min((size_t)found.BaseAddress + found.RegionSize, k_4_gigabytes);
		if (found.State == MEM_FREE && first < end && count < k_most_gaps)
			g_gaps[count++] = VirtualAlloc((void *)first, end - first, MEM_RESERVE, PAGE_NOACCESS);
	}
}

void free_low_addresses(void)
{
	for (int i = 0; i < k_most_gaps; i++)
	{
		if (g_gaps[i] != 0)
			VirtualFree(g_gaps[i], 0, MEM_RELEASE);
		g_gaps[i] = 0;
	}
}

struct s_main { int count; char **arguments; };
int __real_main(int count, char **arguments);          // that of the program

static DWORD WINAPI run_main(void *context)
{
	const struct s_main *own = (const struct s_main *)context;

	if ((size_t)&own < k_4_gigabytes)
	{
		fprintf(stderr, "the stack lies at %p, where an address that was cut would work by chance\n", (void *)&own);
		return 2;
	}
	_fpreset();                                        // MinGW gives a `long double` all of its bits, but only on the first thread
	return __real_main(own->count, own->arguments);
}

// The linker puts this in the place of `main` (native/build.py).
int __wrap_main(int count, char **arguments)
{
	struct s_main own = { count, arguments };
	DWORD result = 2;

	take_low_addresses();
	HANDLE thread = CreateThread(0, 0, run_main, &own, 0, 0);
	WaitForSingleObject(thread, INFINITE);
	GetExitCodeThread(thread, &result);
	return result;
}
#endif
