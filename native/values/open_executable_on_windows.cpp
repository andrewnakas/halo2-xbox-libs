// In C++, because each C file that reads the headers of Windows would have some of their functions for the linker once more.
#include "open_executable.h"
#include "windows_functions.h"

extern "C" e_opening open_executable(const char *path, FILE **file, char shown[k_path_room])
{
	enum { k_letters = k_path_room / 3 };                  // one of UTF-16 takes at most three bytes in UTF-8
	static wchar_t wide[k_letters];
	DWORD length, attributes;

	if (path == NULL)
		length = GetEnvironmentVariableW(L"RETAIL_XBE", wide, k_letters);
	else if ((length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, k_letters)) == 0)
		length = MultiByteToWideChar(CP_ACP, 0, path, -1, wide, k_letters);         // no UTF-8, so it is in the letters of this Windows, such as `main` gets
	if (length == 0 || length >= k_letters || *wide == 0)
		return _opening_unnamed;
	WideCharToMultiByte(CP_UTF8, 0, wide, -1, shown, k_path_room, NULL, NULL);
	attributes = GetFileAttributesW(wide);
	if (attributes == INVALID_FILE_ATTRIBUTES)
		return GetLastError() == ERROR_ACCESS_DENIED ? _opening_forbidden : _opening_missing;
	if (attributes & FILE_ATTRIBUTE_DIRECTORY)
		return _opening_folder;
	*file = _wfopen(wide, L"rb");
	return *file != NULL ? _opening_good : _opening_forbidden;
}
