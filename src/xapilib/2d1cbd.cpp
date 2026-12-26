// Base library: running the initializer tables, last error, kernel patches at start-up, handles, threads, file access,
// and the signed metadata file of installed content.
// @flags /O1 /Oi
#include "xapi_lib.h"

typedef void (__cdecl *initializer)(void);

extern "C"
{
	extern initializer data_461fa8;          // optional floating point start-up
	extern initializer data_461180[], data_46118c[];   // tables: first and end
	extern initializer data_461814[], data_46182c[];
	extern initializer data_461190[], data_461810[];
	extern qword data_55f140;                // the code selector before its limit was lowered
	extern DWORD data_55f138;                // size of a thread's local storage
	extern exception_filter data_55f134;
	extern RTL_CRITICAL_SECTION data_461900; // guards the list of thread notifications
	extern LIST_ENTRY data_46191c;
	extern OBJECT_STRING data_461924;        // "\\??\\W:"
	extern const s_tls_directory data_411a30;
	extern const char data_411aac[];         // "\\ContentMeta.xbx"

	void WINAPI _cinit(void);
	void WINAPI _rtinit(void);
	void *WINAPI function_012280(SIZE_T size, DWORD attributes);
	void WINAPI function_0122c0(void *memory, DWORD attributes);
}

__declspec(thread) DWORD thread_index_first;
__declspec(thread) DWORD thread_last_error;

__forceinline void run_initializers(initializer *entry, initializer *end)
{
	while (entry < end)
	{
		if (*entry != 0 && *entry != (initializer)-1)
			(*entry)();
		entry++;
	}
}

void WINAPI _cinit(void)
{
	if (data_461fa8 != 0)
		data_461fa8();
	run_initializers(data_461814, data_46182c);
	run_initializers(data_461190, data_461810);
}

void WINAPI _rtinit(void)
{
	run_initializers(data_461180, data_46118c);
}

DWORD WINAPI GetLastError(void)
{
	if (current_irql() < 2)
		current_thread();
	return thread_last_error;
}

void WINAPI SetLastError(DWORD error)
{
	if (current_irql() < 2)
		current_thread();
	thread_last_error = error;
}

DWORD WINAPI XapiSetLastNTError(NTSTATUS status)
{
	DWORD error = RtlNtStatusToDosError(status);
	SetLastError(error);
	return error;
}

BOOL WINAPI GetOverlappedResult(HANDLE file, OVERLAPPED *overlapped, DWORD *transferred, BOOL wait)
{
	if (overlapped->Internal == 0x103)
	{
		DWORD result;
		if (wait)
			result = WaitForSingleObject(overlapped->hEvent != 0 ? overlapped->hEvent : file, 0xffffffff);
		else
			result = 258;
		if (result == 258)
		{
			SetLastError(996);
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

// ---- the kernel image, mapped at 0x80010000

struct s_selector
{
	WORD limit_low;
	WORD base_low;
	DWORD base_middle : 8;
	DWORD type : 5;
	DWORD privilege : 2;
	DWORD present : 1;
	DWORD limit_high : 4;
	DWORD system : 1;
	DWORD reserved : 1;
	DWORD wide : 1;
	DWORD pages : 1;
	DWORD base_high : 8;
};

struct s_image_section { DWORD name[2]; DWORD size, address; BYTE unknown_10[0x18]; };
struct s_image_header { DWORD magic; WORD machine, section_count; BYTE unknown_08[0xc]; WORD optional_size, flags; BYTE optional[1]; };

#define KERNEL_IMAGE 0x80010000

extern "C" qword WINAPI XapiChangeCodeSelectorLimit(s_selector selector);

void WINAPI XapiRestrictCodeSelectorLimit(void)
{
	s_image_header *header = (s_image_header *)(KERNEL_IMAGE + *(DWORD *)(KERNEL_IMAGE + 0x3c));
	s_image_section *section = (s_image_section *)((BYTE *)header + 0x18 + header->optional_size) + (header->section_count - 1);
	if (section->name[0] == 0x54494e49)      // the discarded initialization code is the last section
	{
		s_selector selector;
		DWORD limit = (KERNEL_IMAGE + section->address) >> 12;
		selector.limit_low = (WORD)limit;
		selector.base_low = 0;
		selector.base_middle = 0;
		selector.type = 0x1b;
		selector.privilege = 0;
		selector.present = 1;
		selector.limit_high = limit >> 16 & 0xf;
		selector.system = 0;
		selector.reserved = 0;
		selector.wide = 1;
		selector.pages = 1;
		selector.base_high = 0;
		data_55f140 = XapiChangeCodeSelectorLimit(selector);
	}
}

void WINAPI XapiApplyKernelPatches(void)
{
	BOOLEAN retail = (XboxHardwareInfo.Flags & XBOX_HW_FLAG_DEVKIT_KERNEL) == 0;
	DWORD address;
	switch (XboxKrnlVersion.Build)
	{
	case 4817:
	case 4818:
		address = retail ? 0x800299a0 : 0x8003838f;
		break;
	case 4039:
		address = retail ? 0x8002ab98 : 0x800398cd;
		break;
	case 4034:
		address = retail ? 0x8002ab88 : 0;
		break;
	case 3944:
		address = retail ? 0x8002abba : 0x80039749;
		break;
	default:
		address = 0;
		break;
	}
	DWORD *code = (DWORD *)address;
	if (code != 0 && *code == 0x20c5048d)
	{
		ULONG protect = MmQueryAddressProtect(code);
		MmSetAddressProtect(code, 4, 4);
		__asm cli
		*code = 0x28c5048d;
		__asm sti
		MmSetAddressProtect(code, 4, protect);
	}
	if (current_processor()->monitor == 0)
		XapiRestrictCodeSelectorLimit();
}

BOOL WINAPI CloseHandle(HANDLE object)
{
	NTSTATUS status = NtClose(object);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

BOOL WINAPI DuplicateHandle(HANDLE, HANDLE source, HANDLE, HANDLE *target, DWORD access, BOOL inherit, DWORD options)
{
	NTSTATUS status = NtDuplicateObject(source, target, options);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

void WINAPI XapiCallThreadNotifyRoutines(BOOL create)
{
	RtlEnterCriticalSection(&data_461900);
	LIST_ENTRY *entry = data_46191c.Flink;
	while (entry != &data_46191c)
	{
		s_thread_notify *notify = (s_thread_notify *)entry;
		entry = entry->Flink;
		notify->routine(create);
	}
	RtlLeaveCriticalSection(&data_461900);
}

BOOL WINAPI SetThreadPriority(HANDLE thread, int priority)
{
	PKTHREAD object;
	NTSTATUS status = ObReferenceObjectByHandle(thread, &PsThreadObjectType, (PVOID *)&object);
	if (NT_SUCCESS(status))
	{
		if (priority == 15)
			priority = 16;
		else if (priority == -15)
			priority = -16;
		KeSetBasePriorityThread(object, priority);
		ObfDereferenceObject(object);
		return TRUE;
	}
	XapiSetLastNTError(status);
	return FALSE;
}

DWORD WINAPI SuspendThread(HANDLE thread)
{
	DWORD count;
	NTSTATUS status = NtResumeThread(thread, &count);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return 0xffffffff;
	}
	return count;
}

void WINAPI RaiseException(DWORD code, DWORD flags, DWORD count, const ULONG_PTR *arguments)
{
	EXCEPTION_RECORD record;
	record.ExceptionCode = code;
	record.ExceptionFlags = flags & 1;
	record.ExceptionRecord = 0;
	record.ExceptionAddress = (PVOID)RaiseException;
	if (arguments != 0)
	{
		DWORD n = count;
		if (n > 15)
			n = 15;
		record.NumberParameters = n;
		ULONG_PTR *information = record.ExceptionInformation;
		while (n--)
			*information++ = *arguments++;
	}
	else
		record.NumberParameters = 0;
	RtlRaiseException(&record);
}

BOOL WINAPI SwitchToThread(void)
{
	return NtYieldExecution() != 0x40000024;
}

exception_filter WINAPI SetUnhandledExceptionFilter(exception_filter filter)
{
	exception_filter previous = data_55f134;
	data_55f134 = filter;
	return previous;
}

void WINAPI XRegisterThreadNotifyRoutine(s_thread_notify *notify, BOOL add)
{
	RtlEnterCriticalSection(&data_461900);
	if (add)
		InsertTailList(&data_46191c, &notify->entry)
	else
		RemoveEntryList(&notify->entry)
	RtlLeaveCriticalSection(&data_461900);
}

LONG WINAPI UnhandledExceptionFilter(void *pointers)
{
	s_debug_monitor *monitor = current_processor()->monitor;
	BOOL handled = monitor != 0 ? monitor->notify(12, 0) : FALSE;
	if (!handled && data_55f134 != 0)
	{
		if (data_55f134(pointers) == -1)
			return -1;
	}
	return 0;
}

extern "C" void *__cdecl _exception_info(void);

void WINAPI XapiThreadStartup(thread_start start, void *parameter)
{
	DWORD result;
	__try
	{
		PKTHREAD thread = &current_thread()->Tcb;
		BYTE *storage = (BYTE *)thread->TlsData + 4;
		((void **)storage)[-1] = storage;
		DWORD size = data_411a30.data_end - data_411a30.data_start;
		memcpy(storage, data_411a30.data_start, size);
		if (data_411a30.zero_size != 0)
			memset(storage + size, 0, data_411a30.zero_size);
		XapiCallThreadNotifyRoutines(TRUE);
		result = start(parameter);
		XapiCallThreadNotifyRoutines(FALSE);
	}
	__except (UnhandledExceptionFilter(_exception_info()))
	{
	}
	PsTerminateSystemThread(result);
}

HANDLE WINAPI CreateThread(void *security, DWORD stack_size, thread_start start, void *parameter, DWORD flags, DWORD *id)
{
	HANDLE thread;
	if (stack_size == 0)
		stack_size = EXECUTABLE->stack_size;
	NTSTATUS status = PsCreateSystemThreadEx(&thread, 0, stack_size, data_55f138, (PHANDLE)id, (PKSTART_ROUTINE)start, parameter,
		(BOOLEAN)((flags & 4) != 0), FALSE, (PKSYSTEM_ROUTINE)XapiThreadStartup);
	if (!NT_SUCCESS(status) && current_irql() < 2 && current_thread()->Tcb.TlsData != 0)
	{
		XapiSetLastNTError(status);
		return 0;
	}
	return thread;
}

DWORD WINAPI GetCurrentThreadId(void)
{
	return (DWORD)current_thread()->UniqueThread;
}

// ---- files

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
		overlapped->Internal = 0x103;
		status = NtReadFile(file, overlapped->hEvent, 0, (ULONG_PTR)overlapped->hEvent & 1 ? 0 : overlapped,
			(PIO_STATUS_BLOCK)overlapped, buffer, size, &offset);
		if (NT_SUCCESS(status) && status != 0x103)
		{
			if (read != 0)
				*read = overlapped->InternalHigh;
			return TRUE;
		}
		if (status == 0xc0000011)
		{
			if (read != 0)
				*read = 0;
			XapiSetLastNTError(0xc0000011);
			return FALSE;
		}
		XapiSetLastNTError(status);
		return FALSE;
	}
	else
	{
		status = NtReadFile(file, 0, 0, 0, &io, buffer, size, 0);
		if (status == 0x103)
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
		if (status == 0xc0000011)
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
		overlapped->Internal = 0x103;
		status = NtWriteFile(file, overlapped->hEvent, 0, (ULONG_PTR)overlapped->hEvent & 1 ? 0 : overlapped,
			(PIO_STATUS_BLOCK)overlapped, (void *)buffer, size, &offset);
		if (!NT_ERROR(status) && status != 0x103)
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
		if (status == 0x103)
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
	case 0:
		position.CurrentByteOffset = large;
		break;
	case 1:
		goto current;
	default:
current:
		status = NtQueryInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			return 0xffffffff;
		}
		position.CurrentByteOffset.QuadPart += large.QuadPart;
		break;
	case 2:
		status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			return 0xffffffff;
		}
		position.CurrentByteOffset.QuadPart = information.EndOfFile.QuadPart + large.QuadPart;
		break;
	}
	if (position.CurrentByteOffset.QuadPart < 0)
	{
		SetLastError(131);
		return 0xffffffff;
	}
	if (distance_high == 0 && (position.CurrentByteOffset.HighPart & 0x7fffffff))
	{
		SetLastError(87);
		return 0xffffffff;
	}
	status = NtSetInformationFile(file, &io, &position, sizeof(position), FilePositionInformation);
	if (NT_SUCCESS(status))
	{
		if (distance_high != 0)
			*distance_high = position.CurrentByteOffset.HighPart;
		if (position.CurrentByteOffset.LowPart == 0xffffffff)
			SetLastError(0);
		return position.CurrentByteOffset.LowPart;
	}
	else
	{
		XapiSetLastNTError(status);
		if (distance_high != 0)
			*distance_high = -1;
		return 0xffffffff;
	}
}

BOOL WINAPI SetFilePointerEx(HANDLE file, LARGE_INTEGER distance, LARGE_INTEGER *new_position, DWORD method)
{
	IO_STATUS_BLOCK io;
	FILE_POSITION_INFORMATION position;
	FILE_NETWORK_OPEN_INFORMATION information;
	NTSTATUS status;

	switch (method)
	{
	case 0:
		position.CurrentByteOffset = distance;
		break;
	case 1:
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
	case 2:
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
		SetLastError(131);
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

BOOL WINAPI FlushFileBuffers(HANDLE file)
{
	IO_STATUS_BLOCK io;
	NTSTATUS status = NtFlushBuffersFile(file, &io);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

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

DWORD WINAPI GetFileSize(HANDLE file, DWORD *size_high)
{
	LARGE_INTEGER size;
	if (GetFileSizeEx(file, &size))
	{
		if (size_high != 0)
			*size_high = size.HighPart;
		if (size.LowPart == 0xffffffff)
			SetLastError(0);
	}
	else
		size.LowPart = 0xffffffff;
	return size.LowPart;
}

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
	case 5:
		create = 4;
		if (access & 0x40000000)
			break;
	default:
		XapiSetLastNTError(0xc000000d);
		return INVALID_HANDLE_VALUE;
	case 4:
		create = 3;
		break;
	case 3:
		create = 1;
		break;
	case 2:
		create = 5;
		break;
	case 1:
		create = 2;
		break;
	}
	RtlInitAnsiString(&name, path);
	if (name.Length > 1 && path[name.Length - 1] == '\\')
		directory = TRUE;
	else
		directory = FALSE;
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	options = (flags & 0x80000000 ? 2 : 0) | (flags & 0x20000000 ? 8 : 0) | (flags & 0x8000000 ? 4 : 0)
		| (flags & 0x10000000 ? 0x800 : 0) | (flags & 0x2000000 ? 0x4000 : 0) | (flags & 0x40000000 ? 0 : 0x20);
	if (flags & 0x4000000)
	{
		options |= 0x1000;
		access |= 0x10000;
	}
	if (!(flags & 0x2000000))
		options |= 0x40;
	status = NtCreateFile(&file, access | 0x100080, &attributes, &io, 0, flags & 0x7fa7, share, create, options);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		if (status == 0xc0000035)
			SetLastError(80);
		else if (status == 0xc00000ba)
		{
			if (directory)
				SetLastError(3);
			else
				SetLastError(5);
		}
		return INVALID_HANDLE_VALUE;
	}
	if ((disposition == 2 && io.Information == 3) || (disposition == 4 && io.Information == 1))
		SetLastError(183);
	else
		SetLastError(0);
	return file;
}

// ---- content metadata

void WINAPI XapiComputeContentMetadataFileName(const char *directory, char *path)
{
	DWORD length = strlen(directory);
	strcpy(path, directory);
	strcpy(path + length, data_411aac);
}

void WINAPI XComputeContentSignatureKey(DWORD title_id, BYTE *key)
{
	function_2d6f96(XboxHDKey, sizeof(XboxHDKey), &title_id, sizeof(title_id), 0, 0, key);
}

BOOL WINAPI XapiComputeContentHeaderSignature(HANDLE file, DWORD title_id, s_content_header *header, BYTE *digest)
{
	BYTE buffer[512];
	sha_context context;
	BYTE key[20];
	IO_STATUS_BLOCK io;
	NTSTATUS status;

	XComputeContentSignatureKey(title_id != 0 ? title_id : header->title_id, key);
	DWORD size = sizeof(*header);
	if (header->header_size < size)
		size = header->header_size;
	XShaHmacInitialize(key, sizeof(key), context);
	function_2d64bb(context, &header->magic, size - sizeof(header->signature));
	if (file != 0 && header->header_size > sizeof(*header))
	{
		DWORD left = header->header_size - sizeof(*header);
		while (left != 0)
		{
			DWORD part = sizeof(buffer);
			if (left < part)
				part = left;
			status = NtReadFile(file, 0, 0, 0, &io, buffer, part, 0);
			if (!NT_SUCCESS(status))
			{
				XapiSetLastNTError(status);
				return FALSE;
			}
			if (io.Information != part)
			{
				XapiSetLastNTError(0xc0000011);
				return FALSE;
			}
			function_2d64bb(context, buffer, part);
			left -= part;
		}
	}
	XShaHmacComputeFinal(context, key, sizeof(key), digest);
	return TRUE;
}

#define FIRST_READ 0x1c

BOOL WINAPI XapiLoadContentMetadataHeader(HANDLE file, DWORD title_id, BOOL verify, s_content_header *header)
{
	BYTE digest[20];
	LARGE_INTEGER offset;
	IO_STATUS_BLOCK io;
	NTSTATUS status;
	DWORD size;

	offset.QuadPart = 0;
	status = NtReadFile(file, 0, 0, 0, &io, header, FIRST_READ, &offset);
	if (!NT_SUCCESS(status)) goto failed;
	if (io.Information != FIRST_READ) goto bad;
	size = header->header_size;
	if (size > sizeof(*header))
		size = sizeof(*header);
	status = NtReadFile(file, 0, 0, 0, &io, (BYTE *)header + FIRST_READ, size - FIRST_READ, 0);
	if (!NT_SUCCESS(status)) goto failed;
	if (io.Information != size - FIRST_READ) { bad: status = 0xc0000010; failed: XapiSetLastNTError(status); return FALSE; }
	if (header->magic != 0x46534358)
	{
		SetLastError(13);
		return FALSE;
	}
	if (size < sizeof(*header))
		memset((BYTE *)header + size, 0, sizeof(*header) - size);
	if (verify)
	{
		if (!XapiComputeContentHeaderSignature(file, title_id, header, digest))
			return FALSE;
		if (memcmp(digest, header->signature, sizeof(digest)) != 0)
		{
			SetLastError(5);
			return FALSE;
		}
		return TRUE;
	}
	else
		return TRUE;
}

struct s_content_options                     // 0x70 bytes
{
	WORD size;
	WORD version;
	BYTE unknown_04[0x6c];
};

struct s_loaded_content                      // the block that holds the signatures of a piece of content
{
	DWORD magic;                             // 0x0
	BYTE *field_4;
	BYTE *field_8;
	DWORD *files;                            // 0xc
	s_content_options *options;              // 0x10
	BYTE digest[20];                         // 0x14
	s_content_options options_data;          // 0x28
	BYTE files_data[1];                      // 0x98
};

extern "C" BOOL WINAPI XapiVerifyAndLoadOptionalSectionData(HANDLE file, s_content_header *header, s_loaded_content *content)
{
	s_content_options *options = content->options;
	OVERLAPPED overlapped;
	sha_context context;
	DWORD read;

	if (header->flags & 0x80000000)
	{
		if (header->options.offset == 0 || header->options.size != sizeof(*options))
			goto failed;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.Offset = header->options.offset;
		if (!ReadFile(file, options, sizeof(*options), &read, &overlapped))
			goto failed;
		if (read != sizeof(*options) || options->size != sizeof(*options) || options->version != 1)
			goto failed;
		function_2d6f90(context);
		function_2d6f8a(context, &header->title_id, header->header_size - 0x24);
		function_2d6f8a(context, options, 12);
		function_2d6f84(context, content->digest);
	}
	return TRUE;
failed:
	content->options = 0;
	SetLastError(13);
	return FALSE;
}

extern "C" DWORD WINAPI XapipGetAlternateTitleID(void)
{
	char target[260];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING link;
	ULONG length;
	HANDLE handle;
	NTSTATUS status;
	DWORD title_id;
	DWORD i;

	InitializeObjectAttributes(&attributes, &data_461924, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenSymbolicLinkObject(&handle, &attributes);
	if (!NT_SUCCESS(status))
		return 0;
	link.Buffer = target;
	link.MaximumLength = sizeof(target);
	status = NtQuerySymbolicLinkObject(handle, &link, &length);
	NtClose(handle);
	if (NT_SUCCESS(status) && length >= 9 && target[length - 9] == '\\')
	{
		title_id = 0;
		for (i = length - 8; i < length; i++)
		{
			char c = target[i];
			if (c >= '0' && c <= '9')
				title_id = title_id * 16 + (c - '0');
			else if (c >= 'A' && c <= 'F')
				title_id = title_id * 16 + (c - 'A' + 10);
			else if (c >= 'a' && c <= 'f')
				title_id = title_id * 16 + (c - 'a' + 10);
			else
				return 0;
		}
		return title_id;
	}
	return 0;
}

extern "C" BOOL WINAPI XGetContentInstallLocationFromIDs(DWORD title_id, ULARGE_INTEGER offering, char *path)
{
	char drive;
	if (title_id == 0 || EXECUTABLE->certificate->title_id == title_id)
		drive = 'T';
	else if (XapipGetAlternateTitleID() == title_id)
		drive = 'W';
	else
	{
		SetLastError(5);
		return FALSE;
	}
	sprintf(path, "T:\\$C\\%08X%08X", offering.HighPart, offering.LowPart);
	path[0] = drive;
	return TRUE;
}

extern "C" BOOL WINAPI XInstallContentSignaturesWithFileName(DWORD title_id, const char *source_path, const char *target_path, DWORD flags)
{
	s_content_header header;
	IO_STATUS_BLOCK io;
	LARGE_INTEGER offset;
	BOOL result = FALSE;
	DWORD count;
	DWORD left;
	HANDLE source = INVALID_HANDLE_VALUE;
	HANDLE target = INVALID_HANDLE_VALUE;
	void *buffer = 0;

	if (source_path != 0)
	{
		source = CreateFileA(source_path, 0x80000000, 1, 0, 3, 0, 0);
		if (source == INVALID_HANDLE_VALUE)
			return result;
		left = GetFileSize(source, 0);
		if (left == 0xffffffff)
			goto done;
		target = CreateFileA(target_path, 0xc0000000, 0, 0, 2, 0, 0);
		if (target == INVALID_HANDLE_VALUE)
			goto done;
		buffer = MmAllocateSystemMemory(0x4000, 4);
		if (buffer == 0)
		{
			SetLastError(8);
			goto done;
		}
		while (left != 0)
		{
			DWORD part = 0x4000;
			if (left < part)
				part = left;
			if (!ReadFile(source, buffer, part, &count, 0) || count != part)
				goto done;
			if (!WriteFile(target, buffer, part, &count, 0))
				goto done;
			left -= part;
		}
		CloseHandle(source);
		source = INVALID_HANDLE_VALUE;
		MmFreeSystemMemory(buffer, 0x4000);
		buffer = 0;
	}
	else
	{
		target = CreateFileA(target_path, 0xc0000000, 0, 0, 3, 0, 0);
		if (target == INVALID_HANDLE_VALUE)
			return result;
	}
	if (!XapiLoadContentMetadataHeader(target, 0, ~flags & 1, &header))
		goto remove;
	header.title_id = title_id != 0 ? title_id : EXECUTABLE->certificate->title_id;
	if (flags & 2)
		header.flags |= 1;
	else
		header.flags &= ~1;
	if (!XapiComputeContentHeaderSignature(target, 0, &header, header.signature))
		return FALSE;
	{
		offset.QuadPart = 0;
		NTSTATUS status = NtWriteFile(target, 0, 0, 0, &io, &header, header.header_size > sizeof(header) ? sizeof(header) : header.header_size, &offset);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			goto remove;
		}
	}
	NtClose(target);
	target = INVALID_HANDLE_VALUE;
	result = TRUE;
done:
	if (source != INVALID_HANDLE_VALUE)
		CloseHandle(source);
	if (buffer != 0)
		MmFreeSystemMemory(buffer, 0x4000);
remove:
	if (target != INVALID_HANDLE_VALUE)
	{
		if (source_path != 0)
		{
			BOOLEAN remove = TRUE;
			NtSetInformationFile(target, &io, &remove, sizeof(remove), FileDispositionInformation);
		}
		CloseHandle(target);
	}
	return result;
}

extern "C" BOOL WINAPI XInstallContentSignaturesEx(DWORD title_id, const char *source_path, const char *directory, DWORD flags)
{
	char path[260];
	XapiComputeContentMetadataFileName(directory, path);
	return XInstallContentSignaturesWithFileName(title_id, source_path, path, flags);
}

extern "C" BOOL WINAPI XRemoveContent(const char *directory)
{
	char path[260];
	XapiComputeContentMetadataFileName(directory, path);
	DeleteFileA(path);
	NTSTATUS status = XapiNukeDirectory(directory, ObDosDevicesDirectory());
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

#define CONTENT_MEMORY 0x24830000

extern "C" s_loaded_content *WINAPI XLoadContentSignaturesWithFileName(DWORD title_id, const char *path)
{
	sha_context context;
	s_content_header header;
	BYTE digest[20];
	OVERLAPPED overlapped;
	DWORD read;
	s_loaded_content *content = 0;

	HANDLE file = CreateFileA(path, 0x80000000, 1, 0, 3, 0, 0);
	if (file == INVALID_HANDLE_VALUE)
		return 0;
	if (!XapiLoadContentMetadataHeader(file, title_id != 0 ? title_id : EXECUTABLE->certificate->title_id, TRUE, &header))
		goto failed;
	if (!(header.flags & 1) || header.files.size == 0)
	{
		SetLastError(2);
		goto failed;
	}
	content = (s_loaded_content *)function_012280(header.files.size + 0x98, CONTENT_MEMORY);
	if (content == 0)
	{
		SetLastError(8);
		goto failed;
	}
	content->options = &content->options_data;
	memset(content->options, 0, sizeof(DWORD));
	memset(content->digest, 0, sizeof(DWORD));
	content->files = (DWORD *)((BYTE *)content->options + sizeof(s_content_options));
	if (!XapiVerifyAndLoadOptionalSectionData(file, &header, content))
		goto failed;
	memset(&overlapped, 0, sizeof(overlapped));
	overlapped.Offset = header.files.offset;
	if (!ReadFile(file, content->files, header.files.size, &read, &overlapped) || header.files.size != read)
		goto failed;
	content->field_4 = (BYTE *)content->files + content->files[2];
	content->field_8 = (BYTE *)content->files + content->files[2];
	CloseHandle(file);
	function_2d6f90(context);
	function_2d6f8a(context, content->files, header.files.size);
	function_2d6f84(context, digest);
	if (memcmp(digest, header.files.digest, sizeof(digest)) == 0)
	{
		content->magic = 0x66736378;
		return content;
	}
	goto release;
failed:
	CloseHandle(file);
release:
	if (content != 0)
		function_0122c0(content, CONTENT_MEMORY);
	return 0;
}
