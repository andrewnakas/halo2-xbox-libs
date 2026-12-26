// C runtime: a file handle becomes text or binary; returns what it was.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>
#include <fcntl.h>

#define FILE_HANDLE(file) (&data_563a60[(file) >> 5][(file) & 0x1f])

extern "C" int __cdecl _setmode_lk(int file, int mode)
{
	int was_text = FILE_HANDLE(file)->flags & 0x80;
	if (mode == _O_BINARY)
		FILE_HANDLE(file)->flags &= ~0x80;
	else if (mode == _O_TEXT)
		FILE_HANDLE(file)->flags |= 0x80;
	else
	{
		*function_3250e5() = EINVAL;
		return -1;
	}
	return was_text ? _O_TEXT : _O_BINARY;
}
