// What no source gives that is built here.
#include "xapi_lib.h"

// code_selector.asm: changes how far the processor may run code of the console's kernel. That is only done on a console; g_original_code_descriptor stays 0, so
// nobody calls this.
qword WINAPI XapiChangeCodeSelectorLimit(s_segment_descriptor)
{
	return 0;
}

// Exceptions: `__except` catches nothing here (native/port.h), so nobody asks for one.
extern "C" void *__cdecl _exception_info(void) { return 0; }
extern "C" unsigned long __cdecl _exception_code(void) { return 0; }
