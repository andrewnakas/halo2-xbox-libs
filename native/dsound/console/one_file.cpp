// A file, or a section of the executable, from which the sound library can load effects (XAudioDownloadEffectsImage). These are functions of src/xapilib:
// whatever name the library asks for, it gets the one file that there is.
#include "system.h"
#include "win32_values.h"
#include "win32_functions.h"
#include <string.h>

#define ERROR_READ_FAULT 30                   // these two are Win32
#define ERROR_HANDLE_EOF 38

static HANDLE const k_file_handle = (HANDLE)1;

// Notes the error if there is this trouble with the file. Returns whether there is.
static bool has(uint32_t trouble, dword error)
{
	if (g_system.file_trouble == trouble)
		SetLastError(error);
	return g_system.file_trouble == trouble;
}

static HANDLE open_file()
{
	return has(_file_is_missing, ERROR_FILE_NOT_FOUND) ? INVALID_HANDLE_VALUE : k_file_handle;
}

static dword size_of_file()
{
	return has(_file_is_empty, ERROR_HANDLE_EOF) ? 0 : g_system.file_size;
}

extern "C"
{
	HANDLE __stdcall CreateFileA(const char *, dword, dword, void *, dword, dword, HANDLE) { return open_file(); }
	dword __stdcall GetFileSize(HANDLE, dword *) { return size_of_file(); }

	int __stdcall ReadFile(HANDLE, void *to, dword size, dword *read, s_overlapped *)
	{
		if (has(_file_cannot_be_read, ERROR_READ_FAULT))
			return 0;
		*read = MIN(size, g_system.file_size);
		memcpy(to, g_system.file, *read);
		return 1;
	}

	int __stdcall CloseHandle(HANDLE) { return 1; }
	HANDLE __stdcall XGetSectionHandleA(const char *) { return open_file(); }
	dword __stdcall XGetSectionSize(HANDLE) { return size_of_file(); }
	const void *__stdcall XLoadSectionByHandle(HANDLE) { return has(_file_cannot_be_read, ERROR_READ_FAULT) ? 0 : g_system.file; }
	long __stdcall XFreeSectionByHandle(HANDLE) { return 1; }
}
