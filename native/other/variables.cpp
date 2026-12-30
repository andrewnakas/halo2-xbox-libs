// What these files of src/other refer to and nobody here has, for whoever uses the heap outside of the console.
#include <stdarg.h>
#include <stdio.h>
#include "other_lib.h"

// The processor can load the next lines of its cache ahead, as every one of today can.
bool g_heap_use_prefetch = true;

// The heap prints a message before it gives up. The C library of the console needs tables of the executable for that, so this is the one of your compiler.
#undef vsnprintf                                        // native/libcmt/include/crt_names.h gives the name to the function of the console
extern "C" int crt_vsnprintf(char *text, size_t size, const char *format, va_list arguments)
{
	return vsnprintf(text, size, format, arguments);
}
