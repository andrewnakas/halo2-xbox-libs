// A file, or a section of the executable, from which the sound library can load effects (XAudioDownloadEffectsImage). These are functions of src/xapilib:
// whatever name the library asks for, it gets the one file that there is.
#include "system.h"
#include "win32_values.h"
#include "win32_functions.h"
#include <string.h>

static HANDLE const k_file_handle = (HANDLE)1;

static HANDLE open_file()
{
	if (g_system.file)
		return k_file_handle;
	SetLastError(ERROR_FILE_NOT_FOUND);
	return INVALID_HANDLE_VALUE;
}

extern "C"
{
	HANDLE __stdcall CreateFileA(const char *, dword, dword, void *, dword, dword, HANDLE) { return open_file(); }
	dword __stdcall GetFileSize(HANDLE, dword *) { return g_system.file_size; }

	int __stdcall ReadFile(HANDLE, void *to, dword size, dword *read, s_overlapped *)
	{
		*read = MIN(size, g_system.file_size);
		memcpy(to, g_system.file, *read);
		return 1;
	}

	int __stdcall CloseHandle(HANDLE) { return 1; }
	HANDLE __stdcall XGetSectionHandleA(const char *) { return open_file(); }
	dword __stdcall XGetSectionSize(HANDLE) { return g_system.file_size; }
	const void *__stdcall XLoadSectionByHandle(HANDLE) { return g_system.file; }
	long __stdcall XFreeSectionByHandle(HANDLE) { return 1; }
}
