// Opening files, reading and writing, positions and sizes. Begin with CreateFileA and ReadFile. GetOverlappedResult, at the end,
// waits for what was begun with an OVERLAPPED record.
// @flags /O1 /Oi
#include "xapi_lib.h"

#define k_no_completion 1                      // the lowest bit of an event's handle: do not tell a completion port

#define k_create_attributes 0x7fa7             // the attributes that a new file may get; the rest of the word are flags

// Opens or makes a file. Returns INVALID_HANDLE_VALUE on failure. On success the last error is ERROR_ALREADY_EXISTS if
// CREATE_ALWAYS or OPEN_ALWAYS found a file, else 0. TRUNCATE_EXISTING needs GENERIC_WRITE. A folder can be opened only with
// FILE_FLAG_BACKUP_SEMANTICS. `security` and `model` are ignored.
// @retail 0x2d2750
HANDLE WINAPI CreateFileA(const char *path, DWORD access, DWORD share, void *security, DWORD disposition, DWORD flags, HANDLE model)
{
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	OBJECT_STRING name;
	HANDLE file;
	ULONG create, options;
	BOOL directory;
	NTSTATUS status;

	switch (disposition)
	{
	case TRUNCATE_EXISTING:
		create = FILE_OVERWRITE;
		if (access & GENERIC_WRITE)
			break;
	default:
		XapiSetLastNTError(STATUS_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	case OPEN_ALWAYS:
		create = FILE_OPEN_IF;
		break;
	case OPEN_EXISTING:
		create = FILE_OPEN;
		break;
	case CREATE_ALWAYS:
		create = FILE_OVERWRITE_IF;
		break;
	case CREATE_NEW:
		create = FILE_CREATE;
		break;
	}
	RtlInitAnsiString(&name, path);
	if (name.Length > 1 && path[name.Length - 1] == '\\')
		directory = TRUE;
	else
		directory = FALSE;
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	options = (flags & FILE_FLAG_WRITE_THROUGH ? FILE_WRITE_THROUGH : 0) | (flags & FILE_FLAG_NO_BUFFERING ? FILE_NO_INTERMEDIATE_BUFFERING : 0)
		| (flags & FILE_FLAG_SEQUENTIAL_SCAN ? FILE_SEQUENTIAL_ONLY : 0) | (flags & FILE_FLAG_RANDOM_ACCESS ? FILE_RANDOM_ACCESS : 0)
		| (flags & FILE_FLAG_BACKUP_SEMANTICS ? FILE_OPEN_FOR_BACKUP_INTENT : 0) | (flags & FILE_FLAG_OVERLAPPED ? 0 : FILE_SYNCHRONOUS_IO_NONALERT);
	if (flags & FILE_FLAG_DELETE_ON_CLOSE)
	{
		options |= FILE_DELETE_ON_CLOSE;
		access |= DELETE;
	}
	if (!(flags & FILE_FLAG_BACKUP_SEMANTICS))
		options |= FILE_NON_DIRECTORY_FILE;
	status = NtCreateFile(&file, access | SYNCHRONIZE | FILE_READ_ATTRIBUTES, &attributes, &io, 0, flags & k_create_attributes, share, create, options);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		if (status == STATUS_OBJECT_NAME_COLLISION)
			SetLastError(ERROR_FILE_EXISTS);
		else if (status == STATUS_FILE_IS_A_DIRECTORY)
		{
			if (directory)
				SetLastError(ERROR_PATH_NOT_FOUND);
			else
				SetLastError(ERROR_ACCESS_DENIED);
		}
		return INVALID_HANDLE_VALUE;
	}
	if ((disposition == CREATE_ALWAYS && io.Information == FILE_OVERWRITTEN) || (disposition == OPEN_ALWAYS && io.Information == FILE_OPENED))
		SetLastError(ERROR_ALREADY_EXISTS);
	else
		SetLastError(0);
	return file;
}

// Reads from a file, with `overlapped` from the position that it names. At the end of the file an ordinary read returns TRUE
// with 0 bytes, an overlapped one FALSE. An overlapped read that is still running gives FALSE with ERROR_IO_PENDING. `read` may be 0
// only with `overlapped`.
// @retail 0x2d2241
BOOL WINAPI ReadFile(HANDLE file, void *buffer, DWORD size, DWORD *read, OVERLAPPED *overlapped)
{
	LARGE_INTEGER offset;
	IO_STATUS_BLOCK io;
	NTSTATUS status;
	if (read != 0)
		*read = 0;
	if (overlapped != 0)
	{
		offset.LowPart = overlapped->Offset;
		offset.HighPart = overlapped->OffsetHigh;
		overlapped->Internal = STATUS_PENDING;
		status = NtReadFile(file, overlapped->hEvent, 0, (ULONG_PTR)overlapped->hEvent & k_no_completion ? 0 : overlapped,
			(PIO_STATUS_BLOCK)overlapped, buffer, size, &offset);
		if (NT_SUCCESS(status) && status != STATUS_PENDING)
		{
			if (read != 0)
				*read = overlapped->InternalHigh;
			return TRUE;
		}
		if (status == STATUS_END_OF_FILE)
		{
			if (read != 0)
				*read = 0;
			XapiSetLastNTError(STATUS_END_OF_FILE);
			return FALSE;
		}
		XapiSetLastNTError(status);
		return FALSE;
	}
	else
	{
		status = NtReadFile(file, 0, 0, 0, &io, buffer, size, 0);
		if (status == STATUS_PENDING)
		{
			status = NtWaitForSingleObject(file, FALSE, 0);
			if (NT_SUCCESS(status))
				status = io.Status;
		}
		if (NT_SUCCESS(status))
		{
			*read = io.Information;
			return TRUE;
		}
		if (status == STATUS_END_OF_FILE)
		{
			*read = 0;
			return TRUE;
		}
		if (NT_WARNING(status))
			*read = io.Information;
		XapiSetLastNTError(status);
		return FALSE;
	}
}

// Writes to a file, with `overlapped` at the position that it names. FALSE on failure, and with ERROR_IO_PENDING if an
// overlapped write is still running. `written` may be 0 only with `overlapped`.
// @retail 0x2d232e
BOOL WINAPI WriteFile(HANDLE file, const void *buffer, DWORD size, DWORD *written, OVERLAPPED *overlapped)
{
	LARGE_INTEGER offset;
	IO_STATUS_BLOCK io;
	NTSTATUS status;
	if (written != 0)
		*written = 0;
	if (overlapped != 0)
	{
		offset.LowPart = overlapped->Offset;
		offset.HighPart = overlapped->OffsetHigh;
		overlapped->Internal = STATUS_PENDING;
		status = NtWriteFile(file, overlapped->hEvent, 0, (ULONG_PTR)overlapped->hEvent & k_no_completion ? 0 : overlapped,
			(PIO_STATUS_BLOCK)overlapped, (void *)buffer, size, &offset);
		if (!NT_ERROR(status) && status != STATUS_PENDING)
		{
			if (written != 0)
				*written = overlapped->InternalHigh;
			return TRUE;
		}
		XapiSetLastNTError(status);
		return FALSE;
	}
	else
	{
		status = NtWriteFile(file, 0, 0, 0, &io, (void *)buffer, size, 0);
		if (status == STATUS_PENDING)
		{
			status = NtWaitForSingleObject(file, FALSE, 0);
			if (NT_SUCCESS(status))
				status = io.Status;
		}
		if (NT_SUCCESS(status))
		{
			*written = io.Information;
			return TRUE;
		}
		if (NT_WARNING(status))
			*written = io.Information;
		XapiSetLastNTError(status);
		return FALSE;
	}
}

// Ends the file at its current position and frees the disk space behind it. FALSE on failure.
// @retail 0x2d2404
BOOL WINAPI SetEndOfFile(HANDLE file)
{
	IO_STATUS_BLOCK io;
	FILE_POSITION_INFORMATION position;
	FILE_END_OF_FILE_INFORMATION end;
	FILE_ALLOCATION_INFORMATION allocation;
	NTSTATUS status = NtQueryInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	end.EndOfFile = position.CurrentByteOffset;
	status = NtSetInformationFile(file, &io, &end, sizeof(end), FileEndOfFileInformation);
	if (NT_SUCCESS(status))
	{
		allocation.AllocationSize = position.CurrentByteOffset;
		status = NtSetInformationFile(file, &io, &allocation, sizeof(allocation), FileAllocationInformation);
		if (NT_SUCCESS(status))
			return TRUE;
	}
	XapiSetLastNTError(status);
	return FALSE;
}

// Moves the position of a file and returns its lower 32 bits. Returns -1 on failure; as -1 can also be a position, the last
// error is 0 then. Without `distance_high` positions from 4 GB on fail.
// @retail 0x2d2488
DWORD WINAPI SetFilePointer(HANDLE file, LONG distance, LONG *distance_high, DWORD method)
{
	IO_STATUS_BLOCK io;
	FILE_POSITION_INFORMATION position;
	FILE_NETWORK_OPEN_INFORMATION information;
	LARGE_INTEGER large;
	NTSTATUS status;

	if (distance_high != 0)
	{
		large.HighPart = *distance_high;
		large.LowPart = distance;
	}
	else
		large.QuadPart = distance;

	switch (method)
	{
	case FILE_BEGIN:
		position.CurrentByteOffset = large;
		break;
	case FILE_CURRENT:
		goto current;
	default:
current:
		status = NtQueryInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			return INVALID_SET_FILE_POINTER;
		}
		position.CurrentByteOffset.QuadPart += large.QuadPart;
		break;
	case FILE_END:
		status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			return INVALID_SET_FILE_POINTER;
		}
		position.CurrentByteOffset.QuadPart = information.EndOfFile.QuadPart + large.QuadPart;
		break;
	}
	if (position.CurrentByteOffset.QuadPart < 0)
	{
		SetLastError(ERROR_NEGATIVE_SEEK);
		return INVALID_SET_FILE_POINTER;
	}
	if (distance_high == 0 && (position.CurrentByteOffset.HighPart & 0x7fffffff))    // the position would need more than 32 bits
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return INVALID_SET_FILE_POINTER;
	}
	status = NtSetInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
	if (NT_SUCCESS(status))
	{
		if (distance_high != 0)
			*distance_high = position.CurrentByteOffset.HighPart;
		if (position.CurrentByteOffset.LowPart == INVALID_SET_FILE_POINTER)
			SetLastError(0);
		return position.CurrentByteOffset.LowPart;
	}
	else
	{
		XapiSetLastNTError(status);
		if (distance_high != 0)
			*distance_high = -1;
		return INVALID_SET_FILE_POINTER;
	}
}

// The same with 64 bits. FALSE on failure.
// @retail 0x2d2582
BOOL WINAPI SetFilePointerEx(HANDLE file, LARGE_INTEGER distance, LARGE_INTEGER *new_position, DWORD method)
{
	IO_STATUS_BLOCK io;
	FILE_POSITION_INFORMATION position;
	FILE_NETWORK_OPEN_INFORMATION information;
	NTSTATUS status;

	switch (method)
	{
	case FILE_BEGIN:
		position.CurrentByteOffset = distance;
		break;
	case FILE_CURRENT:
		goto current;
	default:
current:
		status = NtQueryInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			return FALSE;
		}
		position.CurrentByteOffset.QuadPart += distance.QuadPart;
		break;
	case FILE_END:
		status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			return FALSE;
		}
		position.CurrentByteOffset.QuadPart = information.EndOfFile.QuadPart + distance.QuadPart;
		break;
	}
	if (position.CurrentByteOffset.QuadPart < 0)
	{
		SetLastError(ERROR_NEGATIVE_SEEK);
		return FALSE;
	}
	status = NtSetInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
	if (NT_SUCCESS(status))
	{
		if (new_position != 0)
			*new_position = position.CurrentByteOffset;
		return TRUE;
	}
	XapiSetLastNTError(status);
	return FALSE;
}

// The times of a file, in units of 100 ns since 1601. Each may be left out with 0. FALSE on failure.
// @retail 0x2d264a
BOOL WINAPI GetFileTime(HANDLE file, LARGE_INTEGER *creation, LARGE_INTEGER *access, LARGE_INTEGER *write)
{
	IO_STATUS_BLOCK io;
	FILE_NETWORK_OPEN_INFORMATION information;
	NTSTATUS status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
	if (NT_SUCCESS(status))
	{
		if (creation != 0)
			*creation = information.CreationTime;
		if (access != 0)
			*access = information.LastAccessTime;
		if (write != 0)
			*write = information.LastWriteTime;
		return TRUE;
	}
	XapiSetLastNTError(status);
	return FALSE;
}

// Writes to the disk what is still in memory for a file. FALSE on failure.
// @retail 0x2d26b0
BOOL WINAPI FlushFileBuffers(HANDLE file)
{
	IO_STATUS_BLOCK io;
	NTSTATUS status = NtFlushBuffersFile(file, &io);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

// The size of a file in bytes. FALSE on failure.
// @retail 0x2d26d7
BOOL WINAPI GetFileSizeEx(HANDLE file, LARGE_INTEGER *size)
{
	IO_STATUS_BLOCK io;
	FILE_NETWORK_OPEN_INFORMATION information;
	NTSTATUS status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	*size = information.EndOfFile;
	return TRUE;
}

// The lower 32 bits of a file's size, and the upper ones if asked. Returns -1 on failure; as -1 can also be a size, the last
// error is 0 then.
// @retail 0x2d2715
DWORD WINAPI GetFileSize(HANDLE file, DWORD *size_high)
{
	LARGE_INTEGER size;
	if (GetFileSizeEx(file, &size))
	{
		if (size_high != 0)
			*size_high = size.HighPart;
		if (size.LowPart == INVALID_FILE_SIZE)
			SetLastError(0);
	}
	else
		size.LowPart = INVALID_FILE_SIZE;
	return size.LowPart;
}

// The number of bytes that an overlapped operation has transferred. FALSE with ERROR_IO_INCOMPLETE if it is still running and
// `wait` is not set, and FALSE if it has failed.
// @retail 0x2d1dab
BOOL WINAPI GetOverlappedResult(HANDLE file, OVERLAPPED *overlapped, DWORD *transferred, BOOL wait)
{
	if (overlapped->Internal == STATUS_PENDING)
	{
		DWORD result;
		if (wait)
			result = WaitForSingleObject(overlapped->hEvent != 0 ? overlapped->hEvent : file, INFINITE);
		else
			result = STATUS_TIMEOUT;
		if (result == STATUS_TIMEOUT)
		{
			SetLastError(ERROR_IO_INCOMPLETE);
			return FALSE;
		}
		if (result != 0)
			return FALSE;
	}
	*transferred = overlapped->InternalHigh;
	if (NT_SUCCESS(overlapped->Internal))
		return TRUE;
	XapiSetLastNTError(overlapped->Internal);
	return FALSE;
}
