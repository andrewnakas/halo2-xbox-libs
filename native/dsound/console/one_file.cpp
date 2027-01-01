// Give XAudioDownloadEffectsImage one simulated file. Every path and executable section refers to the same bytes.
// g_system.file_trouble selects the error to report when the library opens, measures or reads the file.
#include "system.h"
#include "win32_values.h"
#include "win32_functions.h"
#include <string.h>

#define ERROR_READ_FAULT 30                   // these two are Win32
#define ERROR_HANDLE_EOF 38

static HANDLE const k_file_handle = (HANDLE)1;

// Set the Win32 error and return true when the test requested this failure.
static bool file_error(uint32_t trouble, dword error)
{
	if (g_system.file_trouble == trouble)
		SetLastError(error);
	return g_system.file_trouble == trouble;
}

static HANDLE open_file()
{
	return file_error(_file_is_missing, ERROR_FILE_NOT_FOUND) ? INVALID_HANDLE_VALUE : k_file_handle;
}

static dword size_of_file()
{
	return file_error(_file_is_empty, ERROR_HANDLE_EOF) ? 0 : g_system.file_size;
}

extern "C"
{
	HANDLE __stdcall CreateFileA(const char *, dword, dword, void *, dword, dword, HANDLE) { return open_file(); }
	dword __stdcall GetFileSize(HANDLE, dword *) { return size_of_file(); }

	int __stdcall ReadFile(HANDLE, void *to, dword size, dword *read, s_overlapped *)
	{
		if (file_error(_file_cannot_be_read, ERROR_READ_FAULT))
			return 0;
		*read = MIN(size, g_system.file_size);
		memcpy(to, g_system.file, *read);
		return 1;
	}

	int __stdcall CloseHandle(HANDLE) { return 1; }
	HANDLE __stdcall XGetSectionHandleA(const char *) { return open_file(); }
	dword __stdcall XGetSectionSize(HANDLE) { return size_of_file(); }
	const void *__stdcall XLoadSectionByHandle(HANDLE) { return file_error(_file_cannot_be_read, ERROR_READ_FAULT) ? 0 : g_system.file; }
	long __stdcall XFreeSectionByHandle(HANDLE) { return 1; }
}
