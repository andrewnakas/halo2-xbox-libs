// What the kernel asks of Windows: system.h says what each function has to do. This is the only file of the folder that reads the headers of Windows.
#include "system.h"
#include "windows_functions.h"
#include <winsock2.h>
#include <mmsystem.h>
#include <ntsecapi.h>

const int64 k_millisecond = 10000;

// ---- time

extern "C" int64 system_time()
{
	static LARGE_INTEGER frequency;
	LARGE_INTEGER count;
	if (frequency.QuadPart == 0)
		QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&count);
	const int64 seconds = count.QuadPart / frequency.QuadPart, rest = count.QuadPart % frequency.QuadPart;
	return seconds * 1000 * k_millisecond + rest * 1000 * k_millisecond / frequency.QuadPart;
}

extern "C" int64 system_date()
{
	FILETIME now;
	GetSystemTimeAsFileTime(&now);
	return (int64)now.dwHighDateTime << 32 | now.dwLowDateTime;
}

extern "C" void system_sleep(int64 time) { Sleep((DWORD)((time + k_millisecond - 1) / k_millisecond)); }

struct s_each_millisecond { void (*function)(); HANDLE has_begun; };

static DWORD WINAPI call_each_millisecond(void *context)
{
	const s_each_millisecond each = *(const s_each_millisecond *)context;

	SetEvent(each.has_begun);
	for (;;)
	{
		Sleep(1);
		each.function();
	}
}

// Comes back when the thread has begun: Wine crashes if a program ends while one of its threads is only just being made.
extern "C" void system_call_each_millisecond(void (*function)())
{
	s_each_millisecond each = { function, CreateEventA(0, FALSE, FALSE, 0) };

	timeBeginPeriod(1);                                 // else a pause of Windows lasts up to 16 milliseconds
	CloseHandle(CreateThread(0, 0, call_each_millisecond, &each, 0, 0));
	WaitForSingleObject(each.has_begun, INFINITE);
	CloseHandle(each.has_begun);
}

// ---- threads

struct s_signal { HANDLE event; };

s_signal *system_signal_make()
{
	s_signal *signal = (s_signal *)malloc(sizeof(*signal));
	signal->event = CreateEventA(0, FALSE, FALSE, 0);
	return signal;
}

void system_signal_free(s_signal *signal)
{
	CloseHandle(signal->event);
	free(signal);
}

void system_signal_send(s_signal *signal) { SetEvent(signal->event); }
void system_signal_wait(s_signal *signal) { WaitForSingleObject(signal->event, INFINITE); }

struct s_system_thread
{
	HANDLE thread;
	void (*function)(void *);
	void *parameter;
};

static DWORD WINAPI begin_thread(void *begun)
{
	s_system_thread *thread = (s_system_thread *)begun;
	thread->function(thread->parameter);
	return 0;
}

s_system_thread *system_thread_start(void (*function)(void *), void *parameter, dword stack_size)
{
	s_system_thread *thread = (s_system_thread *)malloc(sizeof(*thread));
	thread->function = function;
	thread->parameter = parameter;
	thread->thread = CreateThread(0, stack_size, begin_thread, thread, STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
	if (thread->thread != 0)
		return thread;
	free(thread);
	return 0;
}

void system_thread_join(s_system_thread *thread)
{
	WaitForSingleObject(thread->thread, INFINITE);
	CloseHandle(thread->thread);
	free(thread);
}

// ---- memory

void *system_memory_reserve(dword size) { return VirtualAlloc(0, size, MEM_RESERVE, PAGE_NOACCESS); }
bool system_memory_use(void *address, dword size) { return VirtualAlloc(address, size, MEM_COMMIT, PAGE_READWRITE) != 0; }
void system_memory_drop(void *address, dword size) { VirtualFree(address, size, MEM_DECOMMIT); }

// ---- files and folders

static e_answer answer_of(bool good)
{
	if (good)
		return _answer_good;
	switch (GetLastError())
	{
	case ERROR_FILE_NOT_FOUND:
	case ERROR_PATH_NOT_FOUND:
		return _answer_missing;
	case ERROR_ACCESS_DENIED:
	case ERROR_WRITE_PROTECT:
	case ERROR_SHARING_VIOLATION:
		return _answer_forbidden;
	case ERROR_DISK_FULL:
	case ERROR_HANDLE_DISK_FULL:
		return _answer_disk_full;
	case ERROR_DIR_NOT_EMPTY:
		return _answer_not_empty;
	}
	return _answer_failed;
}

void system_whole_path(const char *path, char *whole, dword size)
{
	if (GetFullPathNameA(path, size, whole, 0) >= size)
		whole[0] = 0;                                   // too long: then nothing can be made there
}

// A path as Windows takes it literally, which has to be a whole one. Without the first four letters, names such as `nul` or `file.` would mean something else
// than a file with this name.
struct s_literal_path
{
	char text[MAX_PATH + 8];
	s_literal_path(const char *path)
	{
		snprintf(text, sizeof(text), "\\\\?\\%s", path);
		for (char *at = text; *at != 0; at++)
			if (*at == '/')
				*at = '\\';
	}
};

static HANDLE open_path(const char *path, DWORD access, DWORD how)
{
	return CreateFileA(s_literal_path(path).text, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, how, FILE_FLAG_BACKUP_SEMANTICS, 0);
}

struct s_system_file { HANDLE handle; };

e_answer system_file_make(const char *path)
{
	HANDLE handle = open_path(path, GENERIC_WRITE, CREATE_NEW);
	if (handle == INVALID_HANDLE_VALUE)
		return answer_of(false);
	CloseHandle(handle);
	return _answer_good;
}

e_answer system_file_open(const char *path, bool to_write, s_system_file **file)
{
	HANDLE handle = open_path(path, to_write ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ, OPEN_EXISTING);
	if (handle == INVALID_HANDLE_VALUE)
		return answer_of(false);
	*file = (s_system_file *)malloc(sizeof(**file));
	(*file)->handle = handle;
	return _answer_good;
}

void system_file_close(s_system_file *file)
{
	CloseHandle(file->handle);
	free(file);
}

static OVERLAPPED at_place(int64 place)
{
	OVERLAPPED result = {};
	result.Offset = (DWORD)place;
	result.OffsetHigh = (DWORD)(place >> 32);
	return result;
}

e_answer system_file_read(s_system_file *file, int64 place, void *data, dword size, dword *moved)
{
	OVERLAPPED at = at_place(place);
	*moved = 0;
	return answer_of(ReadFile(file->handle, data, size, moved, &at) || GetLastError() == ERROR_HANDLE_EOF);
}

e_answer system_file_write(s_system_file *file, int64 place, const void *data, dword size)
{
	OVERLAPPED at = at_place(place);
	DWORD moved;
	return answer_of(WriteFile(file->handle, data, size, &moved, &at));
}

int64 system_file_size(s_system_file *file)
{
	LARGE_INTEGER size = {};
	GetFileSizeEx(file->handle, &size);
	return size.QuadPart;
}

e_answer system_file_set_size(s_system_file *file, int64 size)
{
	LARGE_INTEGER end;
	end.QuadPart = size;
	return answer_of(SetFilePointerEx(file->handle, end, 0, FILE_BEGIN) && SetEndOfFile(file->handle));
}

e_answer system_file_flush(s_system_file *file) { return answer_of(FlushFileBuffers(file->handle)); }
e_answer system_folder_make(const char *path) { return answer_of(CreateDirectoryA(s_literal_path(path).text, 0)); }

e_answer system_delete(const char *path, bool is_folder)
{
	s_literal_path literal(path);
	return answer_of(is_folder ? RemoveDirectoryA(literal.text) : DeleteFileA(literal.text));
}

static int64 whole(FILETIME time) { return (int64)time.dwHighDateTime << 32 | time.dwLowDateTime; }

static FILETIME halves(int64 time)
{
	FILETIME result = { (DWORD)time, (DWORD)(time >> 32) };
	return result;
}

bool system_look(const char *path, s_entry *entry)
{
	WIN32_FILE_ATTRIBUTE_DATA found;
	if (!GetFileAttributesExA(s_literal_path(path).text, GetFileExInfoStandard, &found))
		return false;
	// Windows marks each new file for the next backup, the console does not
	entry->attributes = found.dwFileAttributes & ~FILE_ATTRIBUTE_ARCHIVE;
	if (entry->attributes == 0)
		entry->attributes = FILE_ATTRIBUTE_NORMAL;
	entry->size = (int64)found.nFileSizeHigh << 32 | found.nFileSizeLow;
	entry->created = whole(found.ftCreationTime);
	entry->used = whole(found.ftLastAccessTime);
	entry->written = whole(found.ftLastWriteTime);
	return true;
}

// The read-only mark comes last, because Wine cannot add the others to a file that has it.
void system_set_attributes(const char *path, dword attributes)
{
	s_literal_path literal(path);
	SetFileAttributesA(literal.text, attributes & ~FILE_ATTRIBUTE_READONLY);
	SetFileAttributesA(literal.text, attributes);
}

void system_set_times(const char *path, const s_entry *entry)
{
	FILETIME created = halves(entry->created), used = halves(entry->used), written = halves(entry->written);
	HANDLE handle = open_path(path, FILE_WRITE_ATTRIBUTES, OPEN_EXISTING);
	SetFileTime(handle, &created, &used, &written);
	CloseHandle(handle);
}

void system_folder_list(const char *path, void (*tell)(void *context, const char *name), void *context)
{
	char pattern[MAX_PATH];
	WIN32_FIND_DATAA found;

	snprintf(pattern, sizeof(pattern), "%s/*", path);
	HANDLE search = FindFirstFileA(s_literal_path(pattern).text, &found);
	if (search == INVALID_HANDLE_VALUE)
		return;
	do
		if (strcmp(found.cFileName, ".") != 0 && strcmp(found.cFileName, "..") != 0)
			tell(context, found.cFileName);
	while (FindNextFileA(search, &found));
	FindClose(search);
}

void system_find_name(const char *, char *) {}          // for Windows both are one name

void system_room(const char *path, int64 *total, int64 *left)
{
	ULARGE_INTEGER all = {}, free = {};
	char folder[MAX_PATH];

	// Windows answers for a folder, but not for a file
	snprintf(folder, sizeof(folder), "%s", path);
	const DWORD attributes = GetFileAttributesA(folder);
	char *name = strrchr(folder, '/');
	if (name != 0 && attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY))
		name[1] = 0;
	GetDiskFreeSpaceExA(folder, &free, &all, 0);
	*total = all.QuadPart;
	*left = free.QuadPart;
}

// ---- the network cable

static SOCKET g_cable = INVALID_SOCKET;

static sockaddr_in place_on_this_pc(word port)
{
	sockaddr_in place = {};
	place.sin_family = AF_INET;
	place.sin_port = htons(port);
	place.sin_addr.s_addr = htonl(INADDR_LOOPBACK);     // 127.0.0.1
	return place;
}

bool system_cable_open(word own_port, word other_port)
{
	sockaddr_in own = place_on_this_pc(own_port), other = place_on_this_pc(other_port);
	unsigned long at_once = 1;                          // a call that finds nothing comes back
	WSADATA version;

	if (WSAStartup(MAKEWORD(2, 2), &version) != 0)
		return false;
	g_cable = socket(AF_INET, SOCK_DGRAM, 0);
	// with `connect` only datagrams from the other port come in
	return g_cable != INVALID_SOCKET && ioctlsocket(g_cable, FIONBIO, &at_once) == 0 && bind(g_cable, (sockaddr *)&own, sizeof(own)) == 0
		&& connect(g_cable, (sockaddr *)&other, sizeof(other)) == 0;
}

void system_cable_send(const void *data, dword size) { send(g_cable, (const char *)data, size, 0); }         // lost if the other program does not run

dword system_cable_take(void *data, dword room)
{
	int size = recv(g_cable, (char *)data, room, 0);
	return size > 0 ? size : 0;
}

void system_noise(void *to, dword size)
{
	if (!RtlGenRandom(to, size))
		abort();                                        // better none than bytes that somebody can guess
}
