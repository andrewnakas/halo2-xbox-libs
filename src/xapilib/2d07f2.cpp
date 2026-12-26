// Base library: starting another title through the launch data page, finding and applying title updates, process start-up
// (drive letters, heap, reboot into the dashboard), the default allocators, and small heap wrappers.
// @flags /O1 /Oi
#include "xapi_lib.h"

typedef DWORD (WINAPI *launch_hook)(const char *path, void *data, DWORD flags, DWORD type);

extern "C"
{
	extern launch_hook data_461848[];        // first and last mark of the table of launch hooks
	extern launch_hook data_461850[];
	extern DWORD data_461860[4];             // page protection by the top bits of the attributes
	extern char data_461870[];               // "\\Device\\Harddisk0\\Partition2\\"
	extern char data_461890[];               // "\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s"
	extern OBJECT_STRING data_4618c0;        // "\\??\\Y:"
	extern OBJECT_STRING data_4618c8;        // "\\??\\D:"
	extern OBJECT_STRING data_4618d0;        // "\\Device\\CdRom0"
	extern OBJECT_STRING data_4618d8;        // "\\Device\\Harddisk0\\partition1\\"
	extern OBJECT_STRING data_4618e0;        // "\\??\\T:"
	extern OBJECT_STRING data_4618e8;        // "\\Device\\Harddisk0\\partition1\\TDATA"
	extern OBJECT_STRING data_4618f0;        // "\\??\\U:"
	extern OBJECT_STRING data_4618f8;        // "\\Device\\Harddisk0\\partition1\\UDATA"
	extern HAL_SHUTDOWN_REGISTRATION data_461d88;
	extern HANDLE data_55f148;               // the process heap
	extern DWORD data_55f138;                // size of a thread's local storage
	extern const s_tls_directory data_411a30;

	void WINAPI _cinit(void);
	void WINAPI _rtinit(void);
	void __cdecl function_012190(int, char **, char **);
	void WINAPI function_2d15ea(void *memory);
	DWORD WINAPI mainXapiStartup(void *);
	void __cdecl mainCRTStartup(void);
}

__declspec(thread) DWORD thread_index_first;
__declspec(thread) DWORD thread_last_error;

__forceinline void tell_monitor_reboot()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(2, 0);
}

int WINAPI XLaunchNewImageA(const char *path, void *data)
{
	for (launch_hook *hook = data_461848; hook < data_461850; hook++)
		if (*hook != 0)
			return (*hook)(path, data, 1, 0);
	return XapipLaunchNewImageInternal(path, data, 0, 0);
}

NTSTATUS WINAPI XWriteTitleInfoNoReboot(const char *path, const char *d_drive, BOOL with_d_drive, DWORD type, DWORD title_id, void *data)
{
	if (*(PLAUNCH_DATA_PAGE volatile *)LaunchDataPage == 0)
		*LaunchDataPage = (PLAUNCH_DATA_PAGE)MmAllocateContiguousMemory(0x1000);
	if (*LaunchDataPage == 0)
		return 0xc0000017;
	MmPersistContiguousMemory(*LaunchDataPage, 0x1000, TRUE);
	if (d_drive == 0)
		d_drive = "\\Device\\Cdrom0";
	char *launch_path = (*LaunchDataPage)->Header.szLaunchPath;
	memset(*LaunchDataPage, 0, 0x1000);
	(*LaunchDataPage)->Header.dwLaunchDataType = type;
	(*LaunchDataPage)->Header.dwTitleId = title_id;
	if (type != -1)
		memcpy((*LaunchDataPage)->LaunchData, data, sizeof((*LaunchDataPage)->LaunchData));
	DWORD length = 0;
	if (path != 0)
	{
		if (d_drive != 0 && with_d_drive)
		{
			lstrcpynA(launch_path, d_drive, 519);
			length = strlen(launch_path);
			launch_path[length] = ';';
			length++;
		}
		lstrcpynA(launch_path + length, path, 520 - length);
	}
	return 0;
}

DWORD WINAPI XGetLaunchInfo(DWORD *type, void *data)
{
	if (*LaunchDataPage != 0)
	{
		if ((*LaunchDataPage)->Header.dwLaunchDataType == 2 || (*LaunchDataPage)->Header.dwLaunchDataType == 3
			|| (*LaunchDataPage)->Header.dwTitleId == EXECUTABLE->certificate->title_id)
		{
			*type = (*LaunchDataPage)->Header.dwLaunchDataType;
			memcpy(data, (*LaunchDataPage)->LaunchData, sizeof((*LaunchDataPage)->LaunchData));
			PLAUNCH_DATA_PAGE page = *LaunchDataPage;
			*LaunchDataPage = 0;
			MmFreeContiguousMemory(page);
			return 0;
		}
	}
	return 1168;
}

DWORD WINAPI XWriteTitleInfoAndRebootA(const char *path, const char *d_drive, DWORD type, DWORD title_id, void *data)
{
	NTSTATUS status = XWriteTitleInfoNoReboot(path, d_drive, TRUE, type, title_id, data);
	if (NT_SUCCESS(status))
	{
		tell_monitor_reboot();
		HalReturnToFirmware(HalQuickRebootRoutine);
	}
	return RtlNtStatusToDosError(status);
}

void *WINAPI XMemAllocDefault(SIZE_T size, DWORD attributes)
{
	void *memory;
	if (attributes & 0x80000000)
	{
		if ((attributes & 0xf000000) == 0)
			attributes = attributes & 0xfcffffff | 0xc000000;
		DWORD alignment = attributes >> 24 & 0xf;
		if (alignment == 1)
			memory = XPhysicalAllocEx(size, 0, 0xffffff, 0x1000, data_461860[attributes >> 28 & 3]);
		else
			memory = XPhysicalAlloc(size, (ULONG_PTR)-1, 1 << alignment, data_461860[attributes >> 28 & 3]);
		if (memory != 0 && (attributes & 0x40000000))
			memset(memory, 0, size);
	}
	else
		memory = LocalAlloc(attributes >> 24 & 0x40, size);
	return memory;
}

void WINAPI XMemFreeDefault(void *memory, DWORD attributes)
{
	if (attributes & 0x80000000)
		function_2d15ea(memory);
	else
		LocalFree(memory);
}

DWORD WINAPI mainXapiStartup(void *)
{
	XapiApplyKernelPatches();
	XapiInitProcess();
	s_debug_monitor *monitor = current_processor()->monitor;
	s_debug_monitor::s_monitor_startup *startup = monitor != 0 ? monitor->startup : 0;
	if (startup != 0)
	{
		startup->tls_offset = (BYTE *)&thread_last_error - (BYTE *)current_thread()->Tcb.TlsData;
		startup->valid = 1;
	}
	_rtinit();
	_cinit();
	function_012190(0, 0, 0);
	XapiBootToDash(1, 1, 0);
	return 0;
}

void __cdecl mainCRTStartup(void)
{
	s_executable *executable = EXECUTABLE;
	DWORD size = executable->headers_size - (DWORD)executable->certificate + 0x10000;
	if (size < executable->certificate->size)
		executable->certificate->size = size;
	data_55f138 = (data_411a30.data_end - data_411a30.data_start + data_411a30.zero_size + 15 & ~15) + 4;
	*data_411a30.index = (int)data_55f138 / -4;
	HANDLE thread = CreateThread(0, 0, mainXapiStartup, 0, 0, 0);
	if (thread == 0)
		XapiBootToDash(1, 1, 0);
	CloseHandle(thread);
}

BOOL WINAPI BuildUpdateFilePath(const char *name, char *path, DWORD *size)
{
	int length = _snprintf(path, *size, "t:\\$u\\%s", name);
	if (length < 0)
	{
		*size = strlen(name) + 7;
		SetLastError(122);
		return FALSE;
	}
	*size = length + 1;
	return TRUE;
}

HRESULT WINAPI XapipUpdateMountDashPartition(void)
{
	HRESULT result = 0;
	ANSI_STRING volume, device;
	RtlInitAnsiString(&volume, data_461870);
	RtlInitAnsiString(&device, data_461870);
	device.Length--;
	NTSTATUS status = XapiFormatFATVolume(&volume);
	if (NT_SUCCESS(status))
	{
		IoDeleteSymbolicLink(&data_4618c0);
		status = IoCreateSymbolicLink(&data_4618c0, &device);
	}
	if (!NT_SUCCESS(status))
		result = HRESULT_FROM_WIN32(RtlNtStatusToDosError(status));
	return result;
}

HRESULT WINAPI XoUpdateLoadXBEInfo(const char *path, s_certificate *certificate)
{
	HRESULT result = 0;
	s_executable header;
	DWORD size;
	HANDLE file = CreateFileA(path, 0x80000000, 0, 0, 3, 0x8000080, 0);
	if (file == INVALID_HANDLE_VALUE || !ReadFile(file, &header, 0x178, &size, 0))
		goto error;
	if (size != 0x178 || (DWORD)header.certificate < header.base)
		goto bad;
	size = (DWORD)header.certificate - header.base;
	if (!SetFilePointer(file, size, 0, 0) || !ReadFile(file, certificate, 0x1d0, &size, 0))
		goto error;
	if (size != 0x1d0)
	{
bad:
		SetLastError(13);
error:
		result = HRESULT_FROM_WIN32(GetLastError());
	}
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	return result;
}

void WINAPI XoRebootToUpdaterWhilePreservingDDrive(const char *path, DWORD type, void *data)
{
	char d_drive[520];
	char target[520];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING link;
	HANDLE handle;
	NTSTATUS status;

	d_drive[0] = 0;
	InitializeObjectAttributes(&attributes, &data_4618c8, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenSymbolicLinkObject(&handle, &attributes);
	if (NT_SUCCESS(status))
	{
		link.Length = 0;
		link.MaximumLength = sizeof(target);
		link.Buffer = target;
		status = NtQuerySymbolicLinkObject(handle, &link, 0);
		NtClose(handle);
	}
	if (NT_SUCCESS(status))
		lstrcpynA(d_drive, target, link.Length + 1 > sizeof(target) ? sizeof(target) : link.Length + 1);
	else
		lstrcpynA(d_drive, "\\Device\\Cdrom0", sizeof(d_drive));
	XWriteTitleInfoAndRebootA(path + 3, d_drive, type, EXECUTABLE->certificate->title_id, data);
}

struct s_saved_d_drive                       // follows the launch header when an updater was started
{
	WORD valid;
	WORD length;                             // of the first of the two strings, with its zero
	DWORD type;
	char text[1];
};

BOOL WINAPI XoUpdateGetSavedDataFromLaunchPage(char **d_drive, DWORD *type, void *data)
{
	BOOL found = FALSE;
	*type = (DWORD)-1;
	*d_drive = 0;
	PLAUNCH_DATA_PAGE page;
	if (LaunchDataPage != 0 && *LaunchDataPage != 0)
	{
		page = *LaunchDataPage;
		BYTE *saved = page->Pad;
		if (*(WORD *)saved & 1)
		{
			saved += 2 * sizeof(WORD);
			*type = *(DWORD *)saved;
			saved += sizeof(DWORD);
			*d_drive = (char *)saved;
			found = TRUE;
		}
		else
			*type = page->Header.dwLaunchDataType;
	}
	if (*type != -1)
		memcpy(data, page->LaunchData, sizeof(page->LaunchData));
	return found;
}

void WINAPI XapipUpdateGetCurrentDDriveMapping(char *d_drive, DWORD size)
{
	char target[520];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING link;
	HANDLE handle;
	NTSTATUS status;

	d_drive[0] = 0;
	InitializeObjectAttributes(&attributes, &data_4618c8, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenSymbolicLinkObject(&handle, &attributes);
	if (NT_SUCCESS(status))
	{
		link.Length = 0;
		link.MaximumLength = sizeof(target);
		link.Buffer = target;
		status = NtQuerySymbolicLinkObject(handle, &link, 0);
		NtClose(handle);
	}
	if (NT_SUCCESS(status))
		lstrcpynA(d_drive, target, size < link.Length + 1 ? size : link.Length + 1);
	else
		lstrcpynA(d_drive, "\\Device\\Cdrom0", size);
}

void WINAPI XapipUpdateSaveDDriveMappingToLaunchPage(const char *d_drive, const char *path)
{
	PLAUNCH_DATA_PAGE page = *LaunchDataPage;
	DWORD length = strlen(d_drive) + 1;
	if (strlen(path) + length + 8 < sizeof(page->Pad))
	{
		BYTE *saved = page->Pad;
		*(WORD *)saved = 1;
		saved += sizeof(WORD);
		*(WORD *)saved = (WORD)length;
		saved += sizeof(WORD);
		*(DWORD *)saved = page->Header.dwLaunchDataType;
		saved += sizeof(DWORD);
		if (page->Header.dwLaunchDataType == -1)
			page->Header.dwLaunchDataType = 0;
		strcpy((char *)saved, d_drive);
		saved += length;
		strcpy((char *)saved, path);
	}
}

HRESULT WINAPI XapipUpdateDetectAndVerify(const char *name, DWORD title_id, DWORD version, DWORD)
{
	HRESULT result;
	char path[260];
	s_content_header header;
	struct { DWORD count; DWORD versions[16]; } known;
	BYTE digest[20];
	OVERLAPPED overlapped;
	sha_context context;
	s_certificate certificate;
	DWORD i;

	HANDLE file = INVALID_HANDLE_VALUE;
	DWORD size = sizeof(path);
	if (!BuildUpdateFilePath("contentmeta.xbx", path, &size))
		goto bad;
	file = CreateFileA(path, 0x80000000, 1, 0, 3, 0, 0);
	if (file == INVALID_HANDLE_VALUE)
		goto bad;
	if (!XapiLoadContentMetadataHeader(file, title_id, TRUE, &header))
		goto bad;
	if (!(header.flags & 1))
		goto bad;
	memset(&overlapped, 0, sizeof(overlapped));
	overlapped.Offset = header.locations.offset;
	if (header.locations.size != sizeof(known))
		goto bad;
	if (!ReadFile(file, &known, sizeof(known), &size, &overlapped) || size != sizeof(known))
		goto bad;
	function_2d6f90(context);
	function_2d6f8a(context, &known, sizeof(known));
	function_2d6f84(context, digest);
	if (memcmp(digest, header.locations.digest, sizeof(digest)) != 0)
		goto bad;
	if (known.count > 16)
		goto bad;
	for (i = 0; i < known.count; i++)
		if (known.versions[i] == version)
			break;
	if (i == known.count)
		goto bad;
	size = sizeof(path);
	if (!BuildUpdateFilePath(name, path, &size))
	{
		result = HRESULT_FROM_WIN32(GetLastError());
		goto bad;
	}
	result = XoUpdateLoadXBEInfo(path, &certificate);
	if (FAILED(result) || certificate.title_id != title_id)
	{
bad:
		result = 0x8007000d;
	}
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	return result;
}

void WINAPI XapipUpdateDashIfNecessary(void *data)
{
	s_certificate certificate;
	XapipUpdateMountDashPartition();
	if (SUCCEEDED(XoUpdateLoadXBEInfo("d:\\dashupdate.xbe", &certificate)))
	{
		DWORD version = certificate.version;
		if (FAILED(XoUpdateLoadXBEInfo("y:\\xboxdash.xbe", &certificate)) || certificate.version < version
			|| FAILED(XoUpdateLoadXBEInfo("y:\\XODash\\xonlinedash.xbe", &certificate)) || certificate.version < version)
			XoRebootToUpdaterWhilePreservingDDrive("d:\\dashupdate.xbe", 1, data);
	}
}

DWORD WINAPI XapipLaunchNewImageInternal(const char *path, void *data, DWORD flags, DWORD type)
{
	char d_drive[360];
	char full_path[360];
	if (path == 0)
		return XWriteTitleInfoAndRebootA(0, 0, data != 0 ? 1 : -1, EXECUTABLE->certificate->title_id, data);

	DWORD title_id = EXECUTABLE->certificate->title_id;
	BOOL on_d_drive = FALSE;
	BOOL with_d_drive = TRUE;
	const char *launch_path;
	const char *launch_drive;
	XapipUpdateGetCurrentDDriveMapping(d_drive, sizeof(d_drive));
	if ((path[0] == 'D' || path[0] == 'd') && path[1] == ':' && path[2] == '\\')
	{
		launch_path = path + 3;
		path = launch_path;
		launch_drive = d_drive;
		on_d_drive = TRUE;
	}
	else
	{
		if ((path[0] == 'T' || path[0] == 't') && path[1] == ':' && path[2] == '\\' && path[3] == '$'
			&& (path[4] == 'U' || path[4] == 'u') && path[5] == '\\')
		{
			path += 6;
			if (_snprintf(full_path, sizeof(full_path), data_461890, title_id, path) < 0)
				goto invalid;
		}
		else if ((flags & 2) && (path[0] == 'Y' || path[0] == 'y') && path[1] == ':' && path[2] == '\\')
		{
			path += 3;
			if (_snprintf(full_path, sizeof(full_path), "%s%s", data_461870, path) < 0)
				goto invalid;
		}
		else
			goto invalid;
		launch_drive = 0;
		launch_path = full_path;
		with_d_drive = FALSE;
	}
	NTSTATUS status;
	status = XWriteTitleInfoNoReboot(launch_path, launch_drive, with_d_drive, data != 0 ? type : -1, title_id, data);
	if (!on_d_drive || data != 0)
		XapipUpdateSaveDDriveMappingToLaunchPage(d_drive, path);
	if (NT_SUCCESS(status))
	{
		tell_monitor_reboot();
		HalReturnToFirmware(HalQuickRebootRoutine);
	}
	return RtlNtStatusToDosError(status);
invalid:
	return 87;
}

int WINAPI XapipUpdateRebootIfNecessary(void)
{
	BYTE data[3072];
	char mapping[360];
	char path[360];
	char name[360];
	DWORD type;
	char *saved_drive;
	OBJECT_STRING device;

	DWORD title_id = EXECUTABLE->certificate->title_id;
	if (title_id == 0xfffe0000)
		return 0;
	BOOL saved = XoUpdateGetSavedDataFromLaunchPage(&saved_drive, &type, data);
	char *d_drive;
	if (!saved)
	{
		XapipUpdateGetCurrentDDriveMapping(mapping, sizeof(mapping));
		d_drive = mapping;
	}
	else
		d_drive = saved_drive;
	DWORD length = strlen(d_drive);
	if (XeImageFileName->Length > length && _strnicmp(XeImageFileName->Buffer, d_drive, length) == 0)
	{
		length++;
		strncpy(name, XeImageFileName->Buffer + length, XeImageFileName->Length - length);
		name[XeImageFileName->Length - length] = 0;
		if (_snprintf(path, sizeof(path), "%s%s", "t:\\$u\\", name) < 0)
			return 0;
		if (SUCCEEDED(XapipUpdateDetectAndVerify(name, title_id, EXECUTABLE->certificate->version, 0)))
			XapipLaunchNewImageInternal(path, type == -1 ? 0 : data, 0, type);
	}
	if (saved)
	{
		device.MaximumLength = device.Length = (USHORT)strlen(d_drive);
		device.Buffer = d_drive;
		IoDeleteSymbolicLink(&data_4618c8);
		IoCreateSymbolicLink(&data_4618c8, &device);
	}
	return 0;
}

char *WINAPI lstrcpynA(char *to, const char *from, int size)
{
	__try
	{
		const char *source = from;
		char *target = to;
		if (size != 0)
		{
			while (size != 0 && *source != 0)
			{
				*target++ = *source++;
				size--;
			}
			if (size != 0)
				*target = 0;
			else
			{
				target--;
				*target = 0;
			}
		}
	}
	__except (1)
	{
		return 0;
	}
	return to;
}

int WINAPI lstrlenA(const char *text)
{
	if (text != 0)
	{
		__try
		{
			return strlen(text);
		}
		__except (1)
		{
		}
	}
	return 0;
}

HANDLE WINAPI HeapCreate(DWORD options, SIZE_T initial, SIZE_T maximum)
{
	DWORD flags = options & 5 | 0x1000;
	if (maximum < 0x1000)
	{
		if (maximum == 0)
		{
			flags |= 2;
			goto create;
		}
		maximum = 0x1000;
	}
	if (initial > maximum)
		maximum = initial;
create:
	HANDLE heap = RtlCreateHeap(flags, 0, maximum, initial, 0, 0);
	if (heap == 0)
		SetLastError(8);
	return heap;
}

BOOL WINAPI HeapDestroy(HANDLE heap)
{
	if (RtlDestroyHeap(heap) == 0)
		return TRUE;
	SetLastError(6);
	return FALSE;
}

BOOL WINAPI HeapFree(HANDLE heap, DWORD flags, void *memory)
{
	return RtlFreeHeap(heap, flags, memory);
}

extern "C" HANDLE WINAPI function_2d1529(void)
{
	return data_55f148;
}

void *WINAPI LocalAlloc(UINT flags, SIZE_T size)
{
	return RtlAllocateHeap(data_55f148, (flags & 0x40) >> 3, size);
}

void *WINAPI LocalFree(void *memory)
{
	return RtlFreeHeap(data_55f148, 0, memory) ? 0 : memory;
}

void *WINAPI XPhysicalAlloc(SIZE_T size, ULONG_PTR address, ULONG_PTR alignment, DWORD protect)
{
	ULONG_PTR lowest, highest;
	if (address != -1)
	{
		alignment = 0;
		lowest = address;
		highest = address + size - 1;
	}
	else
	{
		lowest = 0;
		highest = 0xffffffff;
	}
	void *memory = MmAllocateContiguousMemoryEx(size, lowest, highest, alignment, protect);
	if (memory == 0)
		SetLastError(8);
	return memory;
}

void *WINAPI XPhysicalAllocEx(SIZE_T size, ULONG_PTR lowest, ULONG_PTR highest, ULONG_PTR alignment, DWORD protect)
{
	void *memory = MmAllocateContiguousMemoryEx(size, lowest, highest, alignment, protect);
	if (memory == 0)
		SetLastError(8);
	return memory;
}

void WINAPI XPhysicalProtect(void *address, SIZE_T size, DWORD protect)
{
	if (size != 0)
		MmSetAddressProtect(address, size, protect);
}

NTSTATUS WINAPI XapiValidateDiskPartitionEx(OBJECT_STRING *name, ULONG cluster_size)
{
	HANDLE volume;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	FILE_FS_SIZE_INFORMATION information;
	InitializeObjectAttributes(&attributes, name, OBJ_CASE_INSENSITIVE, 0, 0);
	NTSTATUS status = NtOpenFile(&volume, 0x100001, &attributes, &io, 3, 0x800021);
	if (NT_SUCCESS(status))
	{
		status = NtQueryVolumeInformationFile(volume, &io, &information, sizeof(information), FileFsSizeInformation);
		NtClose(volume);
		if (NT_SUCCESS(status) && information.BytesPerSector * information.SectorsPerAllocationUnit != cluster_size)
			status = 0xc000014f;
	}
	return status;
}

NTSTATUS WINAPI XapiCopySectionToFile(HANDLE section, char *path, DWORD size, const char *name)
{
	HANDLE file;
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING path_string;
	IO_STATUS_BLOCK io;
	FILE_NETWORK_OPEN_INFORMATION information;

	DWORD length = strlen(path);
	char *end = path + length;
	lstrcpynA(end, name, size - length);
	RtlInitAnsiString(&path_string, path);
	InitializeObjectAttributes(&attributes, &path_string, OBJ_CASE_INSENSITIVE, 0, 0);
	NTSTATUS status = NtCreateFile(&file, 0x40100000, &attributes, &io, 0, 4, 1, 3, 0x22);
	*end = 0;
	if (NT_SUCCESS(status))
	{
		status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
		if (NT_SUCCESS(status) && information.EndOfFile.LowPart == 0 && information.EndOfFile.HighPart == 0)
		{
			void *data = XLoadSectionByHandle(section);
			if (data != 0)
			{
				status = NtWriteFile(file, 0, 0, 0, &io, data, XGetSectionSize(section), 0);
				XFreeSectionByHandle(section);
			}
		}
		NtClose(file);
	}
	else if (status == 0xc0000035)
		status = 0;
	return status;
}

NTSTATUS WINAPI XapiMapLetterToDirectory(OBJECT_STRING *letter, OBJECT_STRING *directory, const char *name, BOOL create, const WCHAR *title, BOOL touch)
{
	HANDLE handle;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	OBJECT_STRING path_string;
	char path[260];
	NTSTATUS status;

	InitializeObjectAttributes(&attributes, directory, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtCreateFile(&handle, 0x100001, &attributes, &io, 0, 0x80, 3, 3, 0x4021);
	if (NT_SUCCESS(status))
		NtClose(handle);
	else if (status == 0xc0000103)
		status = 0;
	if (NT_SUCCESS(status))
	{
		strcpy(path, directory->Buffer);
		if (path[directory->Length - 1] != '\\')
			path[directory->Length] = '\\';
		else
			directory->Length--;
		strcpy(path + directory->Length + 1, name);
		RtlInitAnsiString(&path_string, path);
		InitializeObjectAttributes(&attributes, &path_string, OBJ_CASE_INSENSITIVE, 0, 0);
		status = NtCreateFile(&handle, 0x120117, &attributes, &io, 0, 0x80, 3, create ? 3 : 1, 0x4021);
		if (NT_SUCCESS(status))
		{
			if (touch)
			{
				FILE_BASIC_INFORMATION times;
				memset(&times, 0, sizeof(times));
				KeQuerySystemTime(&times.LastWriteTime);
				NtSetInformationFile(handle, &io, &times, sizeof(times), FileBasicInformation);
			}
			if (title != 0)
			{
				HANDLE info = XGetSectionHandleA("$$XTINFO");
				HANDLE title_image = XGetSectionHandleA("$$XTIMAGE");
				HANDLE save_image = XGetSectionHandleA("$$XSIMAGE");
				if (info != INVALID_HANDLE_VALUE || *title != 0)
				{
					HANDLE file;
					OBJECT_STRING file_string;
					DWORD length = strlen(path);
					char *end = path + length;
					lstrcpynA(end, "\\TitleMeta.xbx", sizeof(path) - length);
					RtlInitAnsiString(&file_string, path);
					InitializeObjectAttributes(&attributes, &file_string, OBJ_CASE_INSENSITIVE, 0, 0);
					status = NtCreateFile(&file, 0x40100000, &attributes, &io, 0, 4, 1, 3, 0x22);
					*end = 0;
					if (NT_SUCCESS(status))
					{
						FILE_NETWORK_OPEN_INFORMATION information;
						status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
						if (NT_SUCCESS(status) && information.EndOfFile.LowPart == 0 && information.EndOfFile.HighPart == 0)
						{
							void *data;
							if (info != INVALID_HANDLE_VALUE && (data = XLoadSectionByHandle(info)) != 0)
							{
								status = NtWriteFile(file, 0, 0, 0, &io, data, XGetSectionSize(info), 0);
								XFreeSectionByHandle(info);
							}
							else
							{
								WCHAR text[142];
								int length = _snwprintf(text, 142, L"%lc%ls%lc%ls%ls", 0xfeff, L"TitleName", '=', title, L"\r\n") * sizeof(WCHAR);
								status = NtWriteFile(file, 0, 0, 0, &io, text, length, 0);
							}
						}
						NtClose(file);
					}
					else if (status == 0xc0000035)
						status = 0;
				}
				if (NT_SUCCESS(status) && title_image != INVALID_HANDLE_VALUE)
					status = XapiCopySectionToFile(title_image, path, sizeof(path), "\\TitleImage.xbx");
				if (NT_SUCCESS(status) && save_image != INVALID_HANDLE_VALUE)
					status = XapiCopySectionToFile(save_image, path, sizeof(path), "\\SaveImage.xbx");
			}
			NtClose(handle);
			if (NT_SUCCESS(status))
				status = IoCreateSymbolicLink(letter, &path_string);
		}
	}
	return status;
}

NTSTATUS WINAPI XapiSetupPerTitleDriveLetters(DWORD title_id, const WCHAR *title)
{
	char name[12];
	sprintf(name, "%08lx", title_id);
	NTSTATUS status = XapiMapLetterToDirectory(&data_4618e0, &data_4618e8, name, TRUE, 0, FALSE);
	if (NT_SUCCESS(status))
		status = XapiMapLetterToDirectory(&data_4618f0, &data_4618f8, name, TRUE, title, FALSE);
	return status;
}

void WINAPI XapiBootToDash(DWORD reason, DWORD parameter_1, DWORD parameter_2)
{
	if (EXECUTABLE->certificate->title_id != 0xfffe0000)
	{
		struct { DWORD reason; DWORD title_id; DWORD parameters[2]; BYTE unknown_10[0xbf0]; } data;
		memset(&data, 0, sizeof(data));
		data.reason = reason;
		data.title_id = 0;
		data.parameters[0] = parameter_1;
		data.parameters[1] = parameter_2;
		XLaunchNewImageA(0, &data);
	}
	else
		HalReturnToFirmware(HalFatalErrorRebootRoutine);
}

NTSTATUS WINAPI XapiFormatFATVolume(OBJECT_STRING *name)
{
	return XapiValidateDiskPartitionEx(name, 0x4000);
}

// FALSE when the title cannot run: the dashboard then gets the reason and its two parameters
__forceinline BOOL prepare_drives(DWORD *reason, DWORD *parameter_1, DWORD *parameter_2)
{
	NTSTATUS status;
	DWORD rating;
	BOOL ready = TRUE;

	if (data_55f148 == 0)
	{
		*reason = 1;
		*parameter_1 = 1;
		return FALSE;
	}
	if (!(EXECUTABLE->flags & 8) && !NT_SUCCESS(XapiFormatFATVolume(&data_4618d8)))
	{
		*reason = 1;
		*parameter_1 = 2;
		ready = FALSE;
		goto done;
	}
	if (!(XboxHardwareInfo.Flags & 8))
	{
		status = IoCreateSymbolicLink(&data_4618c8, &data_4618d0);
		if (!NT_SUCCESS(status) && status != 0xc0000035)
		{
			*reason = 1;
			*parameter_1 = 1;
			return FALSE;
		}
	}
	if (!(EXECUTABLE->flags & 0x18))
	{
		const WCHAR *title = EXECUTABLE->certificate->title_name;
		status = XapiSetupPerTitleDriveLetters(EXECUTABLE->certificate->title_id, title);
		if (!NT_SUCCESS(status))
		{
			if (status == 0xc000007f)            // the disk is full
			{
				*reason = 2;
				*parameter_1 = 'T';
				*parameter_2 = 16;
			}
			else
			{
				*reason = 1;
				*parameter_1 = 2;
			}
			return FALSE;
		}
	}
	if (!(EXECUTABLE->flags & 8) && (EXECUTABLE->flags & 1))
	{
		if (!XMountUtilityDrive(EXECUTABLE->flags & 2))
			XapiBootToDash(1, 2, 0);
	}
	rating = EXECUTABLE->certificate->rating;
	if (rating < XGetParentalControlSetting())
	{
		*reason = 1;
		*parameter_1 = 4;
		*parameter_2 = rating;
		return FALSE;
	}
done:
	return ready;
}

void WINAPI XapiInitProcess(void)
{
	s_heap_parameters parameters;
	DWORD reason, parameter_1;
	DWORD parameter_2 = 0;
	PLAUNCH_DATA_PAGE page = 0;

	HalRegisterShutdownNotification(&data_461d88, TRUE);
	XapiInitAutoPowerDown();
	memset(&parameters, 0, sizeof(parameters));
	parameters.length = sizeof(parameters);
	data_55f148 = RtlCreateHeap(2, 0, EXECUTABLE->heap_reserve, EXECUTABLE->heap_commit, 0, &parameters);
	if (prepare_drives(&reason, &parameter_1, &parameter_2))
	{
		if (LaunchDataPage != 0 && *LaunchDataPage != 0)
		{
			page = *LaunchDataPage;
			s_saved_d_drive *saved = (s_saved_d_drive *)page->Pad;
			if (saved->valid & 1)
				page->Header.dwLaunchDataType = saved->type;
		}
		XapipUpdateRebootIfNecessary();
		if (page != 0 && page->Header.dwLaunchDataType == -1)
		{
			*LaunchDataPage = 0;
			MmFreeContiguousMemory(page);
		}
	}
	else
		XapiBootToDash(reason, parameter_1, parameter_2);
}
