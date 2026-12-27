// Finding installed content on the disk: begin with XFindFirstContent. XFindClose also ends a search for saved games.
// @flags /O1 /Oi
#include "xapi_lib.h"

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

#define LANGUAGE_JAPANESE 2

#define CONTENT_NAME_LENGTH 16               // the folder's name is the content's number in hexadecimal digits

#define LINE_BUFFER 141                      // characters; longer lines are skipped
#define SEEN_DEFAULT 1                       // which sections have come
#define SEEN_LANGUAGE 2
#define HAS_VALUE 4

struct s_find_content                        // 0x114 bytes
{
	DWORD magic;                             // FIND_CONTENT
	HANDLE find;                             // 0x4: the folder that is searched
	DWORD kind_bits;                         // 0x8
	DWORD directory_length;                  // 0xc
	char directory[PATH_SIZE];               // 0x10: its path, with a backslash at the end
};

struct s_find_other                          // nothing in this library makes one
{
	DWORD magic;                             // FIND_OTHER
	DWORD unknown_4[2];
	HANDLE find;                             // 0xc
};

// Finds the value of `name` in a text with lines "name=value" in the sections "[Default]" and "[<language>]"; the language's
// value wins. `left` is the text's length in bytes and is counted down, `count` the room in `value` in characters, and language
// 0 means the owner's. FALSE if the name does not occur.
// @retail 0x3303f9
extern "C" BOOL WINAPI XapiGetLocalizedMetadataValue(HANDLE file, DWORD *left, DWORD language, const WCHAR *name, WCHAR *value, int count)
{
	WCHAR buffer[LINE_BUFFER + 1];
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
		found = SEEN_LANGUAGE;
	}
	other_section = language == LANGUAGE_JAPANESE ? L"[JP]" : 0;      // besides "[JA]"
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
				if ((found & (SEEN_DEFAULT | SEEN_LANGUAGE)) == (SEEN_DEFAULT | SEEN_LANGUAGE))
					return FALSE;
				in_section = FALSE;
				if (_wcsicmp(line, L"[Default]") == 0)
				{
					found |= SEEN_DEFAULT;
					in_section = TRUE;
				}
				else if (_wcsicmp(line, section) == 0 || (other_section != 0 && _wcsicmp(line, other_section) == 0))
				{
					found |= SEEN_LANGUAGE;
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
					if (found & SEEN_LANGUAGE)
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

// Adds to a found folder what its signed file says: offering, kind and name. FALSE if this is no usable content, or if none of
// its bits is in `kind_bits`; 0 accepts all.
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
	if (name_length != CONTENT_NAME_LENGTH)
		return FALSE;
	strcpy(data->directory, directory);
	strcpy(data->directory + directory_length, data->file.name);
	length = name_length + directory_length;
	if ((DWORD)length < PATH_SIZE - 1)
	{
		data->directory[name_length + directory_length] = '\\';
		data->directory[name_length + directory_length + 1] = 0;
	}
	if (length < PATH_SIZE - 16)              // room for g_found_content_metadata_name
	{
		strcpy(data->directory + name_length + directory_length, g_found_content_metadata_name);
		file = CreateFileA(data->directory, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
		if (file != INVALID_HANDLE_VALUE)
		{
			valid = ReadFile(file, &header, sizeof(header), &read, 0) && read == sizeof(header);
			if (valid)
				valid = header.magic == CONTENT_FILE_MAGIC;
			if (valid)
			{
				data->offering_low = header.offering_low;
				data->offering_high = header.offering_high;
				data->kind_bits = header.kind_bits;
				valid = header.flags & CONTENT_USABLE;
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
					valid = XapiGetLocalizedMetadataValue(file, &left, 0, NAME_KEY, data->display_name, DISPLAY_NAME_SIZE);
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
	char path[PATH_SIZE];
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
			content = (s_find_content *)title_allocate_012280(sizeof(*content), MEMORY_ATTRIBUTES);
			if (content != 0)
			{
				content->magic = FIND_CONTENT;
				content->find = find;
				content->kind_bits = kind_bits;
				content->directory_length = length;
				lstrcpynA(content->directory, path, PATH_SIZE);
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
	case FIND_CONTENT:
	case FIND_SAVE:
		handle = ((s_find_content *)find)->find;
		break;
	case FIND_OTHER:
		handle = ((s_find_other *)find)->find;
		break;
	case FIND_NICK:
		title_free_0122c0(find, MEMORY_ATTRIBUTES);
		result = TRUE;
	default:
		return result;
	}
	title_free_0122c0(find, MEMORY_ATTRIBUTES);
	return CloseHandle(handle);
}
