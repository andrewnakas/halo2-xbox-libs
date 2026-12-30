// Finding installed content on the disk: begin with XFindFirstContent. The name of a piece of content is in its signed file
// in several languages, and XapiGetLocalizedMetadataValue finds the right one. XFindClose also ends a search for saved games.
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
	// two letters for each of the languages 1 to 9: English, Japanese, German, French, Spanish, Italian, Korean, Chinese (of Taiwan), Portuguese
	// (of Brazil)
	extern const WCHAR g_language_codes[];
}

#define k_language_japanese 2

#define k_content_name_length 16               // the folder's name is the content's number in hexadecimal digits
#define k_content_metadata_name_length 16              // characters of g_found_content_metadata_name
#define k_content_directory_length 3           // of g_content_directory, "$C\\"

#define k_line_buffer 141                      // characters; a line that does not fit with its end is skipped
#define k_language_limit 19                    // but g_language_codes has only 9 languages, see XapiGetLocalizedMetadataValue

// what XapiGetLocalizedMetadataValue has found so far
#define k_seen_default 1                       // the section "[Default]" has begun
#define k_seen_language 2                      // that of the language has begun, or there is none
#define k_has_default_value 4                  // the value of "[Default]" was copied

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
	DWORD unknown_4[2];                      // nothing here looks at them
	HANDLE find;                             // 0xc
};
CHECK_SIZE(s_find_other, 0x10);

// Finds the value of `name` in a text with lines "name=value" in the sections "[Default]" and "[<language>]". The language's value
// wins: one from "[Default]" counts only when the end of the text is reached, or at once if the language's section came before it.
// `left` is the length of the text in bytes and is counted down, `count` the room in `value` in characters with the 0 at the end, and
// `language` 0 means the owner's language. A failure to read counts as the end of the text. Returns FALSE if the name does not occur.
// As in the original it also returns FALSE, though `value` is written, if only "[Default]" has the name and the language's section and
// then a third one follow it. And a language of 10 to 19 is taken, as in the original, though g_language_codes ends with 9: the name
// of its section is made of what is in memory after that table.
// @retail 0x3303f9
extern "C" BOOL WINAPI XapiGetLocalizedMetadataValue(HANDLE file, DWORD *left, DWORD language, const WCHAR *name, WCHAR *value, int count)
{
	WCHAR buffer[k_line_buffer + 1];
	WCHAR section[10];
	DWORD read;
	DWORD seen = 0;
	BOOL in_wanted_section = FALSE;          // in "[Default]" or in that of the language
	BOOL cut = FALSE;                        // the beginning of this line is lost
	BOOL at_end = FALSE;
	const WCHAR *other_section;
	DWORD name_length;
	WCHAR *fill, *next, *line, *text;
	int length;
	DWORD room;

	// the names of the sections. Without a language only "[Default]" counts, as if it were the section of the language
	if (language == 0)
		language = XGetLanguage();
	if (language != 0 && language <= k_language_limit)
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
		seen = k_seen_language;
	}
	other_section = language == k_language_japanese ? L"[JP]" : 0;      // besides "[JA]"
	name_length = wcslen(name);
	fill = buffer;
	for (;;)
	{
		// Reads on after what is in the buffer. If the buffer is full and no line has ended in it, drops it all: this line is skipped.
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
			at_end = TRUE;                   // what is left is the last line
			next = fill;
process:
			// One line, from `line` to `next`, where its end is. The search below jumps here for each line that has ended, and after the
			// last read the code comes here with what is left.
			*next = 0;
			length = next - line;
			next += 2;
			if (cut)
				cut = FALSE;
			else if (*line == '[')
			{
				if ((seen & (k_seen_default | k_seen_language)) == (k_seen_default | k_seen_language))
					return FALSE;
				in_wanted_section = FALSE;
				if (_wcsicmp(line, L"[Default]") == 0)
				{
					seen |= k_seen_default;
					in_wanted_section = TRUE;
				}
				else if (_wcsicmp(line, section) == 0 || (other_section != 0 && _wcsicmp(line, other_section) == 0))
				{
					seen |= k_seen_language;
					in_wanted_section = TRUE;
				}
			}
			else if (in_wanted_section && _wcsnicmp(line, name, name_length) == 0)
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
					if (seen & k_seen_language)
						return TRUE;
					seen |= k_has_default_value;
				}
			}
		}
		if (at_end)
			return (seen & k_has_default_value) != 0;
		// looks for the end of the next line, from after the one before
		line = next;
		for (; next <= fill - 2; next++)
			if (wcsncmp(next, k_line_end, 2) == 0)
				break;
		if (next <= fill - 2)
			goto process;
		// what is left is the beginning of a line: moves it to the front
		memmove(buffer, line, (BYTE *)fill - (BYTE *)line);
		fill -= line - buffer;
	}
}

// Fills in the rest of a search's record for a found folder: its path, and from its signed file the number of the offering, the kind
// bits and the name. `directory` is the path of the folder in which it was found, with a backslash at the end. Returns FALSE if the
// folder's name does not have 16 characters, if there is no signed file with the flag k_content_usable, if the name of the content is
// not found (an empty one is good), or if none of its kind bits is in `kind_bits`, where 0 accepts all; `data` can be filled in part
// then. That the folder's name is the number of the offering is not checked, nor is the signature.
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
	// the path of the folder, with a backslash at the end if there is room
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
	if (length < k_path_size - k_content_metadata_name_length)
	{
		// the signed file in it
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
			// is it wanted, and does it have a name?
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

// Goes on with a search until a folder is content that fits, and fills in `data`. Returns FALSE if there is none. The numbers
// come by reference only for the compiler.
__forceinline BOOL find_next_usable(const HANDLE &find, s_find_content_data *data, const DWORD &kind_bits, const char *directory,
	const DWORD &directory_length)
{
	BOOL more = FindNextFileA(find, &data->file);
	while (more)
	{
		if (XapiFillInContentData(data, kind_bits, directory, directory_length))
			break;
		more = FindNextFileA(find, &data->file);
	}
	return more;
}

// Finds the first piece of content below `root`, which ends with a backslash, and fills in `data`. `kind_bits` is as for
// XapiFillInContentData. Returns a handle for XFindNextContent and XFindClose, or INVALID_HANDLE_VALUE if there is none or no
// memory for the record of the search.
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
	length += k_content_directory_length;
	if (find != INVALID_HANDLE_VALUE)
	{
		if (!XapiFillInContentData(data, kind_bits, path, length))
		{
			more = find_next_usable(find, data, kind_bits, path, length);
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
			content = (s_find_content *)XMemAlloc(sizeof(*content), k_memory_attributes);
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

// Finds the next piece of content of a search. Returns FALSE if there is none.
// @retail 0x33095a
extern "C" BOOL WINAPI XFindNextContent(s_find_content *content, s_find_content_data *data)
{
	return find_next_usable(content->find, data, content->kind_bits, content->directory, content->directory_length);
}

// Ends a search for content, for saved games, or one of the other two kinds, which nothing in this library begins. Returns FALSE
// if the record is of no known kind, which it leaves alone, or if the handle of the kernel in it cannot be closed; the record is
// freed even then, so the caller must not use it again.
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
		XMemFree(find, k_memory_attributes);
		result = TRUE;
		// falls through to the next case
	default:
		return result;
	}
	XMemFree(find, k_memory_attributes);
	return CloseHandle(handle);
}
