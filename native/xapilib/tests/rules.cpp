// Check Win32 results here and the files on the PC in own_system.py.
#include "base_names.h"
#include "xapi_lib.h"
#include "xapi_heap.h"
#include "pc.h"
#include "overlapped.h"
#include "title_memory.h"
#include <assert.h>

extern "C"
{
	void WINAPI OutputDebugStringA(const char *);
	int WINAPI lstrlenW(const WCHAR *);
	BOOL WINAPI XFormatUtilityDrive();
	BOOL WINAPI XMountSecondaryUtilityDrive();
	int WINAPI MultiByteToWideChar(UINT, DWORD, const char *, int, WCHAR *, int);
	int WINAPI WideCharToMultiByte(UINT, DWORD, const WCHAR *, int, char *, int, const char *, BOOL *);
	HANDLE WINAPI HeapCreate(DWORD, SIZE_T, SIZE_T);
	BOOL WINAPI HeapDestroy(HANDLE);
	DWORD WINAPI XCreateSaveGame(const char *, const WCHAR *, DWORD, DWORD, char *, UINT);
	DWORD WINAPI XDeleteSaveGame(const char *, const WCHAR *);
	HANDLE WINAPI XFindFirstSaveGame(const char *, s_find_save_data *);
	BOOL WINAPI XFindNextSaveGame(HANDLE, s_find_save_data *);
	BOOL WINAPI XFindClose(HANDLE);
}

static HANDLE open_file(const char *path, DWORD disposition)
{
	return CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, 0, disposition, FILE_ATTRIBUTE_NORMAL, 0);
}

static void write_text(HANDLE file, const char *text)
{
	DWORD count;
	assert(WriteFile(file, text, strlen(text), &count, 0) && count == strlen(text));
}

// CREATE_NEW refuses a duplicate. OPEN_ALWAYS preserves its bytes and CREATE_ALWAYS discards them.
static void dispositions()
{
	const char *name = "T:\\notes.txt";
	assert(open_file(name, OPEN_EXISTING) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	HANDLE file = open_file(name, OPEN_ALWAYS);
	assert(file != INVALID_HANDLE_VALUE && !GetLastError());
	write_text(file, "first");
	assert(CloseHandle(file));
	assert(open_file(name, CREATE_NEW) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_EXISTS);
	file = open_file(name, OPEN_ALWAYS);
	assert(file != INVALID_HANDLE_VALUE && GetLastError() == ERROR_ALREADY_EXISTS);
	assert(GetFileSize(file, 0) == 5 && CloseHandle(file));
	file = open_file(name, CREATE_ALWAYS);
	assert(file != INVALID_HANDLE_VALUE && GetLastError() == ERROR_ALREADY_EXISTS);
	assert(!GetFileSize(file, 0) && CloseHandle(file));
	assert(DeleteFileA(name));
	assert(!DeleteFileA(name) && GetLastError() == ERROR_FILE_NOT_FOUND);
}

// A short read ends at EOF. Truncation uses the current position, even after a 64-bit seek.
static void positions()
{
	HANDLE file = open_file("T:\\score.bin", CREATE_NEW);
	assert(file != INVALID_HANDLE_VALUE);
	write_text(file, "0123456789");
	assert(SetFilePointer(file, -3, 0, FILE_END) == 7);
	char bytes[8];
	DWORD count;
	assert(ReadFile(file, bytes, sizeof(bytes), &count, 0) && count == 3 && !memcmp(bytes, "789", 3));
	assert(ReadFile(file, bytes, 1, &count, 0) && !count);
	LARGE_INTEGER far, position;
	far.QuadPart = 0x100000021LL;
	assert(SetFilePointerEx(file, far, &position, FILE_BEGIN) && position.QuadPart == far.QuadPart);
	assert(SetFilePointer(file, 2, 0, FILE_BEGIN) == 2);
	write_text(file, "abc");
	assert(SetFilePointer(file, 1, 0, FILE_CURRENT) == 6);
	assert(SetEndOfFile(file) && GetFileSize(file, 0) == 6);
	assert(CloseHandle(file));
}

// A wildcard returns just the matching file. Formatting Z leaves the same path on T intact.
static void drives()
{
	assert(CreateDirectoryA("T:\\maps", 0));
	assert(!CreateDirectoryA("T:\\maps", 0) && GetLastError() == ERROR_ALREADY_EXISTS);
	assert(XMountUtilityDrive(FALSE) && XMountSecondaryUtilityDrive());
	HANDLE text = open_file("T:\\maps\\one.txt", CREATE_NEW);
	assert(text != INVALID_HANDLE_VALUE && CloseHandle(text));
	HANDLE map = open_file("T:\\maps\\one.map", CREATE_NEW);
	assert(map != INVALID_HANDLE_VALUE);
	write_text(map, "home");
	assert(CloseHandle(map));
	s_find_data data;
	HANDLE find = FindFirstFileA("T:\\maps\\*.map", &data);
	assert(find != INVALID_HANDLE_VALUE && !strcmp(data.name, "one.map") && data.size == 4);
	assert(!FindNextFileA(find, &data) && GetLastError() == ERROR_NO_MORE_FILES);
	assert(CloseHandle(find));
	HANDLE secondary = open_file("N:\\score.bin", CREATE_NEW);
	assert(secondary != INVALID_HANDLE_VALUE);
	write_text(secondary, "second");
	assert(CloseHandle(secondary));
	HANDLE scratch = open_file("Z:\\score.bin", CREATE_NEW);
	assert(scratch != INVALID_HANDLE_VALUE);
	write_text(scratch, "temporary");
	assert(CloseHandle(scratch) && !XMountUtilityDrive(FALSE));  // Z is already connected
	scratch = open_file("Z:\\score.bin", OPEN_EXISTING);
	assert(scratch != INVALID_HANDLE_VALUE && GetFileSize(scratch, 0) == 9);
	assert(CloseHandle(scratch) && XFormatUtilityDrive());
	assert(open_file("Z:\\score.bin", OPEN_EXISTING) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
}

// A save keeps its Unicode display name and directory when reopened. Deleting a second save leaves just the first.
static void saves()
{
	const WCHAR name[] = L"Room \u03a9";
	const char *root = "U:\\";
	char path[MAX_PATH], again[MAX_PATH];
	assert(!XCreateSaveGame(root, name, CREATE_NEW, 1, path, sizeof(path)));
	assert(!XCreateSaveGame(root, name, OPEN_EXISTING, 0, again, sizeof(again)) && !strcmp(path, again));
	assert(XCreateSaveGame(root, name, CREATE_NEW, 0, again, sizeof(again)) == ERROR_ALREADY_EXISTS);
	assert(!XCreateSaveGame(root, L"Spare", OPEN_ALWAYS, 0, again, sizeof(again)));
	assert(!XDeleteSaveGame(root, L"Spare"));
	s_find_save_data data;
	HANDLE find = XFindFirstSaveGame(root, &data);
	assert(find != INVALID_HANDLE_VALUE && !memcmp(data.display_name, name, sizeof(name)));
	assert(!strcmp(data.directory, path) && !XFindNextSaveGame(find, &data));
	assert(XFindClose(find));
	strcat(path, "hero.sav");
	HANDLE file = open_file(path, CREATE_NEW);
	assert(file != INVALID_HANDLE_VALUE);
	write_text(file, "hero");
	assert(CloseHandle(file));
}

// The null terminator counts with length -1. A four-byte UTF-8 character becomes a UTF-16 pair.
static void save_names()
{
	const char text[] = "A\xc2\xa2\xe3\x81\x82";
	const WCHAR wide[] = L"A\u00a2\u3042";
	assert(lstrlenA(text) == 6 && lstrlenW(wide) == 3);
	char bytes[sizeof(text)];
	assert(!WideCharToMultiByte(CP_UTF8, 0, wide, -1, bytes, 6, 0, 0) && GetLastError() == ERROR_INSUFFICIENT_BUFFER);
	WCHAR converted[4];
	assert(MultiByteToWideChar(CP_UTF8, 0, text, -1, 0, 0) == 4);
	assert(MultiByteToWideChar(CP_UTF8, 0, text, -1, converted, 4) == 4);
	assert(!memcmp(converted, wide, sizeof(wide)));
	assert(WideCharToMultiByte(CP_UTF8, 0, wide, -1, 0, 0, 0, 0) == sizeof(text));
	assert(WideCharToMultiByte(CP_UTF8, 0, wide, -1, bytes, sizeof(bytes), 0, 0) == sizeof(text));
	assert(!memcmp(bytes, text, sizeof(text)));
	assert(MultiByteToWideChar(CP_UTF8, 0, "\xf0\x9f\x8c\x8d", 4, converted, 4) == 2);
	assert(converted[0] == 0xd83c && converted[1] == 0xdf0d);
	// The original writes CESU-8 here. See docs/SLIPS_OF_THE_ORIGINAL.md.
	assert(WideCharToMultiByte(CP_UTF8, 0, converted, 2, bytes, 6, 0, 0) == 6);
	assert(!memcmp(bytes, "\xed\xa0\xbc\xed\xbc\x8d", 6));

	const WCHAR edges[] = { 0x7f, 0x80, 0x7ff, 0x800 };
	char encoded[8];
	assert(WideCharToMultiByte(CP_UTF8, 0, edges, 4, encoded, 8, 0, 0) == 8);
	assert(!memcmp(encoded, "\x7f\xc2\x80\xdf\xbf\xe0\xa0\x80", 8));
	assert(MultiByteToWideChar(CP_UTF8, 0, encoded, 8, converted, 4) == 4);
	assert(!memcmp(converted, edges, sizeof(edges)));

	// The ANSI calls include a terminator even with an explicit count.
	BOOL substituted = TRUE;
	assert(MultiByteToWideChar(0, 0, "ab", 2, 0, 0) == 3);
	assert(MultiByteToWideChar(0, 0, "ab", 2, converted, 3) == 3 && !memcmp(converted, L"ab", 6));
	assert(WideCharToMultiByte(0, 0, L"ab", 2, 0, 0, 0, 0) == 3);
	assert(WideCharToMultiByte(0, 0, L"ab", 2, bytes, 3, 0, &substituted) == 3);
	assert(!substituted && !memcmp(bytes, "ab", 3));
}

// FILETIME counts 100 ns ticks from 1601. A fifth Sunday means the last one even in a four-Sunday month.
static void dates()
{
	const s_system_time epoch = { 1970, 1, 0, 1 };
	s_time when = {};
	assert(SystemTimeToFileTime(&epoch, &when));
	assert(((uint64_t)when.high << 32 | when.low) == 116444736000000000ULL);
	s_system_time date = { 2004, 2, 0, 29, 12, 34, 56, 789 };
	assert(SystemTimeToFileTime(&date, &when));
	s_system_time back;
	assert(FileTimeToSystemTime(&when, &back) && !memcmp(&date, &back, sizeof(date)));
	LARGE_INTEGER now, change;
	now.LowPart = when.low;
	now.HighPart = when.high;
	s_system_time last = { 0, 4, 0, 5, 2 };
	assert(RtlpCutoverTimeToSystemTime(&last, &change, &now, TRUE));
	when.low = change.LowPart;
	when.high = change.HighPart;
	assert(FileTimeToSystemTime(&when, &back));
	assert(back.year == 2004 && back.month == 4 && back.day == 25 && back.day_of_week == 0 && back.hour == 2);
	last.day = 0;
	assert(!RtlpCutoverTimeToSystemTime(&last, &change, &now, FALSE));
	last.day = 1;
	last.month = 2;
	assert(RtlpCutoverTimeToSystemTime(&last, &change, &now, FALSE));
	when.low = change.LowPart;
	when.high = change.HighPart;
	assert(FileTimeToSystemTime(&when, &back) && back.year == 2005 && back.month == 2 && back.day == 6);
	date.year = 2003;
	assert(!SystemTimeToFileTime(&date, &when) && GetLastError() == ERROR_INVALID_PARAMETER);
}

// A growing heap preserves old bytes and zeros the extension on request. A separate heap returns its ranges on destruction.
static void growth()
{
	const s_left before = what_is_left();
	HANDLE heap = HeapCreate(0, 4096, 0);
	assert(heap);
	byte *data = (byte *)RtlAllocateHeap(heap, 0, 93);
	assert(data && RtlSizeHeap(heap, 0, data) == 93);
	memset(data, 91, 93);
	byte *adjacent = (byte *)RtlAllocateHeap(heap, 0, 256);
	assert(adjacent && HeapFree(heap, 0, adjacent));
	assert(RtlReAllocateHeap(heap, HEAP_REALLOC_IN_PLACE_ONLY | HEAP_ZERO_MEMORY, data, 179) == data);
	assert(RtlSizeHeap(heap, 0, data) == 179 && data[92] == 91 && !data[93] && !data[178]);
	for (size_t size = 1024; size <= 2097152; size *= 2)
	{
		data = (byte *)RtlReAllocateHeap(heap, HEAP_ZERO_MEMORY, data, size);
		assert(data && RtlSizeHeap(heap, 0, data) == size);
		for (size_t i = 0; i < size; ++i)
			assert(data[i] == (i < 93 ? 91 : 0));
	}
	assert(HeapFree(heap, 0, data) && HeapDestroy(heap));
	assert(before.ranges == what_is_left().ranges);
}

struct s_memory_status
{
	DWORD length, load;
	SIZE_T physical, physical_free, page_file, page_file_free, address_space, address_space_free;
};

extern "C"
{
	DWORD WINAPI XGetDiskClusterSizeA(const char *);
	DWORD WINAPI GetFileAttributesA(const char *);
	BOOL WINAPI GetFileAttributesExA(const char *, int, s_file_attributes *);
	BOOL WINAPI SetFileAttributesA(const char *, DWORD);
	void WINAPI GlobalMemoryStatus(s_memory_status *);
	void *WINAPI VirtualAlloc(void *, SIZE_T, DWORD, DWORD);
	BOOL WINAPI VirtualFree(void *, SIZE_T, DWORD);
	BOOL WINAPI IsBadReadPtr(const void *, UINT);
	BOOL WINAPI IsBadWritePtr(void *, UINT);
	BOOL WINAPI IsBadCodePtr(const void *);
	HANDLE WINAPI CreateMutexA(void *, BOOL, const char *);
	BOOL WINAPI ReleaseMutex(HANDLE);
	DWORD WINAPI WaitForMultipleObjectsEx(DWORD, const HANDLE *, BOOL, DWORD, BOOL);
	DWORD WINAPI WaitForMultipleObjects(DWORD, const HANDLE *, BOOL, DWORD);
	DWORD WINAPI WaitForSingleObjectEx(HANDLE, DWORD, BOOL);
	DWORD WINAPI XGetVideoStandard();
	DWORD WINAPI XGetVideoFlags();
	DWORD WINAPI XGetGameRegion();
	DWORD WINAPI GetTimeZoneInformation(s_time_zone *);
	void WINAPI GetLocalTime(s_system_time *);
	void WINAPI GetSystemTimeAsFileTime(s_time *);
	BOOL WINAPI FileTimeToLocalFileTime(const s_time *, s_time *);
	LONG WINAPI CompareFileTime(const s_time *, const s_time *);
	BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *);
	BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *);
}

// The event belongs to this write. Its offset leaves the first three bytes empty.
static void transfer()
{
	const char *path = "T:\\offset.bin";
	HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_FLAG_OVERLAPPED, 0);
	s_overlapped request = {};
	request.offset = 3;
	request.event = CreateEventA(0, FALSE, FALSE, 0);
	assert(file != INVALID_HANDLE_VALUE && request.event);
	assert(WriteFile(file, "tail", 4, 0, &request) || GetLastError() == ERROR_IO_PENDING);
	DWORD count;
	assert(GetOverlappedResult(file, &request, &count, TRUE) && count == 4);
	assert(FlushFileBuffers(file));
	LARGE_INTEGER written;
	assert(GetFileTime(file, 0, 0, &written));
	assert(CloseHandle(request.event) && CloseHandle(file));
	s_file_attributes data;
	assert(GetFileAttributesExA(path, 0, &data) && !data.size_high && data.size == 7);
	assert(data.written.low == written.LowPart && data.written.high == (DWORD)written.HighPart);
	assert(SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL));
	assert(!(GetFileAttributesA(path) & FILE_ATTRIBUTE_DIRECTORY));
	assert(CreateDirectoryA("T:\\empty", 0) && RemoveDirectoryA("T:\\empty"));
	assert(!RemoveDirectoryA("T:\\empty"));
	ULARGE_INTEGER left, total, free;
	assert(XGetDiskClusterSizeA("T:\\") == 16384);
	assert(GetDiskFreeSpaceExA("T:\\", &left, &total, &free));
	assert(total.QuadPart >= free.QuadPart && total.QuadPart && free.QuadPart == left.QuadPart);
	assert(!(total.QuadPart % 16384) && !(free.QuadPart % 16384));
}

// One page is committed twice. The first commitment must disappear on decommit.
static void pages()
{
	s_memory_status before, after;
	GlobalMemoryStatus(&before);
	assert(before.length == sizeof(before) && !before.load && before.physical == 64 * 1024 * 1024);
	assert(!before.page_file && !before.page_file_free && before.address_space == 0x7ffe0000);
	byte *p = (byte *)VirtualAlloc(0, 65536, MEM_RESERVE, PAGE_READWRITE);
	assert(p && VirtualAlloc(p, 4096, MEM_COMMIT, PAGE_READWRITE) == p);
	GlobalMemoryStatus(&after);
	assert(after.physical_free + 4096 == before.physical_free);
	assert(after.address_space_free + 65536 == before.address_space_free);
	assert(!IsBadReadPtr(p, 4096) && !IsBadWritePtr(p, 4096) && !IsBadCodePtr(p));
	assert(IsBadReadPtr(0, 1) && IsBadWritePtr(0, 1));
	memset(p, 45, 4096);
	assert(VirtualFree(p, 4096, MEM_DECOMMIT));
	assert(VirtualAlloc(p, 4096, MEM_COMMIT, PAGE_READWRITE) == p && !p[0] && !p[4095]);
	assert(VirtualFree(p, 0, MEM_RELEASE));
	GlobalMemoryStatus(&after);
	assert(after.address_space_free == before.address_space_free && after.physical_free == before.physical_free);

	// A tag in the low byte does not change the allocator. Alignment 15 means 32 KB.
	const DWORD kinds[] = { 1, k_attribute_physical, k_attribute_physical | (15 << 24), k_attribute_physical | (1 << 24) };
	for (DWORD kind : kinds)
	{
		byte *block = (byte *)XMemAllocDefault(4097, kind | k_attribute_zero);
		assert(block);
		if (kind & k_attribute_physical)
		{
			assert(!(MmGetPhysicalAddress(block) % (kind == kinds[2] ? 32768 : 4096)));
			XPhysicalProtect(block, 4097, PAGE_READWRITE);
		}
		for (int i = 0; i < 4097; i++)
			assert(!block[i]);
		XMemFreeDefault(block, kind | k_attribute_zero);
	}
}

// Waiting for all must leave a ready event alone until the whole set is ready.
static void waits()
{
	HANDLE handles[65];
	for (int i = 0; i < 65; i++)
	{
		handles[i] = CreateEventA(0, FALSE, i > 0 && i < 64, i ? 0 : "start");
		assert(handles[i]);
	}
	assert(WaitForMultipleObjects(65, handles, FALSE, 0) == WAIT_FAILED && GetLastError() == ERROR_INVALID_PARAMETER);
	assert(WaitForMultipleObjects(64, handles, TRUE, 0) == STATUS_TIMEOUT);
	assert(WaitForMultipleObjectsEx(64, handles, FALSE, 0, TRUE) == 1);
	assert(SetEvent(handles[1]) && SetEvent(handles[0]));
	assert(!WaitForMultipleObjects(64, handles, TRUE, 0));
	for (HANDLE handle : handles)
		assert(WaitForSingleObjectEx(handle, 0, TRUE) == STATUS_TIMEOUT && CloseHandle(handle));

	HANDLE sem = CreateSemaphoreA(0, 0, 2, 0), copy;
	LONG previous;
	assert(sem && DuplicateHandle(0, sem, 0, &copy, 0, FALSE, 0));
	assert(ReleaseSemaphore(sem, 2, &previous) && !previous && !ReleaseSemaphore(copy, 1, 0));
	assert(!WaitForSingleObject(copy, 0) && !WaitForSingleObject(sem, 0));
	assert(WaitForSingleObject(copy, 0) == STATUS_TIMEOUT && CloseHandle(copy) && CloseHandle(sem));
	HANDLE mutex = CreateMutexA(0, TRUE, 0);
	assert(mutex && !WaitForSingleObject(mutex, 0));
	assert(ReleaseMutex(mutex) && ReleaseMutex(mutex) && CloseHandle(mutex));
}

static DWORD WINAPI child(void *id)
{
	*(DWORD *)id = GetCurrentThreadId();
	return 0;
}

static void clocks()
{
	assert(XGetLanguage() == 1 && XGetGameRegion() == 1 && XGetVideoStandard() == 1 && !XGetVideoFlags());
	s_time_zone zone;
	assert(!GetTimeZoneInformation(&zone) && !zone.bias && !memcmp(zone.standard_name, L"UTC", 8));
	s_time start, local, end;
	s_system_time date;
	GetLocalTime(&date);
	GetSystemTimeAsFileTime(&start);
	assert(SystemTimeToFileTime(&date, &local) && !CompareFileTime(&local, &start));
	assert(FileTimeToLocalFileTime(&start, &local) && !CompareFileTime(&local, &start));
	LARGE_INTEGER frequency, a, b;
	assert(QueryPerformanceFrequency(&frequency) && frequency.QuadPart == 733333333);
	DWORD ticks = GetTickCount();
	assert(QueryPerformanceCounter(&a));
	Sleep(3);
	assert(QueryPerformanceCounter(&b) && GetTickCount() - ticks == 3);
	assert(b.QuadPart - a.QuadPart == 2200000);
	GetSystemTimeAsFileTime(&end);
	assert(CompareFileTime(&start, &end) == -1 && CompareFileTime(&end, &start) == 1);

	DWORD id, ran = 0;
	HANDLE thread = CreateThread(0, 0, child, &ran, CREATE_SUSPENDED, &id);
	assert(thread && id && SetThreadPriority(thread, 1) && !ran);
	assert(ResumeThread(thread) == 1);
	SwitchToThread();
	assert(!WaitForSingleObject(thread, 1000) && ran == id && CloseHandle(thread));
}

static LONG WINAPI resume(void *p) { return p ? -1 : 0; }

void file_rules()
{
	SetLastError(33);
	OutputDebugStringA("testing file calls");
	assert(GetLastError() == 33);
	exception_filter old = SetUnhandledExceptionFilter(resume);
	int record = 0;
	assert(UnhandledExceptionFilter(&record) == -1 && !UnhandledExceptionFilter(0));
	assert(SetUnhandledExceptionFilter(old) == resume);
	transfer();
	pages();
	waits();
	clocks();
	dispositions();
	positions();
	drives();
	saves();
	save_names();
	dates();
	growth();
}
