// The hard disk of the made-up console, for the files of the online library: folders and files in memory, by their paths. Capital and small letters are
// equal. Begin with find_file. The functions have the names and the meaning of the public ones of Win32 and of the kernel, as far as the library uses
// them. A transfer of a file that was opened with FILE_FLAG_OVERLAPPED goes on by itself for half a millisecond, as on a real disk it would. If the test
// wants it (disk_is_refused), one request to open, read, write, delete or look for a file fails.
#include "disk.h"
#include "kernel.h"
#include "win32_values.h"

enum { k_file_count = 96, k_open_count = 24, k_transfer_count = 16, k_search_count = 4, k_path_size = 0x104, k_disk_size = 0x600000 };
const int64 k_transfer_time = 5000;                    // in units of 100 ns
const dword k_folder_attribute = 0x10;                 // FILE_ATTRIBUTE_DIRECTORY
const dword k_error_directory_not_empty = 145, k_error_end_of_file = 38, k_error_sharing_violation = 32, k_error_io_device = 1117;
const NTSTATUS STATUS_IO_DEVICE_ERROR = (NTSTATUS)0xc0000185;

struct s_file                     // or a folder
{
	char path[k_path_size];       // small letters, without a stroke at the end; empty = there is no such file
	bool is_folder;
	dword size, room;             // bytes: of the contents, and of the memory that they have
	byte *data;
	int64 created, written;       // dates
	long opened;                  // by so many handles
};
static s_file g_files[k_file_count];
static byte g_disk_memory[k_disk_size] __attribute__((aligned(16)));
static dword g_disk_used;         // nothing is ever given back: a run does not write so much

struct s_open_file { s_file *file; qword position; bool overlapped; };
static s_open_file g_open[k_open_count];

struct s_search { char folder[k_path_size]; dword next; };           // next: the number of the file at which it goes on; an empty folder = not in use
static s_search g_searches[k_search_count];

static int64 date()
{
	int64 now;
	KeQuerySystemTime((LARGE_INTEGER *)&now);
	return now;
}

static bool fail(dword error)
{
	SetLastError(error);
	return false;
}

// ---- paths

// Writes a path in the form that s_file has. Strokes that stand twice count once, as on the console.
static void normalize(const char *path, char *out)
{
	dword size = 0;
	for (; *path != 0 && size < k_path_size - 1; path++)
	{
		char letter = *path >= 'A' && *path <= 'Z' ? *path + 'a' - 'A' : *path;
		if (letter == '\\' && size > 1 && out[size - 1] == '\\')
			continue;
		out[size++] = letter;
	}
	if (size > 0 && out[size - 1] == '\\')
		size--;
	out[size] = 0;
}

static bool equal(const char *a, const char *b)
{
	while (*a != 0 && *a == *b)
		a++, b++;
	return *a == *b;
}

static s_file *find_file(const char *path)
{
	for (s_file *file = g_files; file < g_files + k_file_count; file++)
		if (file->path[0] != 0 && equal(file->path, path))
			return file;
	return 0;
}

// Returns how long the path of the folder is in which something lies, 0 for a drive or a partition, which are always there.
static dword folder_length(const char *path)
{
	dword length = 0;
	for (dword i = 0; path[i] != 0; i++)
		if (path[i] == '\\')
			length = i;
	static const char partition[] = "\\device\\harddisk0\\partition1";
	if (length == 2 || (length == sizeof(partition) - 1 && memcmp(path, partition, length) == 0))
		return 0;
	return length;
}

static bool has_folder(const char *path)
{
	char folder[k_path_size];
	dword length = folder_length(path);
	if (length == 0)
		return true;
	memcpy(folder, path, length);
	folder[length] = 0;
	s_file *found = find_file(folder);
	return found != 0 && found->is_folder;
}

// Makes an empty file or a folder. Returns 0 with an error if the folder around it is not there.
static s_file *make_file(const char *path, bool is_folder)
{
	if (!has_folder(path))
	{
		fail(ERROR_PATH_NOT_FOUND);
		return 0;
	}
	for (s_file *file = g_files; file < g_files + k_file_count; file++)
		if (file->path[0] == 0)
		{
			memset(file, 0, sizeof(*file));
			strcpy(file->path, path);
			file->is_folder = is_folder;
			file->created = file->written = date();
			return file;
		}
	stop_with("the made-up disk has no place for one more file", k_file_count);
	return 0;
}

// Gives a file a size. What is new in it is zero.
static void set_size(s_file *file, dword size)
{
	if (size > file->room)
	{
		dword room = (size + size / 2 + 0xfff) & ~0xfff;
		if (g_disk_used + room > k_disk_size)
			stop_with("the made-up disk is full", g_disk_used);
		byte *data = g_disk_memory + g_disk_used;
		memcpy(data, file->data, file->size);
		file->data = data;
		file->room = room;
		g_disk_used += room;
	}
	if (size > file->size)
		memset(file->data + file->size, 0, size - file->size);
	file->size = size;
}

// For the programs of the runs.
void disk_put_file(const char *path, const void *data, dword size)
{
	char name[k_path_size];
	normalize(path, name);
	s_file *file = find_file(name);
	if (file == 0)
		file = make_file(name, false);
	if (file == 0)
		stop_with("a file without a folder", 0);
	set_size(file, 0);
	set_size(file, size);
	memcpy(file->data, data, size);
}

void disk_make_folder(const char *path)
{
	char name[k_path_size];
	normalize(path, name);
	if (find_file(name) == 0)
		make_file(name, true);
}

void disk_note_files()
{
	for (s_file *file = g_files; file < g_files + k_file_count; file++)
	{
		if (file->path[0] == 0 || file->is_folder)
			continue;
		byte digest[k_digest_size];
		byte state[k_sha1_context_size];
		XcSHAInit_2d6f90(state);
		XcSHAUpdate_2d6f8a(state, file->data, file->size);
		XcSHAFinal_2d6f84(state, digest);
		note("the file %s: %u bytes", file->path, file->size);
		note_bytes("its digest", digest, sizeof(digest));
	}
}

// ---- open files

static s_open_file *open_file_of(HANDLE handle)
{
	s_open_file *open = (s_open_file *)handle;
	if (open < g_open || open >= g_open + k_open_count || open->file == 0)
		stop_with("this is no handle of an open file", LOWER_HALF(handle));
	return open;
}

static HANDLE open_handle(s_file *file, bool overlapped)
{
	for (s_open_file *open = g_open; open < g_open + k_open_count; open++)
		if (open->file == 0)
		{
			open->file = file;
			open->position = 0;
			open->overlapped = overlapped;
			file->opened++;
			return (HANDLE)open;
		}
	stop_with("too many files are open", k_open_count);
	return 0;
}

// Closes a file or a search. The library closes some files twice, and nothing happens then.
bool close_file(HANDLE handle)
{
	s_open_file *open = (s_open_file *)handle;
	s_search *search = (s_search *)handle;
	if (search >= g_searches && search < g_searches + k_search_count)
		search->folder[0] = 0;
	else if (open < g_open || open >= g_open + k_open_count)
		return false;
	else if (open->file != 0)
	{
		open->file->opened--;
		open->file = 0;
	}
	return true;
}

// Opens a file, or makes one, by the five ways of CreateFile. `existed` tells whether it was there.
static HANDLE create_file(const char *path, dword disposition, bool overlapped, bool *existed)
{
	char name[k_path_size];
	normalize(path, name);
	s_file *file = find_file(name);
	*existed = file != 0;
	if (disk_is_refused())
		return fail(k_error_io_device), INVALID_HANDLE_VALUE;
	if (file != 0 && file->is_folder)
		return fail(ERROR_ACCESS_DENIED), INVALID_HANDLE_VALUE;
	if (file != 0 && disposition == CREATE_NEW)
		return fail(ERROR_FILE_EXISTS), INVALID_HANDLE_VALUE;
	if (file == 0 && (disposition == OPEN_EXISTING || disposition == TRUNCATE_EXISTING))
		return fail(has_folder(name) ? ERROR_FILE_NOT_FOUND : ERROR_PATH_NOT_FOUND), INVALID_HANDLE_VALUE;
	if (file == 0 && (file = make_file(name, false)) == 0)
		return INVALID_HANDLE_VALUE;
	if (disposition == CREATE_ALWAYS || disposition == TRUNCATE_EXISTING)
		set_size(file, 0);
	return open_handle(file, overlapped);
}

// ---- transfers. The bytes move at once, but the caller learns of it later: when a timer has run out

struct s_running_transfer { KTIMER timer; KDPC call; s_overlapped *overlapped; dword status, moved; };
static s_running_transfer g_transfers[k_transfer_count];

static VOID NTAPI transfer_is_done(PKDPC, PVOID context, PVOID, PVOID)
{
	s_running_transfer *transfer = (s_running_transfer *)context;
	s_overlapped *overlapped = transfer->overlapped;
	overlapped->internal_high = transfer->moved;
	overlapped->internal = transfer->status;
	transfer->overlapped = 0;
	if (overlapped->event != 0)
		KeSetEvent((PRKEVENT)overlapped->event, 0, 0);
}

// The error of Win32 for a transfer that has failed.
static dword error_of(size_t status) { return status == STATUS_END_OF_FILE ? k_error_end_of_file : k_error_io_device; }

// Moves bytes between a file and memory. Returns 1 if that is done, else 0 with the error.
static int transfer(HANDLE handle, void *memory, dword size, dword *moved, s_overlapped *overlapped, bool write)
{
	s_open_file *open = open_file_of(handle);
	s_file *file = open->file;
	qword position = overlapped != 0 ? overlapped->offset | (qword)overlapped->offset_high << 32 : open->position;
	dword at = (dword)position, count = size, status = 0;
	if (position + size > k_disk_size)
		stop_with("a place in a file that is too far away", at);
	if (disk_is_refused())
	{
		count = 0;
		status = (dword)STATUS_IO_DEVICE_ERROR;
	}
	else if (write)
	{
		if (at + size > file->size)
			set_size(file, at + size);
		memcpy(file->data + at, memory, size);
		file->written = date();
	}
	else
	{
		count = at >= file->size ? 0 : MIN(size, file->size - at);
		memcpy(memory, file->data + at, count);
		if (count == 0 && size != 0)
			status = STATUS_END_OF_FILE;
	}
	if (moved != 0)
		*moved = count;
	if (overlapped == 0)
	{
		open->position = at + count;                   // without an s_overlapped the end of the file is no error
		return status != (dword)STATUS_IO_DEVICE_ERROR ? 1 : fail(k_error_io_device);
	}
	if (!open->overlapped)
	{
		overlapped->internal = status;
		overlapped->internal_high = count;
		if (overlapped->event != 0)
			SetEvent(overlapped->event);
		return status == 0 ? 1 : fail(error_of(status));
	}
	overlapped->internal = STATUS_PENDING;
	for (s_running_transfer *running = g_transfers; running < g_transfers + k_transfer_count; running++)
		if (running->overlapped == 0)
		{
			LARGE_INTEGER due;
			due.QuadPart = -(k_transfer_time + (int64)disk_delay() * k_100ns_per_millisecond);
			running->overlapped = overlapped;
			running->status = status;
			running->moved = count;
			KeInitializeTimerEx(&running->timer, SynchronizationTimer);
			KeInitializeDpc(&running->call, transfer_is_done, running);
			KeSetTimerEx(&running->timer, due, 0, &running->call);
			return fail(ERROR_IO_PENDING);
		}
	stop_with("too many transfers at the same time", k_transfer_count);
	return 0;
}

bool transfer_file(HANDLE handle, void *data, dword size, const int64 *offset, bool write, dword *moved)
{
	s_open_file *open = (s_open_file *)handle;
	if (open < g_open || open >= g_open + k_open_count)
		return false;
	if (offset != 0)
		open_file_of(handle)->position = *offset;
	transfer(handle, data, size, moved, 0, write);
	return true;
}

extern "C"
{
	int __stdcall ReadFile(HANDLE file, void *memory, dword size, dword *read, s_overlapped *overlapped)
	{
		return transfer(file, memory, size, read, overlapped, false);
	}

	int __stdcall WriteFile(HANDLE file, const void *memory, dword size, dword *written, s_overlapped *overlapped)
	{
		return transfer(file, (void *)memory, size, written, overlapped, true);
	}

	int __stdcall GetOverlappedResult(HANDLE, s_overlapped *overlapped, dword *moved, int wait)
	{
		while (overlapped->internal == STATUS_PENDING)
		{
			if (!wait)
				return fail(ERROR_IO_INCOMPLETE);
			Sleep(1);
		}
		*moved = overlapped->internal_high;
		return overlapped->internal == 0 ? 1 : fail(error_of(overlapped->internal));
	}

	HANDLE __stdcall CreateFileA(const char *path, dword, dword, void *, dword disposition, dword flags, HANDLE)
	{
		bool existed;
		HANDLE handle = create_file(path, disposition, (flags & FILE_FLAG_OVERLAPPED) != 0, &existed);
		if (handle != INVALID_HANDLE_VALUE)
			SetLastError(existed && (disposition == CREATE_ALWAYS || disposition == OPEN_ALWAYS) ? ERROR_ALREADY_EXISTS : 0);
		return handle;
	}

	// ---- one file

	dword __stdcall GetFileSize(HANDLE file, dword *high)
	{
		if (high != 0)
			*high = 0;
		return open_file_of(file)->file->size;
	}

	int __stdcall GetFileSizeEx(HANDLE file, s_large *size)
	{
		size->value = open_file_of(file)->file->size;
		return 1;
	}

	int __stdcall SetFilePointerEx(HANDLE file, s_large distance, s_large *position, dword method)
	{
		s_open_file *open = open_file_of(file);
		open->position = (method == FILE_BEGIN ? 0 : method == FILE_END ? open->file->size : open->position) + distance.value;
		if (position != 0)
			position->value = open->position;
		return 1;
	}

	dword __stdcall SetFilePointer(HANDLE file, long distance, long *high, dword method)
	{
		s_large way, position;
		way.value = high != 0 ? (dword)distance | (qword)(dword)*high << 32 : (qword)(int64)distance;
		SetFilePointerEx(file, way, &position, method);
		SetLastError(0);
		return position.low;
	}

	int __stdcall SetEndOfFile(HANDLE file)
	{
		s_open_file *open = open_file_of(file);
		set_size(open->file, (dword)open->position);
		return 1;
	}

	int __stdcall FlushFileBuffers(HANDLE file) { return open_file_of(file) != 0; }

	int __stdcall GetFileTime(HANDLE file, qword *created, qword *accessed, qword *written)
	{
		s_file *of = open_file_of(file)->file;
		if (created != 0)
			*created = of->created;
		if (accessed != 0)
			*accessed = of->written;
		if (written != 0)
			*written = of->written;
		return 1;
	}

	int __stdcall DuplicateHandle(HANDLE, HANDLE from, HANDLE, HANDLE *to, dword, int, dword)
	{
		s_open_file *open = open_file_of(from);
		*to = open_handle(open->file, open->overlapped);
		return 1;
	}

	int __stdcall DeleteFileA(const char *path)
	{
		char name[k_path_size];
		normalize(path, name);
		s_file *file = find_file(name);
		if (disk_is_refused())
			return fail(k_error_io_device);
		if (file == 0 || file->is_folder)
			return fail(has_folder(name) ? ERROR_FILE_NOT_FOUND : ERROR_PATH_NOT_FOUND);
		if (file->opened > 0)
			return fail(k_error_sharing_violation);
		file->path[0] = 0;
		return 1;
	}

	// ---- folders

	int __stdcall CreateDirectoryA(const char *path, void *)
	{
		char name[k_path_size];
		normalize(path, name);
		if (disk_is_refused())
			return fail(k_error_io_device);
		if (find_file(name) != 0 || name[1] == ':' && name[2] == 0)
			return fail(ERROR_ALREADY_EXISTS);
		return make_file(name, true) != 0;
	}

	// Whether `path` lies in this folder itself, not in one below it
	static bool lies_in(const char *path, const char *folder, dword length)
	{
		if (memcmp(path, folder, length) != 0 || path[length] != '\\')
			return false;
		for (path += length + 1; *path != 0; path++)
			if (*path == '\\')
				return false;
		return true;
	}

	int __stdcall RemoveDirectoryA(const char *path)
	{
		char name[k_path_size];
		normalize(path, name);
		s_file *folder = find_file(name);
		if (disk_is_refused())
			return fail(k_error_io_device);
		if (folder == 0 || !folder->is_folder)
			return fail(ERROR_FILE_NOT_FOUND);
		for (s_file *file = g_files; file < g_files + k_file_count; file++)
			if (file->path[0] != 0 && lies_in(file->path, name, strlen(name)))
				return fail(k_error_directory_not_empty);
		folder->path[0] = 0;
		return 1;
	}

	// Of src/xapilib/file_names.cpp: deletes a folder with everything in it.
	NTSTATUS __stdcall XapiNukeDirectory(const char *path, HANDLE)
	{
		char name[k_path_size];
		normalize(path, name);
		if (find_file(name) == 0)
			return STATUS_OBJECT_NAME_NOT_FOUND;
		dword length = strlen(name);
		for (s_file *file = g_files; file < g_files + k_file_count; file++)
			if (memcmp(file->path, name, length) == 0 && (file->path[length] == '\\' || file->path[length] == 0))
				file->path[0] = 0;
		return STATUS_SUCCESS;
	}

	int __stdcall GetFileAttributesExA(const char *path, int, void *out)
	{
		char name[k_path_size];
		s_file_attributes *attributes = (s_file_attributes *)out;
		normalize(path, name);
		s_file *file = find_file(name);
		memset(attributes, 0, sizeof(*attributes));
		if (file == 0 && name[1] == ':' && name[2] == 0)
		{
			attributes->attributes = k_folder_attribute;
			return 1;
		}
		if (file == 0)
			return fail(has_folder(name) ? ERROR_FILE_NOT_FOUND : ERROR_PATH_NOT_FOUND);
		attributes->attributes = file->is_folder ? k_folder_attribute : FILE_ATTRIBUTE_NORMAL;
		memcpy(&attributes->created, &file->created, sizeof(s_time));
		memcpy(&attributes->accessed, &file->written, sizeof(s_time));
		memcpy(&attributes->written, &file->written, sizeof(s_time));
		attributes->size = file->size;
		return 1;
	}

	// A search goes through the files of a folder in the order of their places. The last part of its path is always *, or *.* .
	int __stdcall FindNextFileA(HANDLE handle, s_find_data *found)
	{
		s_search *search = (s_search *)handle;
		dword length = strlen(search->folder);
		if (disk_is_refused())
			return fail(k_error_io_device);
		while (search->next < k_file_count)
		{
			const s_file *file = &g_files[search->next++];
			if (file->path[0] == 0 || !lies_in(file->path, search->folder, length))
				continue;
			memset(found, 0, sizeof(*found));
			found->attributes = file->is_folder ? k_folder_attribute : FILE_ATTRIBUTE_NORMAL;
			memcpy(&found->created, &file->created, sizeof(s_time));
			memcpy(&found->accessed, &file->written, sizeof(s_time));
			memcpy(&found->written, &file->written, sizeof(s_time));
			found->size = file->size;
			strcpy(found->name, file->path + length + 1);
			return 1;
		}
		return fail(ERROR_NO_MORE_FILES);
	}

	HANDLE __stdcall FindFirstFileA(const char *pattern, s_find_data *found)
	{
		for (s_search *search = g_searches; search < g_searches + k_search_count; search++)
		{
			if (search->folder[0] != 0)
				continue;
			normalize(pattern, search->folder);
			dword length = strlen(search->folder);
			while (length > 0 && search->folder[length] != '\\')
			{
				if (search->folder[length] != 0 && search->folder[length] != '*' && search->folder[length] != '.')
					stop_with("a search for a single name, which this disk does not know", length);
				length--;
			}
			search->folder[length] = 0;
			search->next = 0;
			if (find_file(search->folder) == 0 && length != 2)
				fail(ERROR_PATH_NOT_FOUND);
			else if (FindNextFileA((HANDLE)search, found))
				return (HANDLE)search;
			else if (GetLastError() == ERROR_NO_MORE_FILES)
				SetLastError(ERROR_FILE_NOT_FOUND);
			search->folder[0] = 0;
			return INVALID_HANDLE_VALUE;
		}
		stop_with("too many searches at the same time", k_search_count);
		return 0;
	}

	// ---- the kernel's functions, for the cache files

	NTSTATUS NTAPI NtCreateFile(PHANDLE handle, ACCESS_MASK, POBJECT_ATTRIBUTES attributes, PIO_STATUS_BLOCK status, PLARGE_INTEGER, ULONG, ULONG,
		ULONG disposition, ULONG options)
	{
		char name[k_path_size];
		normalize(attributes->ObjectName->Buffer, name);
		*handle = INVALID_HANDLE_VALUE;
		if (options & FILE_DIRECTORY_FILE)
		{
			s_file *folder = find_file(name);
			if (folder != 0 && disposition == FILE_CREATE)
				return STATUS_OBJECT_NAME_COLLISION;
			if (folder == 0 && (folder = make_file(name, true)) == 0)
				return STATUS_OBJECT_PATH_NOT_FOUND;
			*handle = open_handle(folder, false);
			return STATUS_SUCCESS;
		}
		bool existed;
		*handle = create_file(name, disposition == FILE_OPEN ? OPEN_EXISTING : disposition == FILE_CREATE ? CREATE_NEW : OPEN_ALWAYS, false, &existed);
		if (*handle == INVALID_HANDLE_VALUE)
			return GetLastError() == k_error_io_device ? STATUS_IO_DEVICE_ERROR
				: GetLastError() == ERROR_PATH_NOT_FOUND ? STATUS_OBJECT_PATH_NOT_FOUND : STATUS_OBJECT_NAME_NOT_FOUND;
		status->Information = existed ? FILE_OPENED : FILE_CREATED;
		return STATUS_SUCCESS;
	}

	NTSTATUS NTAPI NtDeleteFile(POBJECT_ATTRIBUTES attributes)
	{
		return DeleteFileA(attributes->ObjectName->Buffer) ? STATUS_SUCCESS : STATUS_OBJECT_NAME_NOT_FOUND;
	}

	NTSTATUS NTAPI NtSetInformationFile(HANDLE file, PIO_STATUS_BLOCK, PVOID information, ULONG, FILE_INFORMATION_CLASS kind)
	{
		if (kind != FileEndOfFileInformation)
			stop_with("a setting of a file that this disk does not know", kind);
		set_size(open_file_of(file)->file, ((FILE_END_OF_FILE_INFORMATION *)information)->EndOfFile.LowPart);
		return STATUS_SUCCESS;
	}
}
