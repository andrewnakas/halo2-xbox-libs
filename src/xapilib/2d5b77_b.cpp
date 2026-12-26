// Base library: reading a setting of the console; the callers are in another file.
// @flags /O1 /Oi
#include "xapi_lib.h"

DWORD WINAPI XQueryValue(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length)
{
	return RtlNtStatusToDosError(function_2d6f9c(index, type, value, size, length));
}
