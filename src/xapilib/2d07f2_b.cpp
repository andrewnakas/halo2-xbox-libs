// Base library: giving back physical memory; the callers are in another file.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C" void WINAPI function_2d15ea(void *memory)
{
	MmFreeContiguousMemory(memory);
}
