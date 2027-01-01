// How values.c gets at the file. Each system has a file of its own for that, open_executable_on_linux.c and open_executable_on_windows.cpp, because Windows
// gives a program its texts in the letters of one language only, unless it asks for all of them.
#pragma once

enum { k_path_room = 12288 };          // bytes: more than the longest path that these functions take

typedef enum e_opening
{
	_opening_good,
	_opening_unnamed,                  // no usable path, including a Windows path too long to convert
	_opening_missing,                  // missing file or a nonregular file on Linux
	_opening_folder,                   // it is a folder
	_opening_forbidden,                // it may not be read
} e_opening;

// Opens the file at `path`, or if that is null the one that the variable RETAIL_XBE of the environment names. `file` gets it if all is well, and `shown` the
// path as a text for the user.
#ifdef __cplusplus
extern "C"
#endif
e_opening open_executable(const char *path, FILE **file, char shown[k_path_room]);
