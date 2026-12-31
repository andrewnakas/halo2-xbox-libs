// Files and folders, as the base library asks for them. Begin with NtCreateFile. Which path of the PC is meant says find_place (paths.cpp).
//
// The rules of the console count here, not those of the PC: who may open a file twice, that a file which can only be read cannot be deleted either, and that a
// file is gone when its last handle is closed. All calls are done when they come back, also overlapped ones, whose end a program of the console may have to
// wait for.
#include "parts.h"

const dword k_read = GENERIC_READ | GENERIC_ALL | FILE_READ_DATA, k_write = GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA;

struct s_file                     // what a handle for a file, a folder or a partition stands for
{
	DISPATCHER_HEADER header;     // always signaled: nothing goes on by itself
	LIST_ENTRY all;               // its place in g_files
	s_place place;
	bool is_folder;
	dword access, share;
	int64 position;
	bool deletes;                 // the file goes with the last handle for it
	s_system_file *file;          // 0 for a folder
	char pattern[k_path_size];    // of a search in the folder
	char **names;                 // what it has found, or 0 before it begins
	dword name_count, next_name;
};

static LIST_ENTRY g_files = { &g_files, &g_files };

static s_file *file_behind(HANDLE handle) { return (s_file *)object_behind(handle, _kind_file); }

const s_place *place_behind(HANDLE handle)
{
	const s_file *file = file_behind(handle);
	return file != 0 ? &file->place : 0;
}

// The status of the kernel for an answer of the PC's own system.
static NTSTATUS status_of(e_answer answer)
{
	static const DWORD k_status[] = { STATUS_SUCCESS, STATUS_OBJECT_NAME_NOT_FOUND, STATUS_ACCESS_DENIED, STATUS_DISK_FULL, STATUS_DIRECTORY_NOT_EMPTY,
		STATUS_UNSUCCESSFUL };
	return k_status[answer];
}

NTSTATUS finish_call(IO_STATUS_BLOCK *io, NTSTATUS status, dword information)
{
	io->Status = status;
	io->Information = information;
	return status;
}

// ---- opening and closing

// Whether somebody who shares a file in this way forbids another one this access.
static bool forbids(dword share, dword access)
{
	return access & k_read && !(share & FILE_SHARE_READ) || access & k_write && !(share & FILE_SHARE_WRITE) || access & DELETE && !(share & FILE_SHARE_DELETE);
}

// Whether a file or a folder that is there can be opened in this way, as a status.
static NTSTATUS why_not_open(const s_place *place, const s_entry *entry, dword access, dword share, dword disposition, dword options)
{
	if (disposition == FILE_CREATE)
		return STATUS_OBJECT_NAME_COLLISION;
	if (place->is_disc && (access & (k_write | DELETE | FILE_WRITE_ATTRIBUTES) || disposition != FILE_OPEN && disposition != FILE_OPEN_IF))
		return STATUS_ACCESS_DENIED;
	if (entry->attributes & FILE_ATTRIBUTE_DIRECTORY)
		return options & FILE_NON_DIRECTORY_FILE ? STATUS_FILE_IS_A_DIRECTORY : STATUS_SUCCESS;
	if (options & FILE_DIRECTORY_FILE)
		return STATUS_NOT_A_DIRECTORY;
	if (access & k_write && entry->attributes & FILE_ATTRIBUTE_READONLY)
		return STATUS_ACCESS_DENIED;
	if (options & FILE_DELETE_ON_CLOSE && entry->attributes & FILE_ATTRIBUTE_READONLY)
		return STATUS_CANNOT_DELETE;
	for (LIST_ENTRY *at = g_files.Flink; at != &g_files; at = at->Flink)
	{
		const s_file *other = CONTAINING_RECORD(at, s_file, all);
		if (strcasecmp(other->place.path, place->path) == 0 && (forbids(other->share, access) || forbids(share, other->access)))
			return STATUS_SHARING_VIOLATION;
	}
	return STATUS_SUCCESS;
}

// Makes a file or a folder that is not there. Returns the status.
static NTSTATUS make_entry(const s_place *place, dword disposition, dword options)
{
	if (disposition == FILE_OPEN || disposition == FILE_OVERWRITE)
		return STATUS_OBJECT_NAME_NOT_FOUND;
	if (place->is_disc)
		return STATUS_ACCESS_DENIED;
	return status_of(options & FILE_DIRECTORY_FILE ? system_folder_make(place->path) : system_file_make(place->path));
}

// Forgets what a search in the folder has found.
static void forget_search(s_file *file)
{
	for (dword i = 0; i < file->name_count; i++)
		free(file->names[i]);
	free(file->names);
	file->names = 0;
	file->name_count = file->next_name = 0;
}

// The last handle is closed. A file that is to be deleted goes when nobody else has it open; that one deletes it then.
static void close_file(void *closed)
{
	s_file *file = (s_file *)closed;

	RemoveEntryList(&file->all)
	if (file->file != 0)
		system_file_close(file->file);
	forget_search(file);
	for (LIST_ENTRY *at = g_files.Flink; file->deletes && at != &g_files; at = at->Flink)
	{
		s_file *other = CONTAINING_RECORD(at, s_file, all);
		if (strcasecmp(other->place.path, file->place.path) == 0)
			other->deletes = true, file->deletes = false;
	}
	if (file->deletes)
		system_delete(file->place.path, file->is_folder);
}

// Makes the object for a file or a folder that is there, opens the file on the PC, and empties it if `empties` says so. Returns the status; `opened` gets the
// object if that is a success.
static NTSTATUS open_entry(const s_place *place, bool is_folder, bool to_write, bool empties, s_file **opened)
{
	s_file *file = (s_file *)object_make(_kind_file, NotificationEvent, 1, sizeof(s_file), close_file);
	NTSTATUS status = STATUS_SUCCESS;

	InsertTailList(&g_files, &file->all)
	file->place = *place;
	file->is_folder = is_folder;
	if (!is_folder)
		status = status_of(system_file_open(place->path, to_write || empties, &file->file));
	if (NT_SUCCESS(status) && !is_folder && empties)
		status = status_of(system_file_set_size(file->file, 0));
	if (NT_SUCCESS(status))
		*opened = file;
	else
		object_release(file);
	return status;
}

// Opens a file or a folder, makes it, or empties it, as `disposition` says. `io` gets what was done.
extern "C" NTSTATUS NTAPI NtCreateFile(PHANDLE handle, ACCESS_MASK access, POBJECT_ATTRIBUTES name, PIO_STATUS_BLOCK io, PLARGE_INTEGER, ULONG attributes,
	ULONG share, ULONG disposition, ULONG options)
{
	const dword k_attributes = 0x7fff & ~FILE_ATTRIBUTE_NORMAL;      // the higher bits are options of the call
	const bool empties = disposition == FILE_SUPERSEDE || disposition == FILE_OVERWRITE || disposition == FILE_OVERWRITE_IF;
	s_place place;
	s_entry entry;
	s_file *file;

	// makes it if it is not there, and else sees whether it can be opened
	NTSTATUS status = find_place(name, &place);
	if (!NT_SUCCESS(status))
		return status;
	const bool is_there = system_look(place.path, &entry);
	if (!is_there)
		status = make_entry(&place, place.is_partition ? FILE_OPEN_IF : disposition, options);
	else if (!place.is_partition)
		status = why_not_open(&place, &entry, access, share, disposition, options);
	if (!NT_SUCCESS(status))
		return status;
	// opens it
	const bool is_folder = is_there ? (entry.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 : (options & FILE_DIRECTORY_FILE) != 0;
	status = open_entry(&place, is_folder, access & k_write || place.is_partition, is_there && empties, &file);
	if (!NT_SUCCESS(status))
		return status;
	file->access = access;
	file->share = place.is_partition ? FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE : share;
	if (!is_there && attributes & k_attributes)         // not before: who makes a file that can only be read may write into it
		system_set_attributes(place.path, attributes & k_attributes | (is_folder ? FILE_ATTRIBUTE_DIRECTORY : 0));
	// gives a handle for it
	status = give_handle(file, handle);
	if (!NT_SUCCESS(status))
		return status;
	file->deletes = (options & FILE_DELETE_ON_CLOSE) != 0;           // not before: what could not be opened stays
	return finish_call(io, status, !is_there ? FILE_CREATED : empties && !is_folder ? FILE_OVERWRITTEN : FILE_OPENED);
}

// Opens a file or a folder that is there.
extern "C" NTSTATUS NTAPI NtOpenFile(PHANDLE handle, ACCESS_MASK access, POBJECT_ATTRIBUTES name, PIO_STATUS_BLOCK io, ULONG share, ULONG options)
{
	return NtCreateFile(handle, access, name, io, 0, 0, share, FILE_OPEN, options);
}

// ---- reading and writing

// The end of NtReadFile and NtWriteFile: the position of a file goes on, and the event is signaled.
static NTSTATUS finish_transfer(s_file *file, HANDLE event, PIO_STATUS_BLOCK io, int64 place, NTSTATUS status, dword moved)
{
	if (status != 0 && status != (NTSTATUS)STATUS_END_OF_FILE)
		return status;
	file->position = place + moved;
	if (event != 0)
		NtSetEvent(event, 0);
	return finish_call(io, status, moved);
}

// Reads from a file: at a place, or without one where the last call has ended. `io` gets the status and how many bytes.
extern "C" NTSTATUS NTAPI NtReadFile(HANDLE handle, HANDLE event, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK io, PVOID buffer, ULONG size, PLARGE_INTEGER offset)
{
	s_file *file = file_behind(handle);
	dword moved = 0;

	if (file == 0 || file->is_folder)
		return STATUS_INVALID_HANDLE;
	if (!(file->access & k_read))
		return STATUS_ACCESS_DENIED;
	const int64 place = offset != 0 ? offset->QuadPart : file->position;
	NTSTATUS status = status_of(system_file_read(file->file, place, buffer, size, &moved));
	if (file->place.is_partition && moved < size)       // what was never written is 0, and a partition does not end there
	{
		memset((byte *)buffer + moved, 0, size - moved);
		moved = size;
	}
	if (status == 0 && moved == 0 && size != 0)
		status = STATUS_END_OF_FILE;
	return finish_transfer(file, event, io, place, status, moved);
}

// Sets where a file ends. The disk of the console knows no holes in a file: one that becomes longer has its room from then on, or there is not enough left and
// it stays as it was. A program that has made its file long enough counts on being able to fill it.
static NTSTATUS set_end(const s_file *file, int64 end)
{
	int64 total, left;

	if (file->file == 0)
		return STATUS_INVALID_PARAMETER;
	system_room(file->place.path, &total, &left);
	if (end - system_file_size(file->file) > left)
		return STATUS_DISK_FULL;
	return status_of(system_file_set_size(file->file, end));
}

// Writes to a file, as NtReadFile reads.
extern "C" NTSTATUS NTAPI NtWriteFile(HANDLE handle, HANDLE event, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK io, PVOID buffer, ULONG size,
	PLARGE_INTEGER offset)
{
	s_file *file = file_behind(handle);

	if (file == 0 || file->is_folder)
		return STATUS_INVALID_HANDLE;
	if (!(file->access & k_write))
		return STATUS_ACCESS_DENIED;
	const int64 place = offset != 0 ? offset->QuadPart : file->position;
	NTSTATUS status = place > system_file_size(file->file) ? set_end(file, place) : STATUS_SUCCESS;         // what lies between belongs to the file, too
	if (NT_SUCCESS(status))
		status = status_of(system_file_write(file->file, place, buffer, size));
	return finish_transfer(file, event, io, place, status, size);
}

// Comes back when all that was written is on the disk.
extern "C" NTSTATUS NTAPI NtFlushBuffersFile(HANDLE handle, PIO_STATUS_BLOCK io)
{
	const s_file *file = file_behind(handle);
	if (file == 0)
		return STATUS_INVALID_HANDLE;
	return finish_call(io, file->file != 0 ? status_of(system_file_flush(file->file)) : STATUS_SUCCESS, 0);
}

// ---- what is known of a file

static int64 room_for(int64 size) { return (size + k_cluster - 1) / k_cluster * k_cluster; }

// Puts what is known of a file into the record of the kernel.
static void tell_entry(const s_entry *entry, PFILE_NETWORK_OPEN_INFORMATION information)
{
	information->CreationTime.QuadPart = entry->created;
	information->LastAccessTime.QuadPart = entry->used;
	information->LastWriteTime.QuadPart = information->ChangeTime.QuadPart = entry->written;
	information->AllocationSize.QuadPart = room_for(entry->size);
	information->EndOfFile.QuadPart = entry->size;
	information->FileAttributes = entry->attributes;
}

// Tells times, size and attributes of a file by its name.
extern "C" NTSTATUS NTAPI NtQueryFullAttributesFile(POBJECT_ATTRIBUTES name, PFILE_NETWORK_OPEN_INFORMATION information)
{
	s_place place;
	s_entry entry;
	NTSTATUS status = find_place(name, &place);

	if (!NT_SUCCESS(status))
		return status;
	if (!system_look(place.path, &entry))
		return STATUS_OBJECT_NAME_NOT_FOUND;
	tell_entry(&entry, information);
	return STATUS_SUCCESS;
}

// Tells the position of an open file, or its times, size and attributes.
extern "C" NTSTATUS NTAPI NtQueryInformationFile(HANDLE handle, PIO_STATUS_BLOCK io, PVOID information, ULONG size, FILE_INFORMATION_CLASS kind)
{
	const s_file *file = file_behind(handle);
	s_entry entry;

	if (file == 0)
		return STATUS_INVALID_HANDLE;
	if (kind == FilePositionInformation)
		((PLARGE_INTEGER)information)->QuadPart = file->position;
	else if (kind == FileNetworkOpenInformation && system_look(file->place.path, &entry))
		tell_entry(&entry, (PFILE_NETWORK_OPEN_INFORMATION)information);
	else
		return STATUS_INVALID_PARAMETER;
	return finish_call(io, STATUS_SUCCESS, size);
}

// Sets times and attributes. What is 0 in the record stays as it is.
static void set_basic(const s_file *file, const FILE_BASIC_INFORMATION *wanted)
{
	s_entry entry;
	if (!system_look(file->place.path, &entry))
		return;
	if (wanted->FileAttributes != 0)
		system_set_attributes(file->place.path, wanted->FileAttributes & ~(FILE_ATTRIBUTE_NORMAL | FILE_ATTRIBUTE_DIRECTORY)
			| entry.attributes & FILE_ATTRIBUTE_DIRECTORY);
	entry.created = wanted->CreationTime.QuadPart != 0 ? wanted->CreationTime.QuadPart : entry.created;
	entry.used = wanted->LastAccessTime.QuadPart != 0 ? wanted->LastAccessTime.QuadPart : entry.used;
	entry.written = wanted->LastWriteTime.QuadPart != 0 ? wanted->LastWriteTime.QuadPart : entry.written;
	system_set_times(file->place.path, &entry);
}

// Whether a file can be deleted, as a status.
static NTSTATUS why_not_delete(const s_file *file)
{
	bool is_empty = true;
	s_entry entry;

	if (!system_look(file->place.path, &entry))
		return STATUS_OBJECT_NAME_NOT_FOUND;
	if (file->is_folder)
		system_folder_list(file->place.path, [](void *empty, const char *) { *(bool *)empty = false; }, &is_empty);
	if (!is_empty)
		return STATUS_DIRECTORY_NOT_EMPTY;
	return entry.attributes & FILE_ATTRIBUTE_READONLY ? STATUS_CANNOT_DELETE : STATUS_SUCCESS;
}

// Changes something of an open file: times and attributes, whether it is deleted when it is closed, its position, or where it ends. The room that is kept for
// it is the PC's own matter.
extern "C" NTSTATUS NTAPI NtSetInformationFile(HANDLE handle, PIO_STATUS_BLOCK io, PVOID information, ULONG, FILE_INFORMATION_CLASS kind)
{
	s_file *file = file_behind(handle);
	NTSTATUS status = STATUS_SUCCESS;

	if (file == 0)
		return STATUS_INVALID_HANDLE;
	switch (kind)
	{
	case FileBasicInformation:
		set_basic(file, (const FILE_BASIC_INFORMATION *)information);
		break;
	case FileDispositionInformation:
		file->deletes = ((const FILE_DISPOSITION_INFORMATION *)information)->DeleteFile != 0;
		if (file->deletes)
			status = why_not_delete(file);
		file->deletes = file->deletes && NT_SUCCESS(status);
		break;
	case FilePositionInformation:
		file->position = ((const FILE_POSITION_INFORMATION *)information)->CurrentByteOffset.QuadPart;
		break;
	case FileEndOfFileInformation:
		status = set_end(file, ((const FILE_END_OF_FILE_INFORMATION *)information)->EndOfFile.QuadPart);
		break;
	case FileAllocationInformation:
		break;
	default:
		status = STATUS_INVALID_PARAMETER;
	}
	return NT_SUCCESS(status) ? finish_call(io, status, 0) : status;
}

// ---- searching a folder

// Whether a name fits a pattern, in which `*` stands for any characters and `?` for one.
static bool fits(const char *name, const char *pattern)
{
	for (; *pattern != 0; name++, pattern++)
	{
		if (*pattern == '*')
		{
			while (*name != 0 && !fits(name, pattern + 1))
				name++;
			return fits(name, pattern + 1);
		}
		if (*name == 0 || *pattern != '?' && tolower((byte)*name) != tolower((byte)*pattern))
			return false;
	}
	return *name == 0;
}

// Adds a name to those that a search has found, in the order of the letters: so each PC gives the same one.
static void add_found(void *searching, const char *name)
{
	s_file *file = (s_file *)searching;
	dword place = file->name_count;

	if (file->pattern[0] != 0 && !fits(name, file->pattern))
		return;
	file->names = (char **)realloc(file->names, (file->name_count + 1) * sizeof(char *));
	for (; place > 0 && strcasecmp(file->names[place - 1], name) > 0; place--)
		file->names[place] = file->names[place - 1];
	file->names[place] = strdup(name);
	file->name_count++;
}

// Tells the next entry of a folder whose name fits the pattern, which only counts in the first call. Returns STATUS_NO_SUCH_FILE if there is none at all, and
// STATUS_NO_MORE_FILES at the end.
extern "C" NTSTATUS NTAPI NtQueryDirectoryFile(HANDLE handle, HANDLE, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK io, PVOID buffer, ULONG size,
	FILE_INFORMATION_CLASS, POBJECT_STRING pattern, BOOLEAN restart)
{
	s_file *file = file_behind(handle);
	FILE_DIRECTORY_INFORMATION *found = (FILE_DIRECTORY_INFORMATION *)buffer;
	char path[2 * k_path_size];
	s_entry entry;

	if (file == 0 || !file->is_folder)
		return STATUS_INVALID_HANDLE;
	const bool is_first = file->names == 0;
	if (is_first && pattern != 0)
		snprintf(file->pattern, sizeof(file->pattern), "%.*s", (int)pattern->Length, pattern->Buffer);
	if (is_first || restart)
	{
		forget_search(file);
		file->names = (char **)malloc(sizeof(char *));  // so that the search has begun, also if it finds nothing
		system_folder_list(file->place.path, add_found, file);
	}
	while (file->next_name < file->name_count)
	{
		const char *name = file->names[file->next_name++];
		const dword length = strlen(name);
		snprintf(path, sizeof(path), "%s/%s", file->place.path, name);
		if (!system_look(path, &entry) || offsetof(FILE_DIRECTORY_INFORMATION, FileName) + length > size)
			continue;                                   // deleted meanwhile, or a name that the PC allows and the console does not
		memset(found, 0, offsetof(FILE_DIRECTORY_INFORMATION, FileName));
		found->CreationTime.QuadPart = entry.created;
		found->LastAccessTime.QuadPart = entry.used;
		found->LastWriteTime.QuadPart = found->ChangeTime.QuadPart = entry.written;
		found->EndOfFile.QuadPart = entry.size;
		found->AllocationSize.QuadPart = room_for(entry.size);
		found->FileAttributes = entry.attributes;
		found->FileNameLength = length;
		memcpy(found->FileName, name, length);
		return finish_call(io, STATUS_SUCCESS, offsetof(FILE_DIRECTORY_INFORMATION, FileName) + length);
	}
	return is_first ? STATUS_NO_SUCH_FILE : STATUS_NO_MORE_FILES;
}
