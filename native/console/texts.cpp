// Texts, dates and errors: what the kernel only calculates, and MulDiv of Win32.
#include "kernel.h"

// ---- texts

extern "C"
{
	int __cdecl _strnicmp(const char *, const char *, size_t);           // of the C library; that of Linux gets it from texts_on_linux.cpp

	// Makes a counted string of a text with a 0 at its end.
	VOID NTAPI RtlInitAnsiString(PANSI_STRING string, PCSZ text)
	{
		const dword length = text != 0 ? strlen(text) : 0;
		string->Buffer = (PCHAR)text;
		string->Length = (USHORT)length;
		string->MaximumLength = (USHORT)(text != 0 ? length + 1 : 0);
	}

	// Whether two counted strings are equal; with `any_case` a small letter is the same as its capital one.
	BOOLEAN NTAPI RtlEqualString(PANSI_STRING a, PANSI_STRING b, BOOLEAN any_case)
	{
		return a->Length == b->Length && (any_case ? _strnicmp(a->Buffer, b->Buffer, a->Length) : memcmp(a->Buffer, b->Buffer, a->Length)) == 0;
	}

	// Makes 16-bit characters of bytes, with a 0 at the end. The room has to be there: the libraries never ask for new memory.
	NTSTATUS NTAPI RtlAnsiStringToUnicodeString(PUNICODE_STRING to, PANSI_STRING from, UCHAR)
	{
		if ((from->Length + 1u) * sizeof(WCHAR) > to->MaximumLength)
			return STATUS_BUFFER_OVERFLOW;
		for (dword i = 0; i < from->Length; i++)
			to->Buffer[i] = (byte)from->Buffer[i];
		to->Buffer[from->Length] = 0;
		to->Length = (USHORT)(from->Length * sizeof(WCHAR));
		return STATUS_SUCCESS;
	}

	// The other way round. A character that needs more than a byte becomes a question mark.
	NTSTATUS NTAPI RtlUnicodeStringToAnsiString(PANSI_STRING to, PUNICODE_STRING from, BOOLEAN)
	{
		const dword count = from->Length / sizeof(WCHAR);
		if (count + 1 > to->MaximumLength)
			return STATUS_BUFFER_OVERFLOW;
		for (dword i = 0; i < count; i++)
			to->Buffer[i] = (CHAR)(from->Buffer[i] < 0x100 ? from->Buffer[i] : '?');
		to->Buffer[count] = 0;
		to->Length = (USHORT)count;
		return STATUS_SUCCESS;
	}
}

// ---- dates. A time counts units of 100 ns since the first of January 1601, a Monday

const int64 k_day = 24 * 60 * 60 * 1000 * (int64)k_100ns_per_millisecond;

// Days from 1601 to the first day of a year: 365 for each, and one more for each leap year.
static dword days_before_year(dword year) { year--; return (year - 1600) * 365 + (year / 4 - 400) - (year / 100 - 16) + (year / 400 - 4); }

static bool is_leap_year(dword year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }

static dword days_of_month(dword year, dword month)
{
	static const byte k_days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	return k_days[month - 1] + (month == 2 && is_leap_year(year));
}

extern "C"
{
	// Splits a time into year, month, day and what comes after them.
	VOID NTAPI RtlTimeToTimeFields(PLARGE_INTEGER time, PTIME_FIELDS fields)
	{
		dword days = (dword)(time->QuadPart / k_day), milliseconds = (dword)(time->QuadPart % k_day / k_100ns_per_millisecond);
		dword year = 1601 + days / 366, month = 1;      // the right year or an earlier one, because none has more than 366 days

		fields->Weekday = (SHORT)((days + 1) % 7);
		while (days_before_year(year + 1) <= days)
			year++;
		for (days -= days_before_year(year); days >= days_of_month(year, month); month++)
			days -= days_of_month(year, month);
		fields->Year = (SHORT)year;
		fields->Month = (SHORT)month;
		fields->Day = (SHORT)(days + 1);
		fields->Hour = (SHORT)(milliseconds / 3600000);
		fields->Minute = (SHORT)(milliseconds / 60000 % 60);
		fields->Second = (SHORT)(milliseconds / 1000 % 60);
		fields->Milliseconds = (SHORT)(milliseconds % 1000);
	}

	// The other way round; the day of the week does not count. Returns FALSE if there is no such date.
	BOOLEAN NTAPI RtlTimeFieldsToTime(PTIME_FIELDS fields, PLARGE_INTEGER time)
	{
		if (fields->Year < 1601 || fields->Month < 1 || fields->Month > 12 || fields->Day < 1 || fields->Day > (long)days_of_month(fields->Year, fields->Month)
			|| (USHORT)fields->Hour > 23 || (USHORT)fields->Minute > 59 || (USHORT)fields->Second > 59 || (USHORT)fields->Milliseconds > 999)
			return FALSE;
		dword days = days_before_year(fields->Year) + fields->Day - 1;
		for (dword month = 1; month < (dword)fields->Month; month++)
			days += days_of_month(fields->Year, month);
		const int64 milliseconds = ((fields->Hour * 60 + fields->Minute) * 60 + fields->Second) * 1000 + fields->Milliseconds;
		time->QuadPart = days * k_day + milliseconds * k_100ns_per_millisecond;
		return TRUE;
	}

	// ---- errors

	// The error of Win32 for a status of the kernel, which a program then finds with GetLastError. The numbers are the public ones of Windows.
	ULONG NTAPI RtlNtStatusToDosError(NTSTATUS status)
	{
		static const struct { DWORD status; word error; } k_errors[] =
		{
			{ STATUS_SUCCESS, 0 }, { STATUS_PENDING, 997 }, { STATUS_BUFFER_OVERFLOW, 234 }, { STATUS_NO_MORE_FILES, 18 }, { STATUS_UNSUCCESSFUL, 31 },
			{ STATUS_INVALID_HANDLE, 6 }, { STATUS_INVALID_PARAMETER, 87 }, { STATUS_NO_SUCH_FILE, 2 }, { STATUS_INVALID_DEVICE_REQUEST, 1 },
			{ STATUS_END_OF_FILE, 38 }, { STATUS_NO_MEMORY, 8 }, { STATUS_CONFLICTING_ADDRESSES, 487 }, { STATUS_ACCESS_DENIED, 5 },
			{ STATUS_BUFFER_TOO_SMALL, 122 }, { STATUS_OBJECT_TYPE_MISMATCH, 6 }, { STATUS_OBJECT_NAME_INVALID, 123 }, { STATUS_OBJECT_NAME_NOT_FOUND, 2 },
			{ STATUS_OBJECT_NAME_COLLISION, 183 }, { STATUS_OBJECT_PATH_NOT_FOUND, 3 }, { STATUS_SHARING_VIOLATION, 32 }, { STATUS_MUTANT_NOT_OWNED, 288 },
			{ STATUS_SEMAPHORE_LIMIT_EXCEEDED, 298 }, { STATUS_DISK_FULL, 112 }, { STATUS_INSUFFICIENT_RESOURCES, 1450 }, { STATUS_MEMORY_NOT_ALLOCATED, 487 },
			{ STATUS_FILE_IS_A_DIRECTORY, 5 }, { STATUS_DIRECTORY_NOT_EMPTY, 145 }, { STATUS_NOT_A_DIRECTORY, 267 }, { STATUS_CANNOT_DELETE, 5 },
			{ STATUS_IO_DEVICE_ERROR, 1117 }, { STATUS_UNRECOGNIZED_VOLUME, 1005 }
		};
		const dword k_from_an_error = 0x80070000, k_any_other = 317;        // a status that was made of an error; ERROR_MR_MID_NOT_FOUND

		if ((status & 0xffff0000) == k_from_an_error)
			return status & 0xffff;
		for (const auto &row : k_errors)
			if (row.status == (DWORD)status)
				return row.error;
		return k_any_other;
	}

	// ---- arithmetic

	// Returns a * b / c, rounded to the nearest whole number, and -1 without a divisor.
	int __stdcall MulDiv(int a, int b, int c)
	{
		if (c == 0)
			return -1;
		int64 product = (int64)a * b;
		return (int)((product + ((product < 0) == (c < 0) ? c / 2 : -(c / 2))) / c);
	}
}
