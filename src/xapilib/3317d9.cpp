// Base library: local time, folders, finding files, the performance counter, and conversions between code pages.
// @flags /O1 /Oi /Ob1
#include "xapi_lib.h"

extern "C"
{
	unsigned int __cdecl wcslen(const WCHAR *);

	extern const signed char data_462ce0[256];   // how many bytes follow the first byte of a UTF-8 character
	extern const DWORD data_462cc8[6];       // what the marks of such a sequence add up to
	extern const DWORD data_462de0;          // the replacement character
	extern const DWORD data_462de4;          // the last character that fits into one word
	extern const DWORD data_462de8;          // the last character of UTF-16
	extern const int data_462dec;            // 10
	extern const DWORD data_462df0;          // 0x10000
	extern const DWORD data_462df4;          // 0x3ff
	extern const DWORD data_462df8;          // 0xd800
	extern const DWORD data_462dfc;          // 0xdc00
}

#define ERROR_PARAMETER 87
#define ERROR_BUFFER_TOO_SMALL 122
#define CODE_PAGE_7 65000
#define CODE_PAGE_8 65001
#define MINUTES(x) ((__int64)((x) * 60) * 10000000)

// ---- local time

extern "C" DWORD WINAPI GetTimeZoneInformation(s_time_zone *zone)
{
	BOOL daylight;
	LARGE_INTEGER now, standard, summer;
	__int64 bias, standard_start, summer_start;
	DWORD error;
	DWORD result = 0;

	error = XapipQueryTimeZoneInformation(zone, &daylight);
	if (error != 0)
	{
		SetLastError(error);
		return 0xffffffff;
	}
	if (!daylight)
	{
		zone->standard_bias = 0;
		memset(&zone->standard_date, 0, sizeof(zone->standard_date));
		zone->daylight_bias = 0;
		memset(&zone->daylight_date, 0, sizeof(zone->daylight_date));
		memset(zone->daylight_name, 0, sizeof(zone->daylight_name));
	}
	KeQuerySystemTime(&now);
	if (zone->standard_date.month != 0 && zone->daylight_date.month != 0
		&& RtlpCutoverTimeToSystemTime(&zone->standard_date, &standard, &now, TRUE)
		&& RtlpCutoverTimeToSystemTime(&zone->daylight_date, &summer, &now, TRUE))
	{
		bias = MINUTES(zone->bias);
		summer_start = summer.QuadPart + (MINUTES(zone->standard_bias) + bias);
		standard_start = standard.QuadPart + (MINUTES(zone->daylight_bias) + bias);
		if (summer_start < standard_start)
		{
			if (now.QuadPart >= summer_start && now.QuadPart < standard_start)
				result = 2;
			else
				result = 1;
		}
		else
		{
			if (now.QuadPart >= standard_start && now.QuadPart < summer_start)
				result = 1;
			else
				result = 2;
		}
	}
	return result;
}

extern "C" void WINAPI XapipGetTimeZoneBias(LARGE_INTEGER *result)
{
	s_time_zone zone;
	LONG bias;

	switch (GetTimeZoneInformation(&zone))
	{
	case 0:
		bias = zone.bias;
		break;
	case 1:
		bias = zone.bias + zone.standard_bias;
		break;
	case 2:
		bias = zone.bias + zone.daylight_bias;
		break;
	default:
		bias = 0;
		break;
	}
	result->QuadPart = MINUTES(bias);
}

extern "C" void WINAPI GetLocalTime(s_system_time *local)
{
	LARGE_INTEGER now, bias, time;
	TIME_FIELDS fields;

	KeQuerySystemTime(&now);
	XapipGetTimeZoneBias(&bias);
	time.QuadPart = now.QuadPart - bias.QuadPart;
	RtlTimeToTimeFields(&time, &fields);
	local->year = fields.Year;
	local->month = fields.Month;
	local->day_of_week = fields.Weekday;
	local->day = fields.Day;
	local->hour = fields.Hour;
	local->minute = fields.Minute;
	local->second = fields.Second;
	local->milliseconds = fields.Milliseconds;
}

extern "C" BOOL WINAPI FileTimeToLocalFileTime(const s_file_time *file_time, s_file_time *local)
{
	LARGE_INTEGER bias, time;
	XapipGetTimeZoneBias(&bias);
	time.LowPart = file_time->low;
	time.HighPart = file_time->high;
	time.QuadPart = time.QuadPart - bias.QuadPart;
	*local = *(s_file_time *)&time;
	return TRUE;
}

// ---- folders

BOOL WINAPI CreateDirectoryA(const char *path, void *security)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	IO_STATUS_BLOCK io;
	HANDLE directory;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtCreateFile(&directory, 0x100001, &attributes, &io, 0, 0x80, 3, 2, 0x4021);
	if (NT_SUCCESS(status))
	{
		NtClose(directory);
		return TRUE;
	}
	XapiSetLastNTError(status);
	return FALSE;
}

BOOL WINAPI RemoveDirectoryA(const char *path)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	IO_STATUS_BLOCK io;
	HANDLE directory;
	FILE_DISPOSITION_INFORMATION disposition;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtOpenFile(&directory, 0x110000, &attributes, &io, 7, 0x4021);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	disposition.DeleteFile = TRUE;
	status = NtSetInformationFile(directory, &io, &disposition, sizeof(disposition), FileDispositionInformation);
	NtClose(directory);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

// ---- finding files

#define DIRECTORY_BUFFER 0x148

extern "C" void WINAPI XapiDirectoryInformationToFindData(const FILE_DIRECTORY_INFORMATION *information, s_find_data *data)
{
	data->attributes = information->FileAttributes;
	data->creation = *(s_file_time *)&information->CreationTime;
	data->access = *(s_file_time *)&information->LastAccessTime;
	data->write = *(s_file_time *)&information->LastWriteTime;
	data->size_high = information->EndOfFile.HighPart;
	data->size_low = information->EndOfFile.LowPart;
	memcpy(data->name, information->FileName, information->FileNameLength);
	data->name[information->FileNameLength] = 0;
	data->short_name[0] = 0;
}

HANDLE WINAPI FindFirstFileA(const char *path, s_find_data *data)
{
	BYTE buffer[DIRECTORY_BUFFER];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name, pattern;
	IO_STATUS_BLOCK io;
	HANDLE directory;
	ULONG length;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	length = name.Length;
	while (length > 0)
	{
		if (name.Buffer[length - 1] == '\\')
			break;
		length--;
	}
	pattern.Length = (USHORT)(name.Length - length);
	pattern.MaximumLength = pattern.Length;
	pattern.Buffer = name.Buffer + length;
	name.Length = (USHORT)length;
	name.MaximumLength = (USHORT)length;
	if (name.Length == 0 || pattern.Length == 0)
	{
		SetLastError(ERROR_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	if (pattern.Length == 3 && pattern.Buffer[0] == '*' && pattern.Buffer[1] == '.' && pattern.Buffer[2] == '*')
		pattern.Length = 0;
	status = NtOpenFile(&directory, 0x100001, &attributes, &io, 3, 0x4021);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return INVALID_HANDLE_VALUE;
	}
	status = NtQueryDirectoryFile(directory, 0, 0, 0, &io, buffer, sizeof(buffer), FileDirectoryInformation, &pattern, FALSE);
	if (!NT_SUCCESS(status))
	{
		NtClose(directory);
		XapiSetLastNTError(status);
		return INVALID_HANDLE_VALUE;
	}
	XapiDirectoryInformationToFindData((FILE_DIRECTORY_INFORMATION *)buffer, data);
	return directory;
}

BOOL WINAPI FindNextFileA(HANDLE find, s_find_data *data)
{
	BYTE buffer[DIRECTORY_BUFFER];
	IO_STATUS_BLOCK io;
	NTSTATUS status = NtQueryDirectoryFile(find, 0, 0, 0, &io, buffer, sizeof(buffer), FileDirectoryInformation, 0, FALSE);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	XapiDirectoryInformationToFindData((FILE_DIRECTORY_INFORMATION *)buffer, data);
	return TRUE;
}

// ---- debugging and performance

extern "C" void WINAPI OutputDebugStringA(const char *text)
{
	OBJECT_STRING string;
	string.Buffer = (char *)text;
	string.Length = (USHORT)strlen(text);
	string.MaximumLength = string.Length + 1;
	__asm
	{
		lea ecx, string
		mov eax, 1
		int 0x2d
		int 3
	}
}

extern "C" BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *counter)
{
	__asm
	{
		mov ecx, counter
		rdtsc
		mov [ecx], eax
		mov [ecx + 4], edx
	}
	return TRUE;
}

extern "C" BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *frequency)
{
	frequency->HighPart = 0;
	frequency->LowPart = 733333333;
	return TRUE;
}

// ---- code pages

extern "C" int WINAPI UTF8ToUnicode(const char *text, int size, WCHAR *result, int result_size)
{
	int count = 0;
	const BYTE *from = (const BYTE *)text;
	WCHAR *to = result;
	int used;
	DWORD letter;
	WORD more;

	if (size == -1)
		size = strlen(text) + 1;
	if (size > 0)
	{
		used = 0;
		do
		{
		letter = 0;
		more = data_462ce0[*from];
		if (from - (const BYTE *)text + more > size)
			break;
		switch (more)
		{
		case 5:
			letter += *from++;
			used++;
			letter <<= 6;
		case 4:
			letter += *from++;
			used++;
			letter <<= 6;
		case 3:
			letter += *from++;
			used++;
			letter <<= 6;
		case 2:
			letter += *from++;
			used++;
			letter <<= 6;
		case 1:
			letter += *from++;
			used++;
			letter <<= 6;
		case 0:
			letter += *from++;
			used++;
		}
		letter -= data_462cc8[more];
		if (letter <= data_462de4)
		{
			count++;
			if (count <= result_size)
				*to++ = (WCHAR)letter;
		}
		else if (letter > data_462de8)
		{
			count++;
			if (count <= result_size)
				*to++ = (WCHAR)data_462de0;
		}
		else
		{
			letter -= data_462df0;
			count++;
			if (count <= result_size)
				*to++ = (WCHAR)((letter >> data_462dec) + data_462df8);
			count++;
			if (count <= result_size)
				*to++ = (WCHAR)((letter & data_462df4) + data_462dfc);
		}
		} while (used < size);
	}

	if (result_size != 0)
	{
		if (result_size < count)
		{
			SetLastError(ERROR_BUFFER_TOO_SMALL);
			return 0;
		}
		return count;
	}
	return count;
}

extern "C" int WINAPI UnicodeToUTF8(const WCHAR *text, int size, char *result, int result_size)
{
	int count = 0;

	if (size == -1)
		size = wcslen(text) + 1;
	while (size > 0)
	{
		if (*text <= 0x7f)
		{
			count++;
			if (count <= result_size && result != 0)
				*result++ = (char)*text;
		}
		else if (*text <= 0x7ff)
		{
			count++;
			if (count <= result_size && result != 0)
				*result++ = (char)(((*text >> 6) & 0x1f) | 0xc0);
			count++;
			if (count <= result_size && result != 0)
				*result++ = (char)((*text & 0x3f) | 0x80);
		}
		else
		{
			count++;
			if (count <= result_size && result != 0)
				*result++ = (char)(((*text >> 12) & 0xf) | 0xe0);
			count++;
			if (count <= result_size && result != 0)
				*result++ = (char)(((*text >> 6) & 0x3f) | 0x80);
			count++;
			if (count <= result_size && result != 0)
				*result++ = (char)((*text & 0x3f) | 0x80);
		}
		text++;
		size--;
	}
	if (result_size != 0 && result_size < count)
	{
		SetLastError(ERROR_BUFFER_TOO_SMALL);
		return 0;
	}
	return count;
}

extern "C" int WINAPI MultiByteToWideChar(UINT code_page, DWORD flags, const char *text, int size, WCHAR *result, int result_size)
{
	OBJECT_STRING from;
	UNICODE_STRING to;
	NTSTATUS status;
	int count;
	int length;

	if (code_page == CODE_PAGE_7)
	{
		SetLastError(ERROR_PARAMETER);
		return 0;
	}
	if (code_page == CODE_PAGE_8)
		return UTF8ToUnicode(text, size, result, result_size);
	if (size == -1)
		length = strlen(text) + 1;
	else
		length = size + 1;
	if (result_size == 0)
		return (USHORT)length;
	count = (USHORT)length;
	if (result_size < count)
	{
		SetLastError(ERROR_BUFFER_TOO_SMALL);
		return 0;
	}
	from.Buffer = (char *)text;
	from.Length = (USHORT)(length - 1);
	from.MaximumLength = (USHORT)length;
	to.Buffer = result;
	to.Length = (USHORT)((length - 1) * 2);
	to.MaximumLength = (USHORT)(result_size * 2);
	status = RtlAnsiStringToUnicodeString(&to, &from, FALSE);
	if (NT_SUCCESS(status))
		return count;
	SetLastError(RtlNtStatusToDosError(status));
	return 0;
}

extern "C" int WINAPI WideCharToMultiByte(UINT code_page, DWORD flags, const WCHAR *text, int size, char *result, int result_size,
	const char *default_letter, BOOL *used_default)
{
	UNICODE_STRING from;
	OBJECT_STRING to;
	NTSTATUS status;
	int count;

	if (code_page == CODE_PAGE_7)
	{
		SetLastError(ERROR_PARAMETER);
		count = 0;
		goto done;
	}
	if (code_page == CODE_PAGE_8)
		return UnicodeToUTF8(text, size, result, result_size);
	if (default_letter != 0)
	{
		SetLastError(ERROR_PARAMETER);
		return 0;
	}
	if (used_default != 0)
		*used_default = FALSE;
	if (size == -1)
		size = wcslen(text);
	size++;
	if (result_size == 0)
		return (USHORT)size;
	count = (USHORT)size;
	if (result_size < count)
	{
		SetLastError(ERROR_BUFFER_TOO_SMALL);
		return 0;
	}
	to.Buffer = result;
	from.Buffer = (WCHAR *)text;
	to.MaximumLength = (USHORT)result_size;
	from.Length = (USHORT)(size * 2) - 2;
	to.Length = 0;
	from.MaximumLength = (USHORT)(size * 2);
	status = RtlUnicodeStringToAnsiString(&to, &from, FALSE);
	if (NT_SUCCESS(status))
		return count;
	SetLastError(RtlNtStatusToDosError(status));
	return 0;
done:
	return count;
}

// ---- can this memory be used?

#define PAGE_MASK ~0xfff

extern "C" BOOL WINAPI IsBadReadPtr(const void *memory, UINT size)
{
	if (size != 0)
	{
		if (memory == 0)
			return TRUE;
		volatile BYTE *first = (BYTE *)memory;
		volatile BYTE *last = first + size - 1;
		if (last < first)
			return TRUE;
		__try
		{
			*first;
			first = (BYTE *)((ULONG_PTR)first & PAGE_MASK);
			last = (BYTE *)((ULONG_PTR)last & PAGE_MASK);
			while (first != last)
			{
				first += 0x1000;
				*first;
			}
		}
		__except (1)
		{
			return TRUE;
		}
	}
	return FALSE;
}

extern "C" BOOL WINAPI IsBadWritePtr(void *memory, UINT size)
{
	if (size != 0)
	{
		if (memory == 0)
			return TRUE;
		volatile BYTE *first = (BYTE *)memory;
		volatile BYTE *last = first + size - 1;
		if (last < first)
			return TRUE;
		__try
		{
			*first = *first;
			first = (BYTE *)((ULONG_PTR)first & PAGE_MASK);
			last = (BYTE *)((ULONG_PTR)last & PAGE_MASK);
			while (first != last)
			{
				first += 0x1000;
				*first = *first;
			}
		}
		__except (1)
		{
			return TRUE;
		}
	}
	return FALSE;
}

extern "C" BOOL WINAPI IsBadCodePtr(const void *code)
{
	return IsBadReadPtr(code, 1);
}
