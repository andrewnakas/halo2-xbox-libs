// Saved games. Each has a folder, which is named by a hash of the game's name, and in it a file with the name itself. As two
// names can have one hash, that name is compared before a saved game is opened or deleted. Begin with XCreateSaveGame and
// XFindFirstSaveGame.
// @flags /O1 /Oi
#include "xapi_lib.h"
#include "layout_checks.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);
	unsigned int __cdecl wcslen(const WCHAR *);
	WCHAR *__cdecl wcsncpy(WCHAR *, const WCHAR *, unsigned int);
	int __cdecl wcscmp(const WCHAR *, const WCHAR *);
	WCHAR *__cdecl wcsstr(const WCHAR *, const WCHAR *);

	extern const char g_saved_game_metadata_name[];           // "\\SaveMeta.xbx": the file that holds the name of a saved game
	extern const char g_find_all_pattern[];                   // "*"
}

#define k_hash_digits 12
#define k_hash_prime 0xffffffffffc5            // the largest prime number below 2^48
#define k_hash_radix 0x10000                   // the hash takes the name as one long number, whose digits are the characters

#define k_kernel_path_size (k_path_size + 64)  // characters of a path with "\??\" in front, which needs only 4 of the 64
#define k_save_text_size 152                   // characters of the file with the name of a saved game
#define k_save_no_copy 1                       // flag of XCreateSaveGame: the file gets a line that forbids copies

struct s_find_save                           // 0x110 bytes
{
	DWORD magic;                             // k_find_save
	HANDLE find;                             // 0x4
	DWORD directory_length;                  // 0x8
	char directory[k_path_size];               // 0xc
};
CHECK_SIZE(s_find_save, 0x110);

#define k_meta_buffer 140                      // characters of the file that are looked at together
#define k_line_end_bytes 4                     // of k_line_end
#define k_metadata_name_length 13              // characters of g_saved_game_metadata_name

// Returns a number up to 15 as a hexadecimal digit, with capital letters.
// @retail 0x3309a4
extern "C" char WINAPI HexDigitToChar(int digit)
{
	return (char)(digit <= 9 ? digit + '0' : digit + ('A' - 10));
}

// Writes the folder name of a saved game to `text`: 12 hexadecimal digits, a hash of the game's name. The third parameter is the
// room in `text`, but nothing checks it.
// @retail 0x3309b8
extern "C" void WINAPI XapiSaveGameHashEncode(const WCHAR *name, char *text, DWORD)
{
	unsigned __int64 hash = 0;
	int i;

	for (i = 0; name[i] != 0; i++)
		hash = (hash * k_hash_radix + name[i]) % k_hash_prime;
	for (i = k_hash_digits - 1; i >= 0; i--)
		text[i] = HexDigitToChar((int)(hash >> ((k_hash_digits - 1 - i) * 4)) & 15);
	text[k_hash_digits] = 0;
}

// Reads the mark 0xfeff at the beginning of a text; `rewind` goes to the beginning first. Returns TRUE if two bytes could be read, whatever
// they are, and FALSE if not. As in the original the mark is only compared if the reading fails, and then with what is in `signature`
// by chance: so even then the result can be TRUE.
// @retail 0x330a4a
extern "C" BOOL WINAPI XapiValidateAndSkipUnicodeSignature(HANDLE file, BOOL rewind)
{
	DWORD read;
	WORD signature;

	if (rewind)
		SetFilePointer(file, 0, 0, FILE_BEGIN);
	BOOL result;
	if ((!ReadFile(file, &signature, sizeof(signature), &read, 0) || read != sizeof(signature)) && signature != k_unicode_mark)
		result = FALSE;
	else
		result = TRUE;
	return result;
}

// Finds "name=value", also in the middle of a line, and copies the value, at most count - 1 characters. The file's position is
// after that line then. Returns FALSE if there is none, or if reading fails. A line that does not end within the buffer is
// skipped. As in the original only the first place that has the name is looked at, and if no '=' follows it there, a whole line
// is dropped before the search begins again: a value is missed if its line has the name once more in front of it. No 0 is put
// after what was read, so the search can run into what was in the buffer before; and lines that are in the buffer when the file
// has ended are not searched if a line was skipped in front of them.
// @retail 0x330a92
extern "C" BOOL WINAPI XapiFindValueInMetaFile(HANDLE file, const WCHAR *name, WCHAR *value, int count)
{
	WCHAR buffer[k_meta_buffer + 1];
	DWORD read, room, offset, bytes, name_length;
	BOOL skip_line, found, keep_buffer;
	WCHAR *fill, *text, *end;
	int length;
	DWORD rest;

	skip_line = FALSE;
	found = FALSE;
	fill = buffer;
	room = k_meta_buffer;
	keep_buffer = FALSE;
	name_length = wcslen(name);
	buffer[k_meta_buffer] = 0;
	for (;;)
	{
		// reads on, unless the buffer still has text that was not looked at. `bytes` is how much it holds
		if (!keep_buffer)
		{
			if (!ReadFile(file, fill, room * sizeof(WCHAR), &read, 0) || read == 0)
				break;
		}
		bytes = read + (fill - buffer) * sizeof(WCHAR);
		keep_buffer = FALSE;
		// Drops the line at the front, which is not needed anymore, and moves what is after it to the front. If its end is not in the
		// buffer, drops everything and goes on with the next part of the file.
		if (skip_line)
		{
			end = wcsstr(buffer, k_line_end);
			fill = buffer;
			room = k_meta_buffer;
			if (end == 0)
				continue;
			offset = (BYTE *)end - (BYTE *)buffer + k_line_end_bytes;
			if (offset < bytes)
			{
				rest = bytes - offset;
				memmove(buffer, (BYTE *)buffer + offset, rest);
				fill = (WCHAR *)((BYTE *)buffer + rest);
				room = k_meta_buffer - rest / sizeof(WCHAR);
			}
			skip_line = FALSE;
			continue;
		}
		// is "name=" in the buffer? If not, the line at the front is dropped, and the rest is looked at again
		text = wcsstr(buffer, name);
		if (text != 0 && text[name_length] == '=')
		{
			text = text + name_length + 1;
			end = wcsstr(text, k_line_end);
			if (end == 0)
			{
				skip_line = TRUE;
				fill = buffer;
				room = k_meta_buffer;
				continue;
			}
			// found: copies the value and sets the file back to the end of the line
			length = count - 1 < end - text ? count - 1 : end - text;
			wcsncpy(value, text, length);
			value[length] = 0;
			offset = (BYTE *)end - (BYTE *)buffer + k_line_end_bytes;
			if (offset < bytes)
				SetFilePointer(file, offset - bytes, 0, FILE_CURRENT);
			found = TRUE;
			break;
		}
		skip_line = TRUE;
		keep_buffer = TRUE;
	}
	return found;
}

// Fills in the rest of a search's record for a found folder: its path and the name of the saved game. `directory` is the path of
// the folder in which it was found, with a backslash at the end. Returns FALSE if it is no folder or has no such name.
// @retail 0x330c15
extern "C" BOOL WINAPI XapiFillInSaveGameData(s_find_save_data *data, const char *directory, DWORD directory_length)
{
	BOOL found = FALSE;
	DWORD name_length;
	int length;
	HANDLE file;

	if (0 == (data->file.attributes & FILE_ATTRIBUTE_DIRECTORY))
		return FALSE;
	// the path of the folder
	name_length = strlen(data->file.name);
	strcpy(data->directory, directory);
	strcpy(data->directory + directory_length, data->file.name);
	length = name_length + directory_length;
	if ((DWORD)length < k_path_size - 1)
	{
		data->directory[name_length + directory_length] = '\\';
		data->directory[name_length + directory_length + 1] = 0;
	}
	// the name, from the file in the folder; the path has the file's name at its end meanwhile
	if (length < k_path_size - k_metadata_name_length)
	{
		strcpy(data->directory + name_length + directory_length, g_saved_game_metadata_name);
		file = CreateFileA(data->directory, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
		if (file != INVALID_HANDLE_VALUE)
		{
			found = XapiValidateAndSkipUnicodeSignature(file, TRUE);
			if (found)
				found = XapiFindValueInMetaFile(file, k_name_key, data->display_name, k_display_name_size);
			CloseHandle(file);
		}
		data->directory[name_length + directory_length + 1] = 0;
	}
	return found;
}

// Checks that a file belongs to the saved game with this name. Returns 0 if so, ERROR_NO_MATCH if the file has another name or
// none, or the error if it cannot be opened. A missing file is made and stays empty.
// @retail 0x330d16
extern "C" DWORD WINAPI XapiVerifyGameName(const char *path, const WCHAR *name)
{
	WCHAR text[k_display_name_size];
	DWORD error;
	HANDLE file = CreateFileA(path, GENERIC_READ | SYNCHRONIZE, 0, 0, OPEN_ALWAYS, FILE_ATTRIBUTE_SYSTEM, 0);
	error = 0;
	if (file != INVALID_HANDLE_VALUE)
	{
		if (!XapiValidateAndSkipUnicodeSignature(file, TRUE) || !XapiFindValueInMetaFile(file, k_name_key, text, k_display_name_size)
			|| wcscmp(text, name) != 0)
			error = ERROR_NO_MATCH;
		CloseHandle(file);
	}
	else
		error = GetLastError();
	return error;
}

// Sets the time of a folder's last change to now. A failure is ignored.
// @retail 0x330d96
extern "C" void WINAPI XapiTouchDirectoryTimestamp(const char *path)
{
	FILE_BASIC_INFORMATION basic;
	IO_STATUS_BLOCK io;
	HANDLE directory = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, k_share_read_write, 0, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, 0);
	if (directory != INVALID_HANDLE_VALUE)
	{
		memset(&basic, 0, sizeof(basic));
		KeQuerySystemTime(&basic.LastWriteTime);
		NtSetInformationFile(directory, &io, &basic, sizeof(basic), FileBasicInformation);
		CloseHandle(directory);
	}
}

// Checks whether the folder `path`, which is `length` characters long, belongs to the saved game `name`: `error` becomes 0 or the error
// code of XapiVerifyGameName. `start` is where the drive letter is in the path. Afterward the path is as before. As an inline function
// this gives XCreateSaveGame other code.
#define VERIFY_SAVED_GAME(error, path, length, start, name) \
	{ \
		strcpy(path + length, g_saved_game_metadata_name); \
		error = XapiVerifyGameName(path + start, name); \
		path[length] = 0; \
	}

// The steps of XCreateSaveGame. In all of them `path` is the folder of the saved game, `length` characters long.

// Says whose folder it is that could not be made because of `error`: returns 0 if it is there already and belongs to the saved game `name`,
// else the error code of XapiVerifyGameName, or ERROR_NO_MATCH if it is not there.
__forceinline DWORD check_folder(char *path, DWORD length, const WCHAR *name, DWORD error)
{
	DWORD name_error = ERROR_NO_MATCH;
	if (error == ERROR_ALREADY_EXISTS)
		VERIFY_SAVED_GAME(name_error, path, length, 0, name)
	return name_error;
}

// Makes the file for the name in a new folder and opens it. Returns the kernel's status.
__forceinline NTSTATUS create_name_file(HANDLE *file, char *path, DWORD length)
{
	OBJECT_STRING string;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	LARGE_INTEGER allocation;
	NTSTATUS status;

	strcpy(path + length, g_saved_game_metadata_name);
	set_path(&attributes, &string, path, ObDosDevicesDirectory());
	allocation.QuadPart = 1;
	status = NtCreateFile(file, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &attributes, &io, &allocation, FILE_ATTRIBUTE_SYSTEM, 0,
		FILE_OPEN_IF, k_open_write_through);
	path[length] = 0;
	return status;
}

// Writes to `text` what that file will hold: a line with the name, and with k_save_no_copy one that forbids copies. Returns its size in bytes.
__forceinline DWORD make_name_text(WCHAR *text, const WCHAR *name, DWORD flags)
{
	_snwprintf(text, k_save_text_size, flags & k_save_no_copy ? L"%lc%ls%lc%ls%ls%ls" : L"%lc%ls%lc%ls%ls",
		k_unicode_mark, k_name_key, '=', name, k_line_end, L"NoCopy=1\r\n");
	return wcslen(text) * sizeof(WCHAR);
}

// Copies the path to the caller's `result`, with a backslash at the end if there is room. Does nothing if `result` is 0.
__forceinline void give_path(const char *path, DWORD length, char *result, UINT result_size)
{
	if (result != 0)
	{
		lstrcpynA(result, path, result_size);
		if (length < result_size - 1)
		{
			result[length] = '\\';
			result[length + 1] = 0;
		}
	}
}

// Makes or opens the folder of a saved game. A new folder gets a file with the game's name, and with the flag k_save_no_copy a line
// that forbids copies. With `disposition` OPEN_EXISTING the folder must be there, with CREATE_NEW it must not (ERROR_ALREADY_EXISTS);
// all other numbers accept both. A folder that is there and belongs to the name gets the present time as that of its last change,
// except with OPEN_EXISTING; as in the original it does so even with CREATE_NEW, which then fails. `result` gets the path, with a
// backslash if there is room, and may be 0; but `result_size` must not be 0 then: as in the original there seems to be room in that case,
// and the backslash is written after the end. Returns 0 or an error code. If the folder belongs to another name, that is ERROR_NO_MATCH
// with OPEN_EXISTING, else ERROR_CANNOT_MAKE.
// @retail 0x330df2
extern "C" DWORD WINAPI XCreateSaveGame(const char *root, const WCHAR *name, DWORD disposition, DWORD flags, char *result, UINT result_size)
{
	WCHAR text[k_save_text_size];
	char path[k_path_size];
	HANDLE file;
	DWORD length, left;
	NTSTATUS status;
	DWORD error = 0, name_error;

	strcpy(path, root);
	length = strlen(path);
	XapiSaveGameHashEncode(name, path + length, k_path_size - k_metadata_name_length - length);
	length = strlen(path);
	// opens a saved game, makes the folder of a new one, or finds that there is one already
	if (disposition == OPEN_EXISTING)
	{
		VERIFY_SAVED_GAME(error, path, length, 0, name)
		if (error != 0)
			return error;
	}
	else if (!CreateDirectoryA(path, 0))
	{
		error = GetLastError();
		name_error = check_folder(path, length, name, error);
		if (error == ERROR_ALREADY_EXISTS)
		{
			if (name_error == 0)
				XapiTouchDirectoryTimestamp(path);
			else
				return ERROR_CANNOT_MAKE;
		}
		if (disposition == CREATE_NEW || name_error != 0)
			goto done;
		error = 0;
	}
	else
	{
		// the folder is new: writes the file with the name
		status = create_name_file(&file, path, length);
		if (!NT_SUCCESS(status))
		{
			error = RtlNtStatusToDosError(status);
			RemoveDirectoryA(path);
			return error;
		}
		// As in the original the next write after one that was short begins at the start of the text again, not after what is written.
		left = make_name_text(text, name, flags);
		while (left != 0)
		{
			DWORD written;
			if (!WriteFile(file, text, left, &written, 0))
			{
				error = GetLastError();
				CloseHandle(file);
				RemoveDirectoryA(path);              // as in the original this cannot work: the file is still in the folder, so the unfinished saved game stays
				return error;
			}
			left -= written;
		}
		CloseHandle(file);
	}
	// the path for the caller
	if (error == 0)
	{
		give_path(path, length, result, result_size);
		return 0;
	}
done:
	return error;
}

// Deletes a saved game. Returns 0 or an error code, ERROR_NO_MATCH if the folder belongs to another name.
// @retail 0x331055
extern "C" DWORD WINAPI XDeleteSaveGame(const char *root, const WCHAR *name)
{
	char path[k_kernel_path_size];           // of the kernel, with "\??\" in front of the drive letter
	DWORD start;
	DWORD length, error;

	strcpy(path, "\\??\\");
	start = strlen(path);
	strcpy(path + start, root);
	length = strlen(path);
	XapiSaveGameHashEncode(name, path + length, sizeof(path) - k_metadata_name_length - length);
	length = strlen(path);
	VERIFY_SAVED_GAME(error, path, length, start, name)
	if (error == 0)
	{
		path[length] = '\\';
		path[length + 1] = 0;
		error = RtlNtStatusToDosError(XapiNukeDirectory(path, 0));
	}
	return error;
}

// Goes on with a search until a folder is a saved game, and fills in `data`. Returns FALSE if there is none. Handle and length
// come by reference only for the compiler.
__forceinline BOOL find_next_usable(const HANDLE &find, s_find_save_data *data, const char *directory, const DWORD &directory_length)
{
	BOOL more = FindNextFileA(find, &data->file);
	while (more)
	{
		if (XapiFillInSaveGameData(data, directory, directory_length))
			break;
		more = FindNextFileA(find, &data->file);
	}
	return more;
}

// Finds the first saved game below `root`, which ends with a backslash, and fills in `data`. Returns a handle for
// XFindNextSaveGame and XFindClose, or INVALID_HANDLE_VALUE if there is none or no memory for the record of the search.
// @retail 0x331125
extern "C" HANDLE WINAPI XFindFirstSaveGame(const char *root, s_find_save_data *data)
{
	char path[k_path_size];
	DWORD length;
	HANDLE find;
	s_find_save *save;
	BOOL more;

	strcpy(path, root);
	length = strlen(path);
	strcpy(path + length, g_find_all_pattern);
	find = FindFirstFileA(path, &data->file);
	if (find != INVALID_HANDLE_VALUE)
	{
		if (!XapiFillInSaveGameData(data, root, length))
		{
			more = find_next_usable(find, data, root, length);
			if (!more)
			{
				CloseHandle(find);
				find = INVALID_HANDLE_VALUE;
				SetLastError(ERROR_NO_MORE_FILES);
			}
		}
		// the handle for the caller is a record with that of the kernel
		if (find != INVALID_HANDLE_VALUE)
		{
			save = (s_find_save *)XMemAlloc(sizeof(*save), k_memory_attributes);
			if (save != 0)
			{
				save->magic = k_find_save;
				save->find = find;
				save->directory_length = length;
				lstrcpynA(save->directory, root, k_path_size);
				find = save;
			}
			else
			{
				CloseHandle(find);
				find = INVALID_HANDLE_VALUE;
				SetLastError(ERROR_NOT_ENOUGH_MEMORY);
			}
		}
	}
	return find;
}

// Finds the next saved game of a search. Returns FALSE if there is none.
// @retail 0x33122f
extern "C" BOOL WINAPI XFindNextSaveGame(s_find_save *save, s_find_save_data *data)
{
	return find_next_usable(save->find, data, save->directory, save->directory_length);
}
