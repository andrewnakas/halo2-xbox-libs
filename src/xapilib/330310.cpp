// Base library: settings of the console, installed content and saved games on the disk, virtual memory, and the time.
// @flags /O1 /Oi
#include "xapi_lib.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);
	unsigned int __cdecl wcslen(const WCHAR *);
	WCHAR *__cdecl wcscpy(WCHAR *, const WCHAR *);
	WCHAR *__cdecl wcsncpy(WCHAR *, const WCHAR *, unsigned int);
	int __cdecl wcscmp(const WCHAR *, const WCHAR *);
	int __cdecl wcsncmp(const WCHAR *, const WCHAR *, unsigned int);
	WCHAR *__cdecl wcsstr(const WCHAR *, const WCHAR *);
	int __cdecl _wcsicmp(const WCHAR *, const WCHAR *);
	int __cdecl _wcsnicmp(const WCHAR *, const WCHAR *, unsigned int);

	extern FLOATING_SAVE_AREA data_55f0c0;
	extern const char data_416ef4[];         // "\\ContentMeta.xbx"
	extern const char data_416f34[];         // "$C\\*"
	extern const char data_416f40[];         // "$C\\"
	extern const char data_416fb8[];         // "\\SaveMeta.xbx"
	extern const char data_417040[];         // "*"
	extern const WCHAR data_416f84[];        // two letters for each language
}

#define PATH_SIZE 260
#define DISPLAY_NAME_SIZE 128
#define NAME_KEY L"Name"
#define LINE_END L"\r\n"
#define MEMORY_ATTRIBUTES 0x24830000

#define ERROR_MEMORY 8
#define ERROR_NO_MORE_FILES 18
#define ERROR_CANNOT_MAKE 82
#define ERROR_ALREADY_EXISTS 183
#define ERROR_WRONG_NAME 1169

// ---- settings

extern "C" DWORD WINAPI XGetVideoStandard(void)
{
	ULONG type, value;
	if (NT_SUCCESS(function_2d6f9c(XC_FACTORY_AV_REGION, &type, &value, sizeof(value), 0)))
		return ((BYTE *)&value)[1];
	return 0;
}

// the modes of high definition need the component cable, and a country without PAL
extern "C" DWORD WINAPI XGetVideoFlags(void)
{
	ULONG type, value;
	if (NT_SUCCESS(function_2d6f9c(XC_VIDEO, &type, &value, sizeof(value), 0)))
		value = (value >> 16) & 0x5f;
	else
		value = 0;
	switch (video_cable_kind())
	{
	case 1:
		if (XGetVideoStandard() != 3)
			break;
	default:
		value &= ~0xe;
	}
	return value;
}

extern "C" void WINAPI function_330382(void)
{
	KeSaveFloatingPointState((PKFLOATING_SAVE)&data_55f0c0);
}

extern "C" void WINAPI function_33038e(void)
{
	KeRestoreFloatingPointState((PKFLOATING_SAVE)&data_55f0c0);
}

int WINAPI XGetLanguage(void)
{
	ULONG type, value;
	if (NT_SUCCESS(function_2d6f9c(XC_LANGUAGE, &type, &value, sizeof(value), 0)))
	{
		if (value > 9)
			return 1;
		return value;
	}
	return 0;
}

extern "C" DWORD WINAPI XGetAutoLogonFlag(void)
{
	ULONG type, value;
	if (NT_SUCCESS(function_2d6f9c(XC_MISC, &type, &value, sizeof(value), 0)) && !(value & 4))
		return 1;
	return 2;
}

// ---- installed content

#define LINE_BUFFER 141
#define IN_DEFAULT 1
#define IN_LANGUAGE 2
#define HAS_VALUE 4

// reads the lines "name=value" of the sections "[Default]" and "[<language>]"; the language's value wins
extern "C" BOOL WINAPI XapiGetLocalizedMetadataValue(HANDLE file, DWORD *left, DWORD language, const WCHAR *name, WCHAR *value, int count)
{
	WCHAR buffer[LINE_BUFFER + 1];
	WCHAR section[10];
	DWORD read;
	DWORD found = 0;
	BOOL in_section = FALSE;
	BOOL cut = FALSE;
	BOOL last = FALSE;
	const WCHAR *other_section;
	DWORD name_length;
	WCHAR *fill, *next, *line, *text;
	int length;
	DWORD room;

	if (language == 0)
		language = XGetLanguage();
	if (language != 0 && language <= 19)
	{
		const WCHAR *code = &data_416f84[language * 2];
		section[0] = '[';
		section[1] = code[-2];
		section[2] = code[-1];
		section[3] = ']';
		section[4] = 0;
	}
	else
	{
		wcscpy(section, L"[Default]");
		found = IN_LANGUAGE;
	}
	other_section = language == 2 ? L"[JP]" : 0;
	name_length = wcslen(name);
	fill = buffer;
	for (;;)
	{
		room = &buffer[LINE_BUFFER] - fill;
		line = buffer;
		if (room == 0)
		{
			cut = TRUE;
			fill = buffer;
			continue;
		}
		if (room > *left / 2)
			room = *left / 2;
		if (room == 0 || !ReadFile(file, fill, room * 2, &read, 0))
			read = 0;
		*left -= read;
		fill += read / 2;
		if (read != 0)
			next = buffer;
		else
		{
			last = TRUE;
			next = fill;
process:
			*next = 0;
			length = next - line;
			next += 2;
			if (cut)
				cut = FALSE;
			else if (*line == '[')
			{
				if ((found & (IN_DEFAULT | IN_LANGUAGE)) == (IN_DEFAULT | IN_LANGUAGE))
					return FALSE;
				in_section = FALSE;
				if (_wcsicmp(line, L"[Default]") == 0)
				{
					found |= IN_DEFAULT;
					in_section = TRUE;
				}
				else if (_wcsicmp(line, section) == 0 || (other_section != 0 && _wcsicmp(line, other_section) == 0))
				{
					found |= IN_LANGUAGE;
					in_section = TRUE;
				}
			}
			else if (in_section && _wcsnicmp(line, name, name_length) == 0)
			{
				line += name_length;
				if (*line == '=')
				{
					text = line + 1;
					length += -1 - name_length;
					if (length > count - 1)
						length = count - 1;
					memcpy(value, text, length * 2);
					value[length] = 0;
					if (found & IN_LANGUAGE)
						return TRUE;
					found |= HAS_VALUE;
				}
			}
		}
		if (last)
			return (found >> 2) & 1;
		line = next;
		for (; next <= fill - 2; next++)
			if (wcsncmp(next, LINE_END, 2) == 0)
				break;
		if (next <= fill - 2)
			goto process;
		memmove(buffer, line, (BYTE *)fill - (BYTE *)line);
		fill -= line - buffer;
	}
}

extern "C" BOOL WINAPI XapiValidateAndSkipUnicodeSignature(HANDLE file, BOOL rewind);

extern "C" BOOL WINAPI XapiFillInContentData(s_find_content_data *data, DWORD flags, const char *directory, DWORD directory_length)
{
	s_content_header header;
	BOOL valid = FALSE;
	DWORD name_length;
	int length;
	HANDLE file;
	DWORD read, left;

	if (0 == (data->file.attributes & 0x10))
		return FALSE;
	name_length = strlen(data->file.name);
	if (name_length != 16)
		return FALSE;
	strcpy(data->directory, directory);
	strcpy(data->directory + directory_length, data->file.name);
	length = name_length + directory_length;
	if ((DWORD)length < PATH_SIZE - 1)
	{
		data->directory[name_length + directory_length] = '\\';
		data->directory[name_length + directory_length + 1] = 0;
	}
	if (length < PATH_SIZE - 16)
	{
		strcpy(data->directory + name_length + directory_length, data_416ef4);
		file = CreateFileA(data->directory, 0x80000000, 1, 0, 3, 0x80, 0);
		if (file != INVALID_HANDLE_VALUE)
		{
			valid = ReadFile(file, &header, sizeof(header), &read, 0) && read == sizeof(header);
			if (valid)
				valid = header.magic == 0x46534358;
			if (valid)
			{
				data->offering[0] = header.offering[0];
				data->offering[1] = header.offering[1];
				data->offering[2] = header.offering[2];
				valid = header.flags & 1;
			}
			if (valid && flags != 0)
				valid = header.offering[2] & flags;
			if (valid)
				valid = header.locations.size > 0 && SetFilePointer(file, header.locations.offset, 0, 0) != 0xffffffff;
			left = header.locations.size - 2;
			if (valid)
			{
				valid = XapiValidateAndSkipUnicodeSignature(file, FALSE);
				if (valid)
					valid = XapiGetLocalizedMetadataValue(file, &left, 0, NAME_KEY, data->display_name, DISPLAY_NAME_SIZE);
			}
			CloseHandle(file);
		}
		data->directory[name_length + directory_length] = 0;
	}
	return valid;
}

struct s_find_content                        // 0x114 bytes
{
	DWORD magic;
	HANDLE find;                             // 0x4
	DWORD flags;                             // 0x8
	DWORD directory_length;                  // 0xc
	char directory[PATH_SIZE];               // 0x10
};

struct s_find_save                           // 0x110 bytes
{
	DWORD magic;
	HANDLE find;                             // 0x4
	DWORD directory_length;                  // 0x8
	char directory[PATH_SIZE];               // 0xc
};

struct s_find_other
{
	DWORD magic;
	DWORD unknown_4[2];
	HANDLE find;                             // 0xc
};

#define FIND_CONTENT 0x434f4e54
#define FIND_SAVE 0x53425645
#define FIND_NOTHING 0x4e49434b
#define FIND_OTHER 0xbe4bea00

extern "C" HANDLE WINAPI XFindFirstContent(const char *root, DWORD flags, s_find_content_data *data)
{
	char path[PATH_SIZE];
	DWORD length;
	HANDLE find;
	s_find_content *content;
	BOOL more;

	strcpy(path, root);
	length = strlen(path);
	strcpy(path + length, data_416f34);
	find = FindFirstFileA(path, &data->file);
	strcpy(path, root);
	strcpy(path + length, data_416f40);
	length += 3;
	if (find != INVALID_HANDLE_VALUE)
	{
		if (!XapiFillInContentData(data, flags, path, length))
		{
			more = FindNextFileA(find, &data->file);
			while (more)
			{
				if (XapiFillInContentData(data, flags, path, length))
					break;
				more = FindNextFileA(find, &data->file);
			}
			if (!more)
			{
				CloseHandle(find);
				find = INVALID_HANDLE_VALUE;
				SetLastError(ERROR_NO_MORE_FILES);
			}
		}
		if (find != INVALID_HANDLE_VALUE)
		{
			content = (s_find_content *)function_012280(sizeof(*content), MEMORY_ATTRIBUTES);
			if (content != 0)
			{
				content->magic = FIND_CONTENT;
				content->find = find;
				content->flags = flags;
				content->directory_length = length;
				lstrcpynA(content->directory, path, PATH_SIZE);
				find = content;
			}
			else
			{
				CloseHandle(find);
				find = INVALID_HANDLE_VALUE;
				SetLastError(ERROR_MEMORY);
			}
		}
	}
	return find;
}

extern "C" BOOL WINAPI XFindNextContent(s_find_content *content, s_find_content_data *data)
{
	BOOL more = FindNextFileA(content->find, &data->file);
	while (more)
	{
		if (XapiFillInContentData(data, content->flags, content->directory, content->directory_length))
			break;
		more = FindNextFileA(content->find, &data->file);
	}
	return more;
}

// ---- saved games: a folder named by a hash of the game's name, with a file that holds the name

extern "C" char WINAPI HexDigitToChar(int digit)
{
	return (char)(digit <= 9 ? digit + '0' : digit + ('A' - 10));
}

extern "C" void WINAPI XapiSaveGameHashEncode(const WCHAR *name, char *text, DWORD)
{
	unsigned __int64 hash = 0;
	int i;

	for (i = 0; name[i] != 0; i++)
		hash = (hash * 0x10000 + name[i]) % 0xffffffffffc5;
	for (i = 11; i >= 0; i--)
		text[i] = HexDigitToChar((int)(hash >> ((11 - i) * 4)) & 15);
	text[12] = 0;
}

extern "C" BOOL WINAPI XapiValidateAndSkipUnicodeSignature(HANDLE file, BOOL rewind)
{
	DWORD read;
	WORD signature;

	if (rewind)
		SetFilePointer(file, 0, 0, 0);
	BOOL result;
	if ((!ReadFile(file, &signature, sizeof(signature), &read, 0) || read != sizeof(signature)) && signature != 0xfeff)
		result = FALSE;
	else
		result = TRUE;
	return result;
}

#define META_BUFFER 140

// the value behind "name=" at the start of a line; the file's position goes behind that line
extern "C" BOOL WINAPI XapiFindValueInMetaFile(HANDLE file, const WCHAR *name, WCHAR *value, int count)
{
	WCHAR buffer[META_BUFFER + 1];
	DWORD read, room, offset, bytes, name_length;
	BOOL skip_line, found, full;
	WCHAR *fill, *text, *end;
	int length;
	DWORD rest;

	skip_line = FALSE;
	found = FALSE;
	fill = buffer;
	room = META_BUFFER;
	full = FALSE;
	name_length = wcslen(name);
	buffer[META_BUFFER] = 0;
	for (;;)
	{
		if (!full)
		{
			if (!ReadFile(file, fill, room * 2, &read, 0) || read == 0)
				break;
		}
		bytes = read + (fill - buffer) * 2;
		full = FALSE;
		if (skip_line)
		{
			end = wcsstr(buffer, LINE_END);
			fill = buffer;
			room = META_BUFFER;
			if (end == 0)
				continue;
			offset = (BYTE *)end - (BYTE *)buffer + 4;
			if (offset < bytes)
			{
				rest = bytes - offset;
				memmove(buffer, (BYTE *)buffer + offset, rest);
				fill = (WCHAR *)((BYTE *)buffer + rest);
				room = META_BUFFER - rest / 2;
			}
			skip_line = FALSE;
			continue;
		}
		text = wcsstr(buffer, name);
		if (text != 0 && text[name_length] == '=')
		{
			text = text + name_length + 1;
			end = wcsstr(text, LINE_END);
			if (end == 0)
			{
				skip_line = TRUE;
				fill = buffer;
				room = META_BUFFER;
				continue;
			}
			length = count - 1 < end - text ? count - 1 : end - text;
			wcsncpy(value, text, length);
			value[length] = 0;
			offset = (BYTE *)end - (BYTE *)buffer + 4;
			if (offset < bytes)
				SetFilePointer(file, offset - bytes, 0, 1);
			found = TRUE;
			break;
		}
		skip_line = TRUE;
		full = TRUE;
	}
	return found;
}

extern "C" BOOL WINAPI XapiFillInSaveGameData(s_find_save_data *data, const char *directory, DWORD directory_length)
{
	BOOL found = FALSE;
	DWORD name_length;
	int length;
	HANDLE file;

	if (0 == (data->file.attributes & 0x10))
		return FALSE;
	name_length = strlen(data->file.name);
	strcpy(data->directory, directory);
	strcpy(data->directory + directory_length, data->file.name);
	length = name_length + directory_length;
	if ((DWORD)length < PATH_SIZE - 1)
	{
		data->directory[name_length + directory_length] = '\\';
		data->directory[name_length + directory_length + 1] = 0;
	}
	if (length < PATH_SIZE - 13)
	{
		strcpy(data->directory + name_length + directory_length, data_416fb8);
		file = CreateFileA(data->directory, 0x80000000, 1, 0, 3, 0x80, 0);
		if (file != INVALID_HANDLE_VALUE)
		{
			found = XapiValidateAndSkipUnicodeSignature(file, TRUE);
			if (found)
				found = XapiFindValueInMetaFile(file, NAME_KEY, data->display_name, DISPLAY_NAME_SIZE);
			CloseHandle(file);
		}
		data->directory[name_length + directory_length + 1] = 0;
	}
	return found;
}

extern "C" DWORD WINAPI XapiVerifyGameName(const char *path, const WCHAR *name)
{
	WCHAR text[DISPLAY_NAME_SIZE];
	DWORD error;
	HANDLE file = CreateFileA(path, 0x80100000, 0, 0, 4, 4, 0);
	error = 0;
	if (file != INVALID_HANDLE_VALUE)
	{
		if (!XapiValidateAndSkipUnicodeSignature(file, TRUE) || !XapiFindValueInMetaFile(file, NAME_KEY, text, DISPLAY_NAME_SIZE)
			|| wcscmp(text, name) != 0)
			error = ERROR_WRONG_NAME;
		CloseHandle(file);
	}
	else
		error = GetLastError();
	return error;
}

extern "C" void WINAPI XapiTouchDirectoryTimestamp(const char *path)
{
	FILE_BASIC_INFORMATION basic;
	IO_STATUS_BLOCK io;
	HANDLE directory = CreateFileA(path, 0xc0000000, 3, 0, 3, 0x2000000, 0);
	if (directory != INVALID_HANDLE_VALUE)
	{
		memset(&basic, 0, sizeof(basic));
		KeQuerySystemTime(&basic.LastWriteTime);
		NtSetInformationFile(directory, &io, &basic, sizeof(basic), FileBasicInformation);
		CloseHandle(directory);
	}
}

extern "C" DWORD WINAPI XCreateSaveGame(const char *root, const WCHAR *name, DWORD disposition, DWORD flags, char *result, UINT result_size)
{
	WCHAR text[152];
	char path[PATH_SIZE];
	OBJECT_STRING string;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	LARGE_INTEGER allocation;
	HANDLE file;
	DWORD length, left;
	NTSTATUS status;
	DWORD error = 0, wrong;

	strcpy(path, root);
	length = strlen(path);
	XapiSaveGameHashEncode(name, path + length, PATH_SIZE - 13 - length);
	length = strlen(path);
	if (disposition == 3)
	{
		strcpy(path + length, data_416fb8);
		error = XapiVerifyGameName(path, name);
		path[length] = 0;
		if (error != 0)
			return error;
	}
	else if (!CreateDirectoryA(path, 0))
	{
		error = GetLastError();
		wrong = ERROR_WRONG_NAME;
		if (error == ERROR_ALREADY_EXISTS)
		{
			strcpy(path + length, data_416fb8);
			wrong = XapiVerifyGameName(path, name);
			path[length] = 0;
			if (wrong == 0)
				XapiTouchDirectoryTimestamp(path);
			else
				return ERROR_CANNOT_MAKE;
		}
		if (disposition == 1 || wrong != 0)
			goto done;
		error = 0;
	}
	else
	{
		strcpy(path + length, data_416fb8);
		RtlInitAnsiString(&string, path);
		InitializeObjectAttributes(&attributes, &string, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
		allocation.QuadPart = 1;
		status = NtCreateFile(&file, 0xc0100000, &attributes, &io, &allocation, 4, 0, 3, 0x22);
		path[length] = 0;
		if (!NT_SUCCESS(status))
		{
			error = RtlNtStatusToDosError(status);
			RemoveDirectoryA(path);
			return error;
		}
		_snwprintf(text, 152, flags & 1 ? L"%lc%ls%lc%ls%ls%ls" : L"%lc%ls%lc%ls%ls", 0xfeff, NAME_KEY, '=', name, LINE_END, L"NoCopy=1\r\n");
		left = wcslen(text) * 2;
		while (left != 0)
		{
			DWORD written;
			if (!WriteFile(file, text, left, &written, 0))
			{
				error = GetLastError();
				CloseHandle(file);
				RemoveDirectoryA(path);
				return error;
			}
			left -= written;
		}
		CloseHandle(file);
	}
	if (error == 0)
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
		return 0;
	}
done:
	return error;
}

extern "C" DWORD WINAPI XDeleteSaveGame(const char *root, const WCHAR *name)
{
	char path[PATH_SIZE + 64];
	DWORD start;
	DWORD length, error;

	strcpy(path, "\\??\\");
	start = strlen(path);
	strcpy(path + start, root);
	length = strlen(path);
	XapiSaveGameHashEncode(name, path + length, sizeof(path) - 13 - length);
	length = strlen(path);
	strcpy(path + length, data_416fb8);
	error = XapiVerifyGameName(path + start, name);
	path[length] = 0;
	if (error == 0)
	{
		path[length] = '\\';
		path[length + 1] = 0;
		error = RtlNtStatusToDosError(XapiNukeDirectory(path, 0));
	}
	return error;
}

extern "C" HANDLE WINAPI XFindFirstSaveGame(const char *root, s_find_save_data *data)
{
	char path[PATH_SIZE];
	DWORD length;
	HANDLE find;
	s_find_save *save;
	BOOL more;

	strcpy(path, root);
	length = strlen(path);
	strcpy(path + length, data_417040);
	find = FindFirstFileA(path, &data->file);
	if (find != INVALID_HANDLE_VALUE)
	{
		if (!XapiFillInSaveGameData(data, root, length))
		{
			more = FindNextFileA(find, &data->file);
			while (more)
			{
				if (XapiFillInSaveGameData(data, root, length))
					break;
				more = FindNextFileA(find, &data->file);
			}
			if (!more)
			{
				CloseHandle(find);
				find = INVALID_HANDLE_VALUE;
				SetLastError(ERROR_NO_MORE_FILES);
			}
		}
		if (find != INVALID_HANDLE_VALUE)
		{
			save = (s_find_save *)function_012280(sizeof(*save), MEMORY_ATTRIBUTES);
			if (save != 0)
			{
				save->magic = FIND_SAVE;
				save->find = find;
				save->directory_length = length;
				lstrcpynA(save->directory, root, PATH_SIZE);
				find = save;
			}
			else
			{
				CloseHandle(find);
				find = INVALID_HANDLE_VALUE;
				SetLastError(ERROR_MEMORY);
			}
		}
	}
	return find;
}

extern "C" BOOL WINAPI XFindNextSaveGame(s_find_save *save, s_find_save_data *data)
{
	BOOL more = FindNextFileA(save->find, &data->file);
	while (more)
	{
		if (XapiFillInSaveGameData(data, save->directory, save->directory_length))
			break;
		more = FindNextFileA(save->find, &data->file);
	}
	return more;
}

extern "C" BOOL WINAPI XFindClose(void *find)
{
	HANDLE handle;
	BOOL result = FALSE;
	switch (*(DWORD *)find)
	{
	case FIND_CONTENT:
	case FIND_SAVE:
		handle = ((s_find_content *)find)->find;
		break;
	case FIND_OTHER:
		handle = ((s_find_other *)find)->find;
		break;
	case FIND_NOTHING:
		function_0122c0(find, MEMORY_ATTRIBUTES);
		result = TRUE;
	default:
		return result;
	}
	function_0122c0(find, MEMORY_ATTRIBUTES);
	return CloseHandle(handle);
}

// ---- memory

extern "C" void *WINAPI VirtualAlloc(void *address, SIZE_T size, DWORD type, DWORD protect)
{
	NTSTATUS status = NtAllocateVirtualMemory(&address, 0, &size, type, protect);
	if (NT_SUCCESS(status))
		return address;
	XapiSetLastNTError(status);
	return 0;
}

extern "C" BOOL WINAPI VirtualFree(void *address, SIZE_T size, DWORD type)
{
	NTSTATUS status;
	if ((type & 0x8000) && size != 0)
	{
		XapiSetLastNTError(0xc000000d);
		return FALSE;
	}
	status = NtFreeVirtualMemory(&address, &size, type);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

struct s_memory_status
{
	DWORD length;
	DWORD load;
	SIZE_T physical, physical_free;          // 0x8
	SIZE_T page_file, page_file_free;        // 0x10
	SIZE_T address_space, address_space_free;   // 0x18
};

extern "C" void WINAPI GlobalMemoryStatus(s_memory_status *status)
{
	MM_STATISTICS statistics;
	statistics.Length = sizeof(statistics);
	MmQueryStatistics(&statistics);
	status->length = sizeof(*status);
	status->load = 0;
	status->page_file = 0;
	status->page_file_free = 0;
	status->physical = statistics.TotalPhysicalPages << 12;
	status->physical_free = statistics.AvailablePages << 12;
	status->address_space = 0x7ffe0000;
	status->address_space_free = 0x7ffe0000 - statistics.VirtualMemoryBytesReserved;
}

extern "C" DWORD WINAPI XGetGameRegion(void)
{
	ULONG type, value;
	if (NT_SUCCESS(function_2d6f9c(XC_FACTORY_GAME_REGION, &type, &value, sizeof(value), 0)))
		return value;
	return 0;
}

// ---- time

struct s_user_settings                       // 0x100 bytes
{
	DWORD unknown_0;
	LONG bias;                               // 0x4
	BYTE standard_name[4];                   // 0x8
	BYTE daylight_name[4];                   // 0xc
	DWORD unknown_10[2];
	BYTE standard_date[4];                   // 0x18: month, day, day of the week, hour
	BYTE daylight_date[4];                   // 0x1c
	DWORD unknown_20[2];
	LONG standard_bias;                      // 0x28
	LONG daylight_bias;                      // 0x2c
	DWORD unknown_30[10];
	DWORD flags;                             // 0x58
	DWORD unknown_5c[41];
};

extern "C" void WINAPI XboxTimeZoneNameToWstr(const BYTE *name, WCHAR *text)
{
	for (int i = 0; i < 4; i++)
		*text++ = *name++;
	*text = 0;
}

extern "C" void WINAPI XboxTimeZoneDateToSystemTime(const BYTE *date, s_system_time *time)
{
	memset(time, 0, sizeof(*time));
	time->month = date[0];
	time->day = date[1];
	time->day_of_week = date[2];
	time->hour = date[3];
}

DWORD WINAPI XapipQueryTimeZoneInformation(s_time_zone *zone, BOOL *daylight)
{
	BYTE data[256];
	s_user_settings *settings = (s_user_settings *)data;
	ULONG type;
	DWORD error;

	error = XQueryValue(XC_MAX_OS, &type, data, sizeof(data), 0);
	if (error != 0)
		return error;
	zone->bias = settings->bias;
	XboxTimeZoneNameToWstr(settings->standard_name, zone->standard_name);
	XboxTimeZoneNameToWstr(settings->daylight_name, zone->daylight_name);
	XboxTimeZoneDateToSystemTime(settings->standard_date, &zone->standard_date);
	XboxTimeZoneDateToSystemTime(settings->daylight_date, &zone->daylight_date);
	zone->standard_bias = settings->standard_bias;
	zone->daylight_bias = settings->daylight_bias;
	if (daylight != 0)
		*daylight = ~(settings->flags >> 1) & 1;
	return 0;
}

// Milliseconds since the console started.
// @retail 0x3314b0
extern "C" DWORD WINAPI GetTickCount(void)
{
	return KeTickCount;
}

BOOL WINAPI FileTimeToSystemTime(const s_file_time *file_time, s_system_time *system_time)
{
	LARGE_INTEGER time;
	TIME_FIELDS fields;
	time.LowPart = file_time->low;
	time.HighPart = file_time->high;
	RtlTimeToTimeFields(&time, &fields);
	system_time->year = fields.Year;
	system_time->month = fields.Month;
	system_time->day = fields.Day;
	system_time->day_of_week = fields.Weekday;
	system_time->hour = fields.Hour;
	system_time->minute = fields.Minute;
	system_time->second = fields.Second;
	system_time->milliseconds = fields.Milliseconds;
	return TRUE;
}

BOOL WINAPI SystemTimeToFileTime(const s_system_time *system_time, s_file_time *file_time)
{
	LARGE_INTEGER time;
	TIME_FIELDS fields;
	fields.Year = system_time->year;
	fields.Month = system_time->month;
	fields.Day = system_time->day;
	fields.Hour = system_time->hour;
	fields.Minute = system_time->minute;
	fields.Second = system_time->second;
	fields.Milliseconds = system_time->milliseconds;
	if (!RtlTimeFieldsToTime(&fields, &time))
	{
		XapiSetLastNTError(0xc000000d);
		return FALSE;
	}
	file_time->low = time.LowPart;
	file_time->high = time.HighPart;
	return TRUE;
}

extern "C" LONG WINAPI CompareFileTime(const s_file_time *a, const s_file_time *b)
{
	ULARGE_INTEGER first, second;
	first.LowPart = a->low;
	first.HighPart = a->high;
	second.LowPart = b->low;
	second.HighPart = b->high;
	if (first.QuadPart < second.QuadPart)
		return -1;
	if (first.QuadPart > second.QuadPart)
		return 1;
	return 0;
}

// when the clocks change: either a fixed date, or "the n-th weekday of a month"
BOOLEAN WINAPI RtlpCutoverTimeToSystemTime(const s_system_time *cutover, LARGE_INTEGER *result, const LARGE_INTEGER *now, BOOLEAN this_year)
{
	s_system_time today;
	TIME_FIELDS wanted, actual;
	LARGE_INTEGER time;
	SHORT number, week, best;
	WORD weekday, month, year;
	BOOLEAN same_month;
	BOOLEAN ok;

	FileTimeToSystemTime((const s_file_time *)now, &today);
	if (cutover->year != 0)
	{
		if (!SystemTimeToFileTime(cutover, (s_file_time *)result))
			return FALSE;
		if (result->QuadPart < now->QuadPart)
			return FALSE;
		ok = TRUE;
		goto done;
	}
	number = cutover->day;
	if (number > 5 || number == 0)
		return FALSE;
	weekday = cutover->day_of_week;
	month = cutover->month;
	same_month = FALSE;
	if (!this_year)
	{
		if ((SHORT)month < today.month)
			year = today.year + 1;
		else if ((SHORT)month > today.month)
			year = today.year;
		else
		{
			year = today.year;
			same_month = TRUE;
		}
	}
	else
		year = today.year;
	wanted.Year = year;
	wanted.Month = month;
	wanted.Day = 1;
	wanted.Hour = cutover->hour;
	wanted.Minute = cutover->minute;
	wanted.Second = cutover->second;
	wanted.Milliseconds = cutover->milliseconds;
	wanted.Weekday = 0;
	while (RtlTimeFieldsToTime(&wanted, &time))
	{
		RtlTimeToTimeFields(&time, &actual);
		if (actual.Weekday > (SHORT)weekday)
		{
			wanted.Day += weekday - actual.Weekday + 7;
			best = wanted.Day;
		}
		else if (actual.Weekday < (SHORT)weekday)
		{
			wanted.Day += weekday - actual.Weekday;
			best = wanted.Day;
		}
		else
			best = wanted.Day;
		week = 1;
		while (week < number)
		{
			wanted.Day += 7;
			if (!RtlTimeFieldsToTime(&wanted, &time))
				break;
			RtlTimeToTimeFields(&time, &actual);
			week++;
			best = actual.Day;
		}
		wanted.Day = best;
		if (!RtlTimeFieldsToTime(&wanted, &time))
			return FALSE;
		if (same_month && (wanted.Day < today.day || (wanted.Day == today.day && time.QuadPart < now->QuadPart)))
		{
			same_month = FALSE;
			year++;
			wanted.Year = year;
			wanted.Month = month;
			wanted.Day = 1;
			wanted.Hour = cutover->hour;
			wanted.Minute = cutover->minute;
			wanted.Second = cutover->second;
			wanted.Milliseconds = cutover->milliseconds;
			wanted.Weekday = 0;
			continue;
		}
		*result = time;
		return TRUE;
	}
	return FALSE;
done:
	return ok;
}
