// What the graphics library asks of the base library and of the game, and what it does with the processor itself. For a port this is, besides the kernel,
// what it has to give. Here each asks the test, see native/d3d8/tests/graphics_console.py.
#include <stdarg.h>
#include <stdio.h>
#include "console.h"
#include "conio.h"

// Takes any arguments, as those of native/system/console/kernel.cpp do; no one has more
#define ASK(name) size_t name(size_t a, size_t b, size_t c, size_t d, size_t e) { return ask(#name, a, b, c, d, e); }

extern "C"
{
	// memory: the last one is a function of the game
	ASK(XMemAllocDefault)
	ASK(XMemFreeDefault)
	ASK(XMemFree)

	// for the films of film.cpp
	ASK(GetDiskFreeSpaceExA)
	// The second argument has 64 bits. Where addresses have as many it is one value, else it is two; an ARM puts these where no loose one would be
#if __SIZEOF_POINTER__ == 8
	ASK(SetFilePointerEx)
#else
	size_t SetFilePointerEx(size_t file, qword distance, size_t position, size_t method)
	{
		return ask("SetFilePointerEx", file, (dword)distance, (dword)(distance >> 32), position, method);
	}
#endif
	ASK(SetEndOfFile)
	ASK(GetLastError)
	ASK(QueryPerformanceCounter)
	ASK(QueryPerformanceFrequency)
	ASK(WaitForSingleObject)
	ASK(Sleep)

	int _vsnprintf(char *text, size_t size, const char *format, va_list arguments) { return vsnprintf(text, size, format, arguments); }
}

// instructions and ports of the console
unsigned int read_processor_clock() { return ask("read_processor_clock"); }
void debugger_stops() { ask("debugger_stops"); }
unsigned int _inp(unsigned short port) { return ask("port_in", port); }
unsigned int _outp(unsigned short port, unsigned int value) { return ask("port_out", port, value); }
