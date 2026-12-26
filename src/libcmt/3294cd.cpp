// C runtime: the length of a file.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>
#include <fcntl.h>

#pragma intrinsic(memset)

extern "C"
{
	unsigned long *__cdecl function_3250ee();           // address of the system's error
	long __cdecl _get_osfhandle(int);
	int __cdecl _write_lk(int, const void *, unsigned int);
	long __cdecl _lseek_lk(int, long, int);
	int __cdecl _setmode_lk(int, int);
	int __stdcall SetEndOfFile(long handle);
	unsigned long __stdcall GetLastError();
}

extern "C" int __cdecl _chsize_lk(int file, long size)
{
	char zeros[0x1000];
	int result = 0;
	long position, end, missing;
	int mode, part;
	if ((position = _lseek_lk(file, 0, SEEK_CUR)) == -1 || (end = _lseek_lk(file, 0, SEEK_END)) == -1)
		return -1;
	missing = size - end;
	if (missing > 0)
	{
		memset(zeros, 0, sizeof(zeros));
		mode = _setmode_lk(file, _O_BINARY);
		do
		{
			part = missing >= (long)sizeof(zeros) ? (long)sizeof(zeros) : missing;
			if ((part = _write_lk(file, zeros, part)) == -1)
			{
				if (*function_3250ee() == 5)
					*function_3250e5() = EACCES;
				result = -1;
				break;
			}
			missing -= part;
		} while (missing > 0);
		_setmode_lk(file, mode);
	}
	else if (missing < 0)
	{
		_lseek_lk(file, size, SEEK_SET);
		result = SetEndOfFile(_get_osfhandle(file)) ? 0 : -1;
		if (result == -1)
		{
			*function_3250e5() = EACCES;
			*function_3250ee() = GetLastError();
		}
	}
	_lseek_lk(file, position, SEEK_SET);
	return result;
}
