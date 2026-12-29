// Opening files, reading and writing, positions and sizes. Begin with CreateFileA and ReadFile. A call with an s_overlapped record
// names the position itself and can go on after the function has returned. GetOverlappedResult, at the end, waits for such an
// operation.
// @flags /O1 /Oi
#include "xapi_lib.h"

// A completion port is a queue of the kernel that gets a record when an overlapped call ends.
#define k_no_completion 1                      // the lowest bit of an event's handle: do not tell the completion port

#define k_create_attributes 0x7fa7             // the attributes that a new file may get; the rest of the word are flags

// Opens or makes a file and returns its handle, or INVALID_HANDLE_VALUE on failure. On success the last error is
// ERROR_ALREADY_EXISTS if CREATE_ALWAYS or OPEN_ALWAYS found a file, else 0. TRUNCATE_EXISTING needs GENERIC_WRITE. A folder can
// be opened only with FILE_FLAG_BACKUP_SEMANTICS. `security` and `model` are ignored.
// @retail 0x2d2750
HANDLE WINAPI CreateFileA(const char *path, DWORD access, DWORD share, void *security, DWORD disposition, DWORD flags, HANDLE model)
{
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	OBJECT_STRING name;
	HANDLE file;
	ULONG create, options;
	BOOL ends_with_backslash;
	NTSTATUS status;

	// what Win32 asks for, in the kernel's numbers
	switch (disposition)
	{
	case TRUNCATE_EXISTING:
		create = FILE_OVERWRITE;
		if (access & GENERIC_WRITE)
			break;
		// falls through to the next case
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
	// the path, which counts from the folder of the drive letters
	RtlInitAnsiString(&name, path);
	if (name.Length > 1 && path[name.Length - 1] == '\\')
		ends_with_backslash = TRUE;
	else
		ends_with_backslash = FALSE;
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	// the flags of Win32 as options of the kernel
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
		// two of the kernel's errors get other numbers here than everywhere else
		XapiSetLastNTError(status);
		if (status == STATUS_OBJECT_NAME_COLLISION)
			SetLastError(ERROR_FILE_EXISTS);
		else if (status == STATUS_FILE_IS_A_DIRECTORY)
		{
			if (ends_with_backslash)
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

// Returns the last status of an ordinary read or write that began with `status`. If it is still running, waits for its end; if
// the wait fails, returns the status of the wait.
__forceinline NTSTATUS finished_status(HANDLE file, NTSTATUS status, IO_STATUS_BLOCK *io)
{
	if (status == STATUS_PENDING)
	{
		status = NtWaitForSingleObject(file, FALSE, 0);
		if (NT_SUCCESS(status))
			status = io->Status;
	}
	return status;
}

// Notes in the record of an overlapped call that it is running, and takes the position from it.
__forceinline void begin_overlapped(s_overlapped *overlapped, LARGE_INTEGER *offset)
{
	offset->LowPart = overlapped->offset;
	offset->HighPart = overlapped->offset_high;
	overlapped->internal = STATUS_PENDING;
}

// Returns what the kernel hands to a completion port when an overlapped call ends: the record, or 0 if the port gets no message about it.
__forceinline void *completion_context(s_overlapped *overlapped)
{
	return (ULONG_PTR)overlapped->event & k_no_completion ? 0 : overlapped;
}

// Reads `size` bytes from a file, with `overlapped` from the position that it names. At the end of the file an ordinary read
// returns TRUE with 0 bytes, an overlapped one FALSE. Returns FALSE on failure, and with ERROR_IO_PENDING if an overlapped read
// is still running. `read` gets the number of bytes and may be 0 only with `overlapped`.
// @retail 0x2d2241
BOOL WINAPI ReadFile(HANDLE file, void *buffer, DWORD size, DWORD *read, s_overlapped *overlapped)
{
	LARGE_INTEGER offset;
	IO_STATUS_BLOCK io;
	NTSTATUS status;
	if (read != 0)
		*read = 0;
	if (overlapped != 0)
	{
		begin_overlapped(overlapped, &offset);
		status = NtReadFile(file, overlapped->event, 0, completion_context(overlapped),
			(PIO_STATUS_BLOCK)overlapped, buffer, size, &offset);
		if (NT_SUCCESS(status) && status != STATUS_PENDING)
		{
			if (read != 0)
				*read = overlapped->internal_high;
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
		status = finished_status(file, status, &io);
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

// Writes `size` bytes to a file, with `overlapped` at the position that it names. Returns FALSE on failure, and with
// ERROR_IO_PENDING if an overlapped write is still running. A warning of the kernel counts as a success for an overlapped write
// and as a failure for an ordinary one. `written` gets the number of bytes and may be 0 only with `overlapped`.
// @retail 0x2d232e
BOOL WINAPI WriteFile(HANDLE file, const void *buffer, DWORD size, DWORD *written, s_overlapped *overlapped)
{
	LARGE_INTEGER offset;
	IO_STATUS_BLOCK io;
	NTSTATUS status;
	if (written != 0)
		*written = 0;
	if (overlapped != 0)
	{
		begin_overlapped(overlapped, &offset);
		status = NtWriteFile(file, overlapped->event, 0, completion_context(overlapped),
			(PIO_STATUS_BLOCK)overlapped, (void *)buffer, size, &offset);
		if (!NT_ERROR(status) && status != STATUS_PENDING)
		{
			if (written != 0)
				*written = overlapped->internal_high;
			return TRUE;
		}
		XapiSetLastNTError(status);
		return FALSE;
	}
	else
	{
		status = NtWriteFile(file, 0, 0, 0, &io, (void *)buffer, size, 0);
		status = finished_status(file, status, &io);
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

// Ends a file at its current position and frees the disk space after it. Returns FALSE on failure.
// @retail 0x2d2404
BOOL WINAPI SetEndOfFile(HANDLE file)
{
	IO_STATUS_BLOCK io;
	FILE_POSITION_INFORMATION position;
	FILE_END_OF_FILE_INFORMATION end;
	FILE_ALLOCATION_INFORMATION allocation;
	NTSTATUS status = NtQueryInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
	if (!win32_result(status))
		return FALSE;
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

// Moves the position of a file by `distance` bytes and returns the lower 32 bits of the new one. `method` says where the distance
// starts: FILE_BEGIN, FILE_CURRENT or FILE_END; any other number counts as FILE_CURRENT. `distance_high` has the upper 32 bits of
// the distance and gets those of the position. If it is 0, positions from 4 GB on are refused. Returns INVALID_SET_FILE_POINTER
// (-1) on failure. The lower half of a good position can have this value too: then the last error is 0.
// @retail 0x2d2488
DWORD WINAPI SetFilePointer(HANDLE file, LONG distance, LONG *distance_high, DWORD method)
{
	IO_STATUS_BLOCK io;
	FILE_POSITION_INFORMATION position;
	FILE_NETWORK_OPEN_INFORMATION information;
	LARGE_INTEGER distance_64;
	NTSTATUS status;

	// the distance with 64 bits
	if (distance_high != 0)
	{
		distance_64.HighPart = *distance_high;
		distance_64.LowPart = distance;
	}
	else
		distance_64.QuadPart = distance;

	// the new position
	switch (method)
	{
	case FILE_BEGIN:
		position.CurrentByteOffset = distance_64;
		break;
	case FILE_CURRENT:
		goto current;                        // the jump is there only for the compiler
	default:
current:
		status = NtQueryInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
		if (!win32_result(status))
			return INVALID_SET_FILE_POINTER;
		position.CurrentByteOffset.QuadPart += distance_64.QuadPart;
		break;
	case FILE_END:
		status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
		if (!win32_result(status))
			return INVALID_SET_FILE_POINTER;
		position.CurrentByteOffset.QuadPart = information.EndOfFile.QuadPart + distance_64.QuadPart;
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

// Moves the position of a file by `distance`, as SetFilePointer does, but with 64 bits. `new_position` gets the new one and may
// be 0. Returns FALSE on failure.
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
		goto current;                        // the jump is there only for the compiler
	default:
current:
		status = NtQueryInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
		if (!win32_result(status))
			return FALSE;
		position.CurrentByteOffset.QuadPart += distance.QuadPart;
		break;
	case FILE_END:
		status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
		if (!win32_result(status))
			return FALSE;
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

// Reads the times of a file, in units of 100 ns since 1601. A time that is not wanted may be 0. Returns FALSE on failure.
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

// Writes to the disk what is still in memory for a file. Returns FALSE on failure.
// @retail 0x2d26b0
BOOL WINAPI FlushFileBuffers(HANDLE file)
{
	IO_STATUS_BLOCK io;
	NTSTATUS status = NtFlushBuffersFile(file, &io);
	return win32_result(status);
}

// Reads the size of a file in bytes. Returns FALSE on failure.
// @retail 0x2d26d7
BOOL WINAPI GetFileSizeEx(HANDLE file, LARGE_INTEGER *size)
{
	IO_STATUS_BLOCK io;
	FILE_NETWORK_OPEN_INFORMATION information;
	NTSTATUS status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
	if (!win32_result(status))
		return FALSE;
	*size = information.EndOfFile;
	return TRUE;
}

// Returns the lower 32 bits of a file's size in bytes; `size_high` gets the upper ones and may be 0. Returns INVALID_FILE_SIZE
// (-1) on failure. The lower half of a good size can have this value too: then the last error is 0.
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

// Returns TRUE if an overlapped operation has succeeded, and FALSE with its error if it has failed. In both cases `transferred`
// gets the number of bytes. If the operation is still running, waits for its end if `wait` is set, else returns FALSE with
// ERROR_IO_INCOMPLETE. Returns FALSE also if the wait fails.
// @retail 0x2d1dab
BOOL WINAPI GetOverlappedResult(HANDLE file, s_overlapped *overlapped, DWORD *transferred, BOOL wait)
{
	if (overlapped->internal == STATUS_PENDING)
	{
		DWORD result;
		if (wait)
			result = WaitForSingleObject(overlapped->event != 0 ? overlapped->event : file, INFINITE);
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
	*transferred = overlapped->internal_high;
	if (NT_SUCCESS(overlapped->internal))
		return TRUE;
	XapiSetLastNTError(overlapped->internal);
	return FALSE;
}
