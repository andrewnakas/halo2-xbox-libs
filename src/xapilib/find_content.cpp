// Finding installed content on the disk: begin with XFindFirstContent. XFindClose also ends a search for saved games.
// @flags /O1 /Oi
#include "xapi_lib.h"
#include "layout_checks.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);
	unsigned int __cdecl wcslen(const WCHAR *);
	WCHAR *__cdecl wcscpy(WCHAR *, const WCHAR *);
	int __cdecl wcsncmp(const WCHAR *, const WCHAR *, unsigned int);
	int __cdecl _wcsicmp(const WCHAR *, const WCHAR *);
	int __cdecl _wcsnicmp(const WCHAR *, const WCHAR *, unsigned int);

	extern const char g_found_content_metadata_name[];        // "\\ContentMeta.xbx" once more, for the search
	extern const char g_find_content_pattern[];               // "$C\\*"
	extern const char g_content_directory[];                  // "$C\\"
	extern const WCHAR g_language_codes[];                    // two letters for each of the languages 1 to 9
}

#define k_language_japanese 2

#define k_content_name_length 16               // the folder's name is the content's number in hexadecimal digits

#define k_line_buffer 141                      // characters; longer lines are skipped
#define k_seen_default 1                       // which sections have come
#define k_seen_language 2
#define k_has_value 4

struct s_find_content                        // 0x114 bytes
{
	DWORD magic;                             // k_find_content
	HANDLE find;                             // 0x4: the folder that is searched
	DWORD kind_bits;                         // 0x8
	DWORD directory_length;                  // 0xc
	char directory[k_path_size];               // 0x10: its path, with a backslash at the end
};
CHECK_SIZE(s_find_content, 0x114);

struct s_find_other                          // nothing in this library makes one
{
	DWORD magic;                             // k_find_other
	DWORD unknown_4[2];
	HANDLE find;                             // 0xc
};
CHECK_SIZE(s_find_other, 0x10);

// Finds the value of `name` in a text with lines "name=value" in the sections "[Default]" and "[<language>]"; the language's
// value wins. `left` is the text's length in bytes and is counted down, `count` the room in `value` in characters, and language
// 0 means the owner's. FALSE if the name does not occur; `value` can be written all the same.
// @retail 0x3303f9
extern "C" BOOL WINAPI XapiGetLocalizedMetadataValue(HANDLE file, DWORD *left, DWORD language, const WCHAR *name, WCHAR *value, int count)
{
	WCHAR buffer[k_line_buffer + 1];
	WCHAR section[10];
	DWORD read;
	DWORD found = 0;
	BOOL in_section = FALSE;
	BOOL cut = FALSE;                        // the beginning of this line is lost
	BOOL last = FALSE;
	const WCHAR *other_section;
	DWORD name_length;
	WCHAR *fill, *next, *line, *text;
	int length;
	DWORD room;

	if (language == 0)
		language = XGetLanguage();
	if (language != 0 && language <= 19)     // as in the original: the table has only nine
	{
		const WCHAR *code = &g_language_codes[language * 2];
		section[0] = '[';
		section[1] = code[-2];
		section[2] = code[-1];
		section[3] = ']';
		section[4] = 0;
	}
	else
	{
		wcscpy(section, L"[Default]");
		found = k_seen_language;
	}
	other_section = language == k_language_japanese ? L"[JP]" : 0;      // besides "[JA]"
	name_length = wcslen(name);
	fill = buffer;
	for (;;)
	{
		room = &buffer[k_line_buffer] - fill;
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
				// as in the original: FALSE also if "[Default]" had a value and only the language's section did not
				if ((found & (k_seen_default | k_seen_language)) == (k_seen_default | k_seen_language))
					return FALSE;
				in_section = FALSE;
				if (_wcsicmp(line, L"[Default]") == 0)
				{
					found |= k_seen_default;
					in_section = TRUE;
				}
				else if (_wcsicmp(line, section) == 0 || (other_section != 0 && _wcsicmp(line, other_section) == 0))
				{
					found |= k_seen_language;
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
					if (found & k_seen_language)
						return TRUE;
					found |= k_has_value;
				}
			}
		}
		if (last)
			return (found >> 2) & 1;
		line = next;
		for (; next <= fill - 2; next++)
			if (wcsncmp(next, k_line_end, 2) == 0)
				break;
		if (next <= fill - 2)
			goto process;
		memmove(buffer, line, (BYTE *)fill - (BYTE *)line);
		fill -= line - buffer;
	}
}

// Adds to a found folder what its signed file says: offering, kind and name. FALSE if this is no usable content, or if none of
// its bits is in `kind_bits`; 0 accepts all. The signature is not checked.
// @retail 0x330659
extern "C" BOOL WINAPI XapiFillInContentData(s_find_content_data *data, DWORD kind_bits, const char *directory, DWORD directory_length)
{
	s_content_header header;
	BOOL valid = FALSE;
	DWORD name_length;
	int length;
	HANDLE file;
	DWORD read, left;

	if (0 == (data->file.attributes & FILE_ATTRIBUTE_DIRECTORY))
		return FALSE;
	name_length = strlen(data->file.name);
	if (name_length != k_content_name_length)
		return FALSE;
	strcpy(data->directory, directory);
	strcpy(data->directory + directory_length, data->file.name);
	length = name_length + directory_length;
	if ((DWORD)length < k_path_size - 1)
	{
		data->directory[name_length + directory_length] = '\\';
		data->directory[name_length + directory_length + 1] = 0;
	}
	if (length < k_path_size - 16)              // room for g_found_content_metadata_name
	{
		strcpy(data->directory + name_length + directory_length, g_found_content_metadata_name);
		file = CreateFileA(data->directory, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
		if (file != INVALID_HANDLE_VALUE)
		{
			valid = ReadFile(file, &header, sizeof(header), &read, 0) && read == sizeof(header);
			if (valid)
				valid = header.magic == k_content_file_magic;
			if (valid)
			{
				data->offering_low = header.offering_low;
				data->offering_high = header.offering_high;
				data->kind_bits = header.kind_bits;
				valid = header.flags & k_content_usable;
			}
			if (valid && kind_bits != 0)
				valid = header.kind_bits & kind_bits;
			if (valid)
				valid = header.description.size > 0
					&& SetFilePointer(file, header.description.offset, 0, FILE_BEGIN) != INVALID_SET_FILE_POINTER;
			left = header.description.size - 2;      // without the mark 0xfeff
			if (valid)
			{
				valid = XapiValidateAndSkipUnicodeSignature(file, FALSE);
				if (valid)
					valid = XapiGetLocalizedMetadataValue(file, &left, 0, k_name_key, data->display_name, k_display_name_size);
			}
			CloseHandle(file);
		}
		data->directory[name_length + directory_length] = 0;      // without the backslash; XapiFillInSaveGameData leaves it
	}
	return valid;
}

// Finds the first piece of content below `root`, which ends with a backslash. Returns INVALID_HANDLE_VALUE if there is none.
// XFindClose ends the search.
// @retail 0x33080a
extern "C" HANDLE WINAPI XFindFirstContent(const char *root, DWORD kind_bits, s_find_content_data *data)
{
	char path[k_path_size];
	DWORD length;
	HANDLE find;
	s_find_content *content;
	BOOL more;

	strcpy(path, root);
	length = strlen(path);
	strcpy(path + length, g_find_content_pattern);
	find = FindFirstFileA(path, &data->file);
	strcpy(path, root);
	strcpy(path + length, g_content_directory);
	length += 3;                             // "$C\\"
	if (find != INVALID_HANDLE_VALUE)
	{
		if (!XapiFillInContentData(data, kind_bits, path, length))
		{
			more = FindNextFileA(find, &data->file);
			while (more)
			{
				if (XapiFillInContentData(data, kind_bits, path, length))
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
			content = (s_find_content *)title_allocate_012280(sizeof(*content), k_memory_attributes);
			if (content != 0)
			{
				content->magic = k_find_content;
				content->find = find;
				content->kind_bits = kind_bits;
				content->directory_length = length;
				lstrcpynA(content->directory, path, k_path_size);
				find = content;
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

// Finds the next piece of content. FALSE if there is none.
// @retail 0x33095a
extern "C" BOOL WINAPI XFindNextContent(s_find_content *content, s_find_content_data *data)
{
	BOOL more = FindNextFileA(content->find, &data->file);
	while (more)
	{
		if (XapiFillInContentData(data, content->kind_bits, content->directory, content->directory_length))
			break;
		more = FindNextFileA(content->find, &data->file);
	}
	return more;
}

// Ends a search for content, for saved games, or one of the other two kinds, which nothing in this library begins. FALSE if the
// handle is of no known kind.
// @retail 0x331276
extern "C" BOOL WINAPI XFindClose(void *find)
{
	HANDLE handle;
	BOOL result = FALSE;
	switch (*(DWORD *)find)
	{
	case k_find_content:
	case k_find_save:
		handle = ((s_find_content *)find)->find;
		break;
	case k_find_other:
		handle = ((s_find_other *)find)->find;
		break;
	case k_find_nick:
		title_free_0122c0(find, k_memory_attributes);
		result = TRUE;
	default:
		return result;
	}
	title_free_0122c0(find, k_memory_attributes);
	return CloseHandle(handle);
}
