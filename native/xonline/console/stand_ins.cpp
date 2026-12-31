// What the online library asks of the console besides the network, the disk (disk.cpp) and the kernel: events, memory, times, texts, and what the system
// does for a game that starts another one. Functions that no program of this folder comes to stop the console.
#include "xonline_lib.h"
#include "basics.h"
#include "device_types.h"
#include "title_memory.h"
#include "win32_values.h"
#include "kernel.h"

const dword k_error_invalid_handle = 6, k_error_general = 31, k_error_end_of_file = 38;

// ---- events and handles

extern "C"
{
	HANDLE __stdcall CreateEventA(void *, int manual, int set, const char *)
	{
		HANDLE event = kernel_make_event(manual ? NotificationEvent : SynchronizationEvent);
		if (set)
			SetEvent(event);
		return event;
	}
	int __stdcall SetEvent(HANDLE event)
	{
		if (event == 0)                                // the library does that for a task without an event
		{
			SetLastError(k_error_invalid_handle);
			return 0;
		}
		KeSetEvent((PRKEVENT)event, 0, 0);
		return 1;
	}
	int __stdcall CloseHandle(HANDLE handle) { NtClose(handle); return 1; }

	dword __stdcall GetTickCount()
	{
		look_at_clock(1);
		return KeTickCount;
	}
}

// ---- memory, from the counted memory of native/console/memory.cpp

extern "C"
{
	void *__stdcall XMemAlloc(dword size, dword attributes)
	{
		void *memory = ExAllocatePoolWithTag(size, attributes & 0xffff);
		if (memory != 0 && attributes & k_attribute_zero)
			memset(memory, 0, size);
		return memory;
	}
	void __stdcall XMemFree(void *memory, dword) { if (memory != 0) ExFreePool(memory); }

	HANDLE __stdcall HeapCreate(dword, dword, dword) { return (HANDLE)1; }     // all heaps are one here
	int __stdcall HeapDestroy(HANDLE) { return 1; }
	void *__stdcall RtlAllocateHeap(HANDLE, dword flags, dword size)
	{
		void *memory = ExAllocatePoolWithTag(size, 'paeH');
		if (memory != 0 && (flags & HEAP_ZERO_MEMORY))
			memset(memory, 0, size);
		return memory;
	}
	int __stdcall HeapFree(HANDLE, dword, void *memory)
	{
		if (memory != 0)
			ExFreePool(memory);
		return 1;
	}

	// ---- the console and its settings

	XBOX_HARDWARE_INFO XboxHardwareInfo;
	dword __stdcall XGetGameRegion() { return 1; }
	dword __stdcall XGetLanguage() { return 1; }
	dword __stdcall XGetParentalControlSetting() { return 0; }

	// Keys of the kernel for signatures, made up. That for the title is made of the first one when a program starts.
	XBOX_KEY_DATA XboxSignatureKey = { 's', 'i', 'g', 'n', 'a', 't', 'u', 'r', 'e', 's', ' ', 'h', 'e', 'r', 'e', '.' };
	XBOX_KEY_DATA XboxAlternateSignatureKeys[16];
	dword __stdcall XQueryValue(dword index, dword *type, void *data, dword size, dword *result_size)
	{
		return ExQueryNonVolatileSetting_2d6f9c(index, type, data, size, result_size);
	}

	// There are no memory units.
	s_device_type XDEVICE_TYPE_MEMORY_UNIT_TABLE;

	// ---- for src/xapilib/content.cpp: content that is added to a title

	PVOID NTAPI MmAllocateSystemMemory(SIZE_T size, ULONG) { return ExAllocatePoolWithTag(size, 'metS'); }
	ULONG NTAPI MmFreeSystemMemory(PVOID memory, SIZE_T) { ExFreePool(memory); return 0; }
	NTSTATUS NTAPI NtOpenSymbolicLinkObject(PHANDLE, POBJECT_ATTRIBUTES) { return STATUS_OBJECT_NAME_NOT_FOUND; }     // only this title has a drive
	NTSTATUS NTAPI NtQuerySymbolicLinkObject(HANDLE, POBJECT_STRING, PULONG) { stop_with("there are no links", 0); return 0; }
	dword __stdcall XapiSetLastNTError(NTSTATUS status) { SetLastError(status == STATUS_END_OF_FILE ? k_error_end_of_file : k_error_general); return 0; }
	int __stdcall XFormatUtilityDrive() { return 1; }                          // nothing is on it
	ULONG __stdcall XcPKGetKeyLen_36d212(PUCHAR) { return 0x100; }          // bytes: all public keys here are as long as real ones
}
dword __stdcall input_get_devices(s_device_type *, dword *, dword *) { return 0; }
dword __stdcall memory_unit_read_header(dword, dword, void *, dword, dword) { stop_with("there are no memory units", 0); return 0; }

extern "C"
{
	// ---- times

	void __stdcall GetSystemTimeAsFileTime(void *time) { KeQuerySystemTime((LARGE_INTEGER *)time); }

	// The days before each month of a year that is no leap year.
	static const short k_days[13] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 };
	static long is_leap(long year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }
	static long days_before(long year)      // from January 1, 1601 to January 1 of this year
	{
		long before = year - 1601;
		return before * 365 + before / 4 - before / 100 + before / 400;
	}
	static long days_before_month(long year, long month) { return k_days[month - 1] + (month > 2 && is_leap(year)); }

	const int64 k_day = 864000000000LL;     // in units of 100 ns

	void NTAPI RtlTimeToTimeFields(PLARGE_INTEGER time, PTIME_FIELDS fields)
	{
		long days = (long)((int64)time->QuadPart / k_day);
		dword milliseconds = (dword)((int64)time->QuadPart % k_day / 10000);
		long year = 1601 + days / 366, month = 1;
		while (days_before(year + 1) <= days)
			year++;
		days -= days_before(year);
		while (month < 12 && days_before_month(year, month + 1) <= days)
			month++;
		fields->Year = (short)year;
		fields->Month = (short)month;
		fields->Day = (short)(days - days_before_month(year, month) + 1);
		fields->Hour = (short)(milliseconds / 3600000);
		fields->Minute = (short)(milliseconds / 60000 % 60);
		fields->Second = (short)(milliseconds / 1000 % 60);
		fields->Milliseconds = (short)(milliseconds % 1000);
		fields->Weekday = (short)(((int64)time->QuadPart / k_day + 1) % 7);    // that January 1 was a Monday
	}

	BOOLEAN NTAPI RtlTimeFieldsToTime(PTIME_FIELDS fields, PLARGE_INTEGER time)
	{
		int64 days = days_before(fields->Year) + days_before_month(fields->Year, fields->Month) + fields->Day - 1;
		time->QuadPart = days * k_day + ((int64)(fields->Hour * 3600 + fields->Minute * 60 + fields->Second) * 1000 + fields->Milliseconds) * 10000;
		return TRUE;
	}

	int __stdcall CompareFileTime(const s_time *first, const s_time *second)
	{
		qword a = *(const qword *)first, b = *(const qword *)second;           // without a sign
		return a < b ? -1 : a > b;
	}

	// The same for Win32, which has the parts in another order.
	struct s_date { word year, month, weekday, day, hour, minute, second, milliseconds; };

	int __stdcall FileTimeToSystemTime(const s_time *time, s_date *date)
	{
		TIME_FIELDS fields;
		RtlTimeToTimeFields((LARGE_INTEGER *)time, &fields);
		date->year = fields.Year;
		date->month = fields.Month;
		date->weekday = fields.Weekday;
		date->day = fields.Day;
		date->hour = fields.Hour;
		date->minute = fields.Minute;
		date->second = fields.Second;
		date->milliseconds = fields.Milliseconds;
		return 1;
	}

	int __stdcall SystemTimeToFileTime(const s_date *date, s_time *time)
	{
		TIME_FIELDS fields = { (short)date->year, (short)date->month, (short)date->day, (short)date->hour, (short)date->minute, (short)date->second,
			(short)date->milliseconds, 0 };
		return RtlTimeFieldsToTime(&fields, (LARGE_INTEGER *)time);
	}

	int __stdcall FileTimeToLocalFileTime(const s_time *time, s_time *local) { *local = *time; return 1; }     // the console stands at longitude 0

	// ---- texts

	int __stdcall lstrlenW(const wchar *text)
	{
		int length = 0;
		while (text[length] != 0)
			length++;
		return length;
	}

	int __stdcall lstrlenA(const char *text) { return strlen(text); }

	char *__stdcall lstrcpynA(char *to, const char *from, int size)
	{
		char *out = to;
		for (; size > 1 && *from != 0; size--)
			*out++ = *from++;
		*out = 0;
		return to;
	}

	// The one of the original keeps its place for each thread, in records of the C library that nobody makes here.
	static long is_one_of(char letter, const char *letters)
	{
		while (*letters != 0 && *letters != letter)
			letters++;
		return *letters != 0;
	}
	char *__cdecl strtok(char *text, const char *ends)
	{
		static char *next;
		if (text == 0)
			text = next;
		while (*text != 0 && is_one_of(*text, ends))
			text++;
		if (*text == 0)
			return 0;
		for (next = text; *next != 0; next++)
			if (is_one_of(*next, ends))
			{
				*next++ = 0;
				break;
			}
		return text;
	}

	// UTF-8 for the characters below 0x10000, one after the other. A `count` of -1 stands for a text up to its zero. With a `size` of 0 it only counts the
	// bytes.
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *text, int count, char *out, int size, const char *, int *)
	{
		int written = 0;
		if (count == -1)
			count = lstrlenW(text) + 1;
		for (; count > 0; count--)
		{
			dword character = *text++;
			byte bytes[3];
			int length = character < 0x80 ? 1 : character < 0x800 ? 2 : 3;
			bytes[0] = (byte)(length == 1 ? character : length == 2 ? 0xc0 | character >> 6 : 0xe0 | character >> 12);
			bytes[1] = (byte)(length == 2 ? 0x80 | (character & 0x3f) : 0x80 | (character >> 6 & 0x3f));
			bytes[2] = (byte)(0x80 | (character & 0x3f));
			if (size != 0 && written + length > size)
				return 0;
			if (size != 0)
				memcpy(out + written, bytes, length);
			written += length;
		}
		return written;
	}
}
