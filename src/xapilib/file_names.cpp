// Files and folders by their names: making and deleting folders, finding files, attributes, deleting files. Begin with
// FindFirstFileA. XapiNukeDirectory deletes a folder with everything in it.
// @flags /O1 /Oi
#include "xapi_lib.h"

#define FILE_ATTRIBUTE_OFFLINE 0x1000
#define FILE_ATTRIBUTE_NOT_CONTENT_INDEXED 0x2000
// The attributes that can be set, besides FILE_ATTRIBUTE_READONLY
#define KEPT_ATTRIBUTES (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_TEMPORARY \
	| FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED)

// Bytes for one entry of a folder: a FILE_DIRECTORY_INFORMATION with the name
#define k_directory_buffer 0x148               // when files are looked for
#define k_nuke_buffer 0x146                    // when a folder is deleted with everything in it

// Makes a folder. Returns FALSE on failure, also if it exists already. `security` is ignored.
// @retail 0x331a35
BOOL WINAPI CreateDirectoryA(const char *path, void *security)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	IO_STATUS_BLOCK io;
	HANDLE directory;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtCreateFile(&directory, k_read_directory, &attributes, &io, 0, FILE_ATTRIBUTE_NORMAL, k_share_read_write, FILE_CREATE, k_open_directory);
	if (NT_SUCCESS(status))
	{
		NtClose(directory);
		return TRUE;
	}
	XapiSetLastNTError(status);
	return FALSE;
}

// Deletes a folder, which must be empty. Returns FALSE on failure.
// @retail 0x331aa1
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
	status = NtOpenFile(&directory, DELETE | SYNCHRONIZE, &attributes, &io, k_share_all, k_open_directory);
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

// Turns the kernel's entry of a folder into that of Win32. The short name stays empty.
// @retail 0x331b2f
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

// Finds the first file that fits `path`. Only its last part may hold wildcards. Returns a handle for FindNextFileA, or
// INVALID_HANDLE_VALUE if there is no such file. The handle is that of the folder, so CloseHandle ends the search.
// @retail 0x331b9b
HANDLE WINAPI FindFirstFileA(const char *path, s_find_data *data)
{
	BYTE buffer[k_directory_buffer];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name, pattern;
	IO_STATUS_BLOCK io;
	HANDLE directory;
	ULONG length;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	// divides the path behind the last backslash: `name` becomes the folder, `pattern` the rest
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
		SetLastError(ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	if (pattern.Length == 3 && pattern.Buffer[0] == '*' && pattern.Buffer[1] == '.' && pattern.Buffer[2] == '*')
		pattern.Length = 0;                  // *.* stands for all files, also those without a dot
	status = NtOpenFile(&directory, k_read_directory, &attributes, &io, k_share_read_write, k_open_directory);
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

// Finds the next file of a search. Returns FALSE if there is none.
// @retail 0x331ca8
BOOL WINAPI FindNextFileA(HANDLE find, s_find_data *data)
{
	BYTE buffer[k_directory_buffer];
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

// Deletes everything in a folder and then the folder itself. `buffer` holds one entry of a folder (k_nuke_buffer bytes) and
// serves the folders below as well. Stops at the first entry that cannot be opened and at the first file that cannot be deleted,
// and returns that status. As in the original, a failure inside a folder below is not noticed; this folder is not empty then and
// cannot be deleted either.
// @retail 0x2d680c
NTSTATUS WINAPI XapiNukeDirectoryFromHandle(HANDLE directory, FILE_DIRECTORY_INFORMATION *buffer)
{
	FILE_BASIC_INFORMATION basic;
	FILE_DISPOSITION_INFORMATION disposition;
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	IO_STATUS_BLOCK io;
	HANDLE file;
	BOOLEAN restart, is_directory;
	NTSTATUS status;

	// opens one entry after the other and deletes it
	restart = TRUE;
	do
	{
		status = NtQueryDirectoryFile(directory, 0, 0, 0, &io, buffer, k_nuke_buffer, FileDirectoryInformation, 0, restart);
		restart = FALSE;
		if (!NT_SUCCESS(status))
			break;
		is_directory = (BOOLEAN)((buffer->FileAttributes >> 4) & 1);      // FILE_ATTRIBUTE_DIRECTORY
		buffer->FileName[buffer->FileNameLength] = 0;
		RtlInitAnsiString(&name, buffer->FileName);
		InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, directory, 0);
		status = NtOpenFile(&file, DELETE | SYNCHRONIZE | FILE_WRITE_ATTRIBUTES | (is_directory ? FILE_LIST_DIRECTORY : 0), &attributes, &io, k_share_all,
			FILE_OPEN_FOR_BACKUP_INTENT | (is_directory ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE));
		if (!NT_SUCCESS(status))
			break;
		if (is_directory)
			XapiNukeDirectoryFromHandle(file, buffer);          // its status is not looked at
		else
		{
			if (buffer->FileAttributes & FILE_ATTRIBUTE_READONLY)
			{
				memset(&basic, 0, sizeof(basic));
				basic.FileAttributes = (buffer->FileAttributes & KEPT_ATTRIBUTES) | FILE_ATTRIBUTE_NORMAL;
				status = NtSetInformationFile(file, &io, &basic, sizeof(basic), FileBasicInformation);
			}
			if (NT_SUCCESS(status))
			{
				disposition.DeleteFile = TRUE;
				status = NtSetInformationFile(file, &io, &disposition, sizeof(disposition), FileDispositionInformation);
			}
		}
		NtClose(file);
	} while (NT_SUCCESS(status));
	if (status == STATUS_NO_MORE_FILES || status == STATUS_NO_SUCH_FILE)
	{
		// All entries are gone: now the folder, which may be read only itself. As in the original, the attributes that it gets for this are not
		// its own but what is left in the buffer: those of the last entry that was read here or in a folder below, or for an empty folder
		// what stood there before.
		memset(&basic, 0, sizeof(basic));
		basic.FileAttributes = (buffer->FileAttributes & KEPT_ATTRIBUTES) | FILE_ATTRIBUTE_NORMAL;
		NtSetInformationFile(directory, &io, &basic, sizeof(basic), FileBasicInformation);
		disposition.DeleteFile = TRUE;
		status = NtSetInformationFile(directory, &io, &disposition, sizeof(disposition), FileDispositionInformation);
	}
	return status;
}

// Deletes a folder with everything in it. `path` starts at the folder `root`; with `root` 0 it is a full path of the kernel.
// Returns 0, or the status of what failed, see XapiNukeDirectoryFromHandle.
// @retail 0x2d6989
NTSTATUS WINAPI XapiNukeDirectory(const char *path, HANDLE root)
{
	BYTE buffer[k_nuke_buffer];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	IO_STATUS_BLOCK io;
	HANDLE file;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, root, 0);
	status = NtOpenFile(&file, DELETE | FILE_WRITE_ATTRIBUTES | k_read_directory, &attributes, &io, k_share_read_write, k_open_directory);
	if (NT_SUCCESS(status))
	{
		status = XapiNukeDirectoryFromHandle(file, (FILE_DIRECTORY_INFORMATION *)buffer);
		NtClose(file);
	}
	return status;
}

// Sets the attributes of a file or folder; only KEPT_ATTRIBUTES and FILE_ATTRIBUTE_READONLY count. Returns FALSE on failure.
// @retail 0x2d69f8
extern "C" BOOL WINAPI SetFileAttributesA(const char *path, DWORD file_attributes)
{
	FILE_BASIC_INFORMATION basic;
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	IO_STATUS_BLOCK io;
	HANDLE file;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtOpenFile(&file, SYNCHRONIZE | FILE_WRITE_ATTRIBUTES, &attributes, &io, k_share_all,
		FILE_OPEN_FOR_BACKUP_INTENT | FILE_SYNCHRONOUS_IO_NONALERT);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	memset(&basic, 0, sizeof(basic));
	basic.FileAttributes = (file_attributes & (KEPT_ATTRIBUTES | FILE_ATTRIBUTE_READONLY)) | FILE_ATTRIBUTE_NORMAL;
	status = NtSetInformationFile(file, &io, &basic, sizeof(basic), FileBasicInformation);
	NtClose(file);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

// Returns the attributes of a file or folder, or INVALID_FILE_ATTRIBUTES on failure.
// @retail 0x2d6a9e
extern "C" DWORD WINAPI GetFileAttributesA(const char *path)
{
	FILE_NETWORK_OPEN_INFORMATION information;
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtQueryFullAttributesFile(&attributes, &information);
	if (NT_SUCCESS(status))
		return information.FileAttributes;
	XapiSetLastNTError(status);
	return INVALID_FILE_ATTRIBUTES;
}

// Reads the attributes, times and size of a file or folder. `level` is ignored. Returns FALSE on failure.
// @retail 0x2d6ae9
extern "C" BOOL WINAPI GetFileAttributesExA(const char *path, int level, s_file_attribute_data *data)
{
	FILE_NETWORK_OPEN_INFORMATION information;
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtQueryFullAttributesFile(&attributes, &information);
	if (NT_SUCCESS(status))
	{
		data->attributes = information.FileAttributes;
		data->creation = *(s_file_time *)&information.CreationTime;
		data->access = *(s_file_time *)&information.LastAccessTime;
		data->write = *(s_file_time *)&information.LastWriteTime;
		data->size_high = information.EndOfFile.HighPart;
		data->size_low = information.EndOfFile.LowPart;
		return TRUE;
	}
	XapiSetLastNTError(status);
	return FALSE;
}

// Deletes a file. Returns FALSE on failure.
// @retail 0x2d6b6b
BOOL WINAPI DeleteFileA(const char *path)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	IO_STATUS_BLOCK io;
	HANDLE file;
	FILE_DISPOSITION_INFORMATION disposition;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtOpenFile(&file, DELETE, &attributes, &io, k_share_all, FILE_OPEN_FOR_BACKUP_INTENT | FILE_NON_DIRECTORY_FILE);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	disposition.DeleteFile = TRUE;
	status = NtSetInformationFile(file, &io, &disposition, sizeof(disposition), FileDispositionInformation);
	NtClose(file);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}
