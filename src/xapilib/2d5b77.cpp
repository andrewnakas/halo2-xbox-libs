// Base library: the utility drives, power-down when idle, events, semaphores, mutexes and waiting, signatures of saved games
// and content, file attributes, deleting files, and formatting a FAT volume.
// @flags /O1 /Oi
#include "xapi_lib.h"

// @symbol _XapipCalculateContentSignatureUpdate@12 0x2d66bf
extern "C"
{
	extern DWORD data_461d80;                // the entry of the cache table that drive Z: uses
	extern DWORD data_461d84;                // the same for the secondary drive, or -1
	extern OBJECT_STRING data_411c84;        // "\\??\\Z:"
	extern OBJECT_STRING data_411c8c;        // the secondary drive's letter
	extern OBJECT_STRING data_411cb4;        // the whole disk
	extern KEVENT data_461d98;               // set when the disk channel has come to rest
	extern KDPC data_55f0e0;
	extern KTIMER data_55f100;               // time until the console switches itself off
	extern BOOL data_55f128;                 // switching off is wanted
	extern BOOL data_55f12c;                 // the setting could not be read
	extern unsigned __int64 data_55f140;     // the code selector before its limit was lowered
	extern HANDLE (WINAPI *g_online_signature_begin_call)(DWORD flags);      // signatures of another library
	extern DWORD (WINAPI *g_online_signature_add_call)(void *context, const void *data, DWORD size);
	extern DWORD (WINAPI *g_online_signature_end_call)(void *context, void *signature);

	void WINAPI function_22d82c(PIDE_CHANNEL_OBJECT, PIRP);
	unsigned int __cdecl wcslen(const wchar_t *);
	void WINAPI XapiChangeCodeSelectorLimit(unsigned __int64 selector);
}

#define CLUSTER_SIZE (0x4000 << (EXECUTABLE->flags >> 30))
#define PARTITION_PATH "\\Device\\Harddisk0\\Partition%d\\"
#define SIGNATURE_ERROR ((HANDLE)-1)
#define MEMORY_ATTRIBUTES 0x24830000

// ---- utility drives

extern "C" BOOL WINAPI XMountUtilityDrive(BOOL format)
{
	char path[260];
	ULONG cluster_size;
	NTSTATUS status;
	BOOL result;

	{
		DWORD partition;
		BOOL must_format;
		status = XapiSelectCachePartition(format, &partition, &must_format);
		if (NT_SUCCESS(status))
		{
			format = format || must_format;
			cluster_size = CLUSTER_SIZE;
			_snprintf(path, sizeof(path), PARTITION_PATH, partition);
		}
	}
	if (NT_SUCCESS(status))
	{
		OBJECT_STRING root, volume;
		RtlInitAnsiString(&root, path);
		RtlInitAnsiString(&volume, path);
		volume.Length--;
		if (format)
		{
			result = XapiFormatFATVolumeEx(&volume, cluster_size);
			if (!result)
				goto done;
		}
		status = XapiValidateDiskPartitionEx(&root, cluster_size);
		if (!NT_SUCCESS(status) && !format && XapiFormatFATVolumeEx(&volume, cluster_size))
			status = XapiValidateDiskPartitionEx(&root, cluster_size);
		if (NT_SUCCESS(status))
			status = IoCreateSymbolicLink(&data_411c84, &volume);
		result = NT_SUCCESS(status);
		if (!result)
			XapiSetLastNTError(status);
	}
	else
	{
		result = FALSE;
		XapiSetLastNTError(status);
	}
done:
	return result;
}

extern "C" BOOL WINAPI XFormatUtilityDrive(void)
{
	char path[260];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING target;
	ULONG length;
	HANDLE link;
	NTSTATUS status;

	InitializeObjectAttributes(&attributes, &data_411c84, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenSymbolicLinkObject(&link, &attributes);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	target.Buffer = path;
	target.MaximumLength = sizeof(path);
	status = NtQuerySymbolicLinkObject(link, &target, &length);
	NtClose(link);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	return XapiFormatFATVolumeEx(&target, CLUSTER_SIZE);
}

extern "C" BOOL WINAPI XMountSecondaryUtilityDrive(void)
{
	IO_STATUS_BLOCK io;
	NTSTATUS status;
	DWORD partition = 0;

	{
		BYTE sector[512];
		s_cache_table *table = (s_cache_table *)sector;
		s_cache_partition *entries = table->entries;
		OBJECT_ATTRIBUTES attributes;
		LARGE_INTEGER offset;
		HANDLE disk;
		DWORD title_id = EXECUTABLE->certificate->title_id;
		DWORD count, last, primary, p, i;

		if (data_461d80 == 0xffffffff)
		{
			XapiSetLastNTError(0xc0000001);
			return FALSE;
		}
		InitializeObjectAttributes(&attributes, &data_411cb4, OBJ_CASE_INSENSITIVE, 0, 0);
		status = NtOpenFile(&disk, 0xc0100000, &attributes, &io, 3, 0x10);
		if (NT_SUCCESS(status))
		{
			offset.LowPart = 0x800;
			offset.HighPart = 0;
			status = NtReadFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
			if (NT_SUCCESS(status))
			{
				count = HalDiskCachePartitionCount;
				last = count - 1;
				if (count > CACHE_PARTITIONS)
					count = CACHE_PARTITIONS;
				if (table->magic == CACHE_TABLE_MAGIC && table->end == CACHE_TABLE_END && table->version == 2)
				{
					primary = entries[data_461d80].partition;
					for (p = 0; p < count; p++)
					{
						if (primary != p)
						{
							for (i = 0; i < count; i++)
								if (entries[i].valid && entries[i].partition == p)
									break;
							if (i == count)
								partition = p + FIRST_CACHE_PARTITION;
						}
					}
					if (data_461d80 == last)
						data_461d84 = last - 1;
					else
						data_461d84 = last;
					if (partition == 0)
						partition = entries[data_461d84].partition + FIRST_CACHE_PARTITION;
					else
						entries[data_461d84].partition = partition - FIRST_CACHE_PARTITION;
					entries[data_461d84].valid = 0;
					entries[data_461d84].title_id = title_id;
					NtWriteFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
				}
				else
					status = 0xc00000e4;
			}
			NtClose(disk);
		}
	}
	if (partition != 0)
	{
		char path[260];
		OBJECT_STRING root, volume;
		ULONG cluster_size = CLUSTER_SIZE;
		_snprintf(path, sizeof(path), PARTITION_PATH, partition);
		RtlInitAnsiString(&root, path);
		RtlInitAnsiString(&volume, path);
		volume.Length--;
		if (XapiFormatFATVolumeEx(&volume, cluster_size))
		{
			status = XapiValidateDiskPartitionEx(&root, cluster_size);
			if (NT_SUCCESS(status))
				status = IoCreateSymbolicLink(&data_411c8c, &volume);
		}
		else
		{
			data_461d84 = 0xffffffff;
			return FALSE;
		}
	}
	if (NT_ERROR(status))
	{
		data_461d84 = 0xffffffff;
		XapiSetLastNTError(status);
		return FALSE;
	}
	return TRUE;
}

extern "C" DWORD WINAPI XGetDiskClusterSizeA(const char *path)
{
	FILE_FS_SIZE_INFORMATION information;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	OBJECT_STRING name;
	HANDLE file;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtOpenFile(&file, 0x100001, &attributes, &io, 3, 0x800021);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		if (GetLastError() == 2)
			SetLastError(3);
		return 0;
	}
	status = NtQueryVolumeInformationFile(file, &io, &information, sizeof(information), FileFsSizeInformation);
	NtClose(file);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return 0;
	}
	return information.BytesPerSector * information.SectorsPerAllocationUnit;
}

// ---- switching off after six hours without input

extern "C" void WINAPI XAutoPowerDownResetTimer(void)
{
	LARGE_INTEGER due;
	due.QuadPart = -216000000000;
	KeSetTimer(&data_55f100, due, &data_55f0e0);
}

extern "C" void WINAPI XapiAutoPowerDownTimeout(PKDPC, PVOID, PVOID, PVOID)
{
	if (data_55f128)
		HalInitiateShutdown();
}

void WINAPI XapiInitAutoPowerDown(void)
{
	ULONG type, value, length;

	KeInitializeDpc(&data_55f0e0, XapiAutoPowerDownTimeout, 0);
	KeInitializeTimerEx(&data_55f100, (TIMER_TYPE)0);
	data_55f128 = FALSE;
	data_55f12c = FALSE;
	if (!(XboxHardwareInfo.Flags & XBOX_HW_FLAG_ARCADE))
	{
		if (XQueryValue(0x11, &type, &value, sizeof(value), &length) == 0)
			data_55f128 = value & 1;
		else
			data_55f12c = TRUE;
	}
	XAutoPowerDownResetTimer();
}

// ---- before the console restarts: let the disk come to rest and give the kernel its code selector back

extern "C" void WINAPI XapiShutdownChannelStartNextPacket(void)
{
	IdexChannelObject.CurrentIrp = 0;
	KeSetEvent(&data_461d98, 1, FALSE);
}

extern "C" void WINAPI XapiShutdownNotification(void *)
{
	IDE_CHANNEL_OBJECT *channel = &IdexChannelObject;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	channel->StartPacketRoutine = (PIDE_START_PACKET_ROUTINE)function_22d82c;
	channel->StartNextPacketRoutine = XapiShutdownChannelStartNextPacket;
	KfLowerIrql(irql);
	if (channel->CurrentIrp != 0)
		KeWaitForSingleObject(&data_461d98, (KWAIT_REASON)0, 1, FALSE, 0);
	if (data_55f140 != 0)
		XapiChangeCodeSelectorLimit(data_55f140);
}

// ---- kernel objects

extern "C" OBJECT_ATTRIBUTES *WINAPI XapiFormatObjectAttributes(OBJECT_ATTRIBUTES *attributes, OBJECT_STRING *name, const char *text)
{
	RtlInitAnsiString(name, text);
	InitializeObjectAttributes(attributes, name, 0x80, ObWin32NamedObjectsDirectory(), 0);
	return attributes;
}

extern "C" LARGE_INTEGER *WINAPI XapiFormatTimeOut(LARGE_INTEGER *timeout, DWORD milliseconds)
{
	if (milliseconds == 0xffffffff)
		return 0;
	timeout->QuadPart = (unsigned __int64)milliseconds * 10000;
	timeout->QuadPart = -timeout->QuadPart;
	return timeout;
}

extern "C" HANDLE WINAPI CreateEventA(void *security, BOOL manual, BOOL set, const char *name)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING string;
	HANDLE handle;
	OBJECT_ATTRIBUTES *with_name;
	NTSTATUS status;

	with_name = name != 0 ? XapiFormatObjectAttributes(&attributes, &string, name) : 0;
	status = NtCreateEvent(&handle, with_name, manual ? (EVENT_TYPE)0 : (EVENT_TYPE)1, (BOOLEAN)set);
	if (NT_SUCCESS(status))
	{
		if (status == 0x40000000)
			SetLastError(183);
		else
			SetLastError(0);
		return handle;
	}
	XapiSetLastNTError(status);
	return 0;
}

// Signals an event. False if that fails; GetLastError then says why.
// @retail 0x2d61cb
extern "C" BOOL WINAPI SetEvent(HANDLE event)
{
	NTSTATUS status = NtSetEvent(event, 0);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

extern "C" HANDLE WINAPI CreateSemaphoreA(void *security, LONG count, LONG maximum, const char *name)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING string;
	HANDLE handle;
	OBJECT_ATTRIBUTES *with_name;
	NTSTATUS status;

	with_name = name != 0 ? XapiFormatObjectAttributes(&attributes, &string, name) : 0;
	status = NtCreateSemaphore(&handle, with_name, count, maximum);
	if (NT_SUCCESS(status))
	{
		if (status == 0x40000000)
			SetLastError(183);
		else
			SetLastError(0);
		return handle;
	}
	XapiSetLastNTError(status);
	return 0;
}

extern "C" BOOL WINAPI ReleaseSemaphore(HANDLE semaphore, LONG count, LONG *previous)
{
	NTSTATUS status = NtReleaseSemaphore(semaphore, count, previous);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

extern "C" HANDLE WINAPI CreateMutexA(void *security, BOOL owned, const char *name)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING string;
	HANDLE handle;
	OBJECT_ATTRIBUTES *with_name;
	NTSTATUS status;

	with_name = name != 0 ? XapiFormatObjectAttributes(&attributes, &string, name) : 0;
	status = NtCreateMutant(&handle, with_name, (BOOLEAN)owned);
	if (NT_SUCCESS(status))
	{
		if (status == 0x40000000)
			SetLastError(183);
		else
			SetLastError(0);
		return handle;
	}
	XapiSetLastNTError(status);
	return 0;
}

extern "C" BOOL WINAPI function_2d62c4(HANDLE mutex)
{
	NTSTATUS status = NtReleaseMutant(mutex, 0);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

extern "C" DWORD WINAPI WaitForSingleObjectEx(HANDLE object, DWORD milliseconds, BOOL alertable)
{
	LARGE_INTEGER time;
	LARGE_INTEGER *timeout;
	NTSTATUS status;

	timeout = XapiFormatTimeOut(&time, milliseconds);
	do
	{
		status = NtWaitForSingleObjectEx(object, 1, (BOOLEAN)alertable, timeout);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			status = 0xffffffff;
			break;
		}
	} while (alertable && status == 0x101);
	return status;
}

extern "C" DWORD WINAPI WaitForMultipleObjectsEx(DWORD count, const HANDLE *objects, BOOL all, DWORD milliseconds, BOOL alertable)
{
	HANDLE handles[64];
	LARGE_INTEGER time;
	LARGE_INTEGER *timeout;
	WAIT_TYPE type;
	NTSTATUS status;

	if (count > 64)
	{
		XapiSetLastNTError(0xc000000d);
		return 0xffffffff;
	}
	memcpy(handles, objects, count * sizeof(HANDLE));
	timeout = XapiFormatTimeOut(&time, milliseconds);
	type = all ? (WAIT_TYPE)0 : (WAIT_TYPE)1;
	do
	{
		status = NtWaitForMultipleObjectsEx((CCHAR)count, handles, type, 1, (BOOLEAN)alertable, timeout);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			status = 0xffffffff;
			break;
		}
	} while (alertable && status == 0x101);
	return status;
}

extern "C" DWORD WINAPI SleepEx(DWORD milliseconds, BOOL alertable)
{
	LARGE_INTEGER time;
	LARGE_INTEGER *timeout;
	NTSTATUS status;

	timeout = XapiFormatTimeOut(&time, milliseconds);
	if (timeout == 0)
	{
		time.LowPart = 0;
		time.HighPart = 0x80000000;
		timeout = &time;
	}
	do
	{
		status = KeDelayExecutionThread(1, (BOOLEAN)alertable, timeout);
	} while (alertable && status == 0x101);
	return status == 0xc0 ? 0xc0 : 0;
}

DWORD WINAPI WaitForSingleObject(HANDLE object, DWORD milliseconds)
{
	return WaitForSingleObjectEx(object, milliseconds, FALSE);
}

extern "C" DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE *objects, BOOL all, DWORD milliseconds)
{
	return WaitForMultipleObjectsEx(count, objects, all, milliseconds, FALSE);
}

extern "C" void WINAPI function_2d6426(DWORD milliseconds)
{
	SleepEx(milliseconds, FALSE);
}

// ---- keyed digests

void WINAPI XShaHmacInitialize(const BYTE *key, DWORD key_size, BYTE *context)
{
	DWORD block[16];
	if (key_size > sizeof(block))
		key_size = sizeof(block);
	memset(block, 0, sizeof(block));
	memcpy(block, key, key_size);
	for (DWORD i = 0; i < 16; i++)
		block[i] ^= 0x36363636;
	function_2d6f90(context);
	function_2d6f8a(context, block, sizeof(block));
}

void WINAPI function_2d64bb(BYTE *context, const void *data, DWORD size)
{
	function_2d6f8a(context, data, size);
}

void WINAPI XShaHmacComputeFinal(BYTE *context, const BYTE *key, DWORD key_size, BYTE *digest)
{
	struct
	{
		DWORD block[16];
		BYTE digest[20];
	} outer;
	if (key_size > sizeof(outer.block))
		key_size = sizeof(outer.block);
	memset(outer.block, 0, sizeof(outer.block));
	memcpy(outer.block, key, key_size);
	for (DWORD i = 0; i < 16; i++)
		outer.block[i] ^= 0x5c5c5c5c;
	function_2d6f84(context, outer.digest);
	function_2d6f90(context);
	function_2d6f8a(context, &outer, sizeof(outer));
	function_2d6f84(context, digest);
}

// ---- signatures

extern "C" BOOL WINAPI XapiConvertSignatureToNonRoamable(s_signature_context *context, const BYTE *signature, BYTE *result)
{
	BYTE settings[256];
	const BYTE *key;
	ULONG type, length;
	BYTE any;
	int i;

	key = XboxHDKey;
	any = 0;
	for (i = 0; i < 16; i++)
		any |= key[i];
	if (any == 0)
	{
		XQueryValue(0xffff, &type, settings, sizeof(settings), &length);
		key = settings + 0x36;
	}
	XShaHmacInitialize(key, 16, context->sha);
	function_2d6f8a(context->sha, signature, 20);
	XShaHmacComputeFinal(context->sha, key, 16, result);
	return TRUE;
}

extern "C" HANDLE WINAPI XapipCalculateSaveGameSignatureBegin(DWORD flags, DWORD title_id)
{
	s_certificate *certificate = EXECUTABLE->certificate;
	s_signature_context *context;
	HANDLE result;
	DWORD i;

	context = (s_signature_context *)function_012280(sizeof(*context), MEMORY_ATTRIBUTES);
	if (context == 0)
	{
		SetLastError(8);
		result = SIGNATURE_ERROR;
		goto done;
	}
	context->flags = flags;
	if (certificate->title_id != title_id)
	{
		for (i = 0; i < 16; i++)
		{
			if (certificate->alternate_title_ids[i] == 0)
				goto denied;
			if (title_id == certificate->alternate_title_ids[i])
				break;
		}
		if (i >= sizeof(certificate->alternate_title_ids))
		{
denied:
			SetLastError(5);
			result = SIGNATURE_ERROR;
			goto done;
		}
		context->key = XboxAlternateSignatureKeys[i];
	}
	else
		context->key = XboxSignatureKey;
	XShaHmacInitialize(context->key, 16, context->sha);
	return context;
done:
	return result;
}

extern "C" DWORD WINAPI XapipCalculateSaveGameSignatureEnd(s_signature_context *context, BYTE *signature)
{
	BYTE roamable[20];
	BOOL result = TRUE;
	BOOL local = context->flags & 1;

	if (signature != 0)
	{
		XShaHmacComputeFinal(context->sha, context->key, 16, local ? roamable : signature);
		if (local)
			result = XapiConvertSignatureToNonRoamable(context, roamable, signature);
	}
	function_0122c0(context, MEMORY_ATTRIBUTES);
	return result ? 0 : GetLastError();
}

extern "C" HANDLE WINAPI XapipCalculateContentSignatureBegin(void)
{
	s_signature_context *context = (s_signature_context *)function_012280(sizeof(*context), MEMORY_ATTRIBUTES);
	if (context == 0)
	{
		SetLastError(8);
		return SIGNATURE_ERROR;
	}
	context->flags = 2;
	context->key = 0;
	function_2d6f90(context->sha);
	return context;
}

extern "C" DWORD WINAPI XapipCalculateSaveGameSignatureUpdate(s_signature_context *context, const void *data, DWORD size)
{
	function_2d6f8a(context->sha, data, size);
	return 0;
}

extern "C" DWORD WINAPI XapipCalculateContentSignatureUpdate(s_signature_context *context, const void *data, DWORD size)
{
	function_2d6f8a(context->sha, data, size);
	return 0;
}

extern "C" DWORD WINAPI XapipCalculateContentSignatureEnd(s_signature_context *context, BYTE *signature)
{
	if (signature != 0)
		function_2d6f84(context->sha, signature);
	function_0122c0(context, MEMORY_ATTRIBUTES);
	return 0;
}

extern "C" DWORD WINAPI XCalculateSignatureGetSize(DWORD flags)
{
	DWORD size;
	switch (flags)
	{
	case 0: case 1: case 2: case 4:
		size = 20;
		break;
	case 8:
		size = 100;
		break;
	default:
		size = 0;
		break;
	}
	return size;
}

extern "C" HANDLE WINAPI XCalculateSignatureBeginEx(DWORD flags, DWORD title_id)
{
	switch (flags)
	{
	case 0:
	case 1:
		return XapipCalculateSaveGameSignatureBegin(flags, title_id);
	case 2:
	case 4:
		return XapipCalculateContentSignatureBegin();
	case 8:
		return g_online_signature_begin_call(flags);
	default:
		SetLastError(50);
		return SIGNATURE_ERROR;
	}
}

extern "C" HANDLE WINAPI XCalculateSignatureBegin(DWORD flags)
{
	return XCalculateSignatureBeginEx(flags, EXECUTABLE->certificate->title_id);
}

extern "C" DWORD WINAPI XCalculateSignatureUpdate(s_signature_context *context, const void *data, DWORD size)
{
	switch (context->flags)
	{
	case 0:
	case 1:
		return XapipCalculateSaveGameSignatureUpdate(context, data, size);
	case 2:
	case 4:
		return XapipCalculateContentSignatureUpdate(context, data, size);
	case 8:
		return g_online_signature_add_call(context, data, size);
	default:
		return 50;
	}
}

extern "C" DWORD WINAPI XCalculateSignatureEnd(s_signature_context *context, BYTE *signature)
{
	switch (context->flags)
	{
	case 0:
	case 1:
		return XapipCalculateSaveGameSignatureEnd(context, signature);
	case 2:
	case 4:
		return XapipCalculateContentSignatureEnd(context, signature);
	case 8:
		return g_online_signature_end_call(context, signature);
	default:
		return 50;
	}
}

// ---- files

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

	restart = TRUE;
	do
	{
		status = NtQueryDirectoryFile(directory, 0, 0, 0, &io, buffer, 0x146, FileDirectoryInformation, 0, restart);
		restart = FALSE;
		if (!NT_SUCCESS(status))
			break;
		is_directory = (BOOLEAN)((buffer->FileAttributes >> 4) & 1);
		buffer->FileName[buffer->FileNameLength] = 0;
		RtlInitAnsiString(&name, buffer->FileName);
		InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, directory, 0);
		status = NtOpenFile(&file, 0x110100 | (is_directory ? 1 : 0), &attributes, &io, 7, 0x4000 | (is_directory ? 1 : 0x40));
		if (!NT_SUCCESS(status))
			break;
		if (is_directory)
			XapiNukeDirectoryFromHandle(file, buffer);
		else
		{
			if (buffer->FileAttributes & 1)
			{
				memset(&basic, 0, sizeof(basic));
				basic.FileAttributes = (buffer->FileAttributes & 0x3126) | 0x80;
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
	if (status == 0x80000006 || status == 0xc000000f)
	{
		memset(&basic, 0, sizeof(basic));
		basic.FileAttributes = (buffer->FileAttributes & 0x3126) | 0x80;
		NtSetInformationFile(directory, &io, &basic, sizeof(basic), FileBasicInformation);
		disposition.DeleteFile = TRUE;
		status = NtSetInformationFile(directory, &io, &disposition, sizeof(disposition), FileDispositionInformation);
	}
	return status;
}

NTSTATUS WINAPI XapiNukeDirectory(const char *path, HANDLE root)
{
	BYTE buffer[0x146];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING name;
	IO_STATUS_BLOCK io;
	HANDLE file;
	NTSTATUS status;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, root, 0);
	status = NtOpenFile(&file, 0x110101, &attributes, &io, 3, 0x4021);
	if (NT_SUCCESS(status))
	{
		status = XapiNukeDirectoryFromHandle(file, (FILE_DIRECTORY_INFORMATION *)buffer);
		NtClose(file);
	}
	return status;
}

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
	status = NtOpenFile(&file, 0x100100, &attributes, &io, 7, 0x4020);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	memset(&basic, 0, sizeof(basic));
	basic.FileAttributes = (file_attributes & 0x3127) | 0x80;
	status = NtSetInformationFile(file, &io, &basic, sizeof(basic), FileBasicInformation);
	NtClose(file);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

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
	return 0xffffffff;
}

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
	status = NtOpenFile(&file, 0x10000, &attributes, &io, 7, 0x4040);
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

// the number of the lowest set bit
CCHAR __fastcall function_2d6c00(DWORD bits)
{
	__asm bsf eax, ecx
}

// writes the header, the allocation table and an empty root directory
BOOL WINAPI XapiFormatFATVolumeEx(OBJECT_STRING *name, ULONG cluster_size)
{
	PARTITION_INFORMATION partition;
	DISK_GEOMETRY geometry;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	LARGE_INTEGER offset, time;
	HANDLE volume;
	NTSTATUS status;
	DWORD sector_shift, block_size, header_size, table_size, left;
	__int64 size;
	BOOLEAN small_entries;
	DWORD *block;

	InitializeObjectAttributes(&attributes, name, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenFile(&volume, 0x100003, &attributes, &io, 0, 0x18);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	status = NtDeviceIoControlFile(volume, 0, 0, 0, &io, IOCTL_DISK_GET_DRIVE_GEOMETRY, 0, 0, &geometry, sizeof(geometry));
	if (!NT_SUCCESS(status))
	{
		NtClose(volume);
		XapiSetLastNTError(status);
		return FALSE;
	}
	sector_shift = (UCHAR)function_2d6c00(geometry.BytesPerSector);
	status = NtDeviceIoControlFile(volume, 0, 0, 0, &io, IOCTL_DISK_GET_PARTITION_INFO, 0, 0, &partition, sizeof(partition));
	if (!NT_SUCCESS(status))
	{
		NtClose(volume);
		XapiSetLastNTError(status);
		return FALSE;
	}

	block_size = (geometry.BytesPerSector + 0xfff) & ~0xfff;
	if (cluster_size < block_size)
		cluster_size = block_size;
	header_size = 0x1000;
	if (block_size > header_size)
		header_size = block_size;
	size = partition.PartitionLength.QuadPart;
	if (header_size >= (unsigned __int64)size)
	{
		NtClose(volume);
		SetLastError(112);
		return FALSE;
	}
	table_size = (DWORD)(size / cluster_size) + 1;
	if (table_size < 0xfff0)
	{
		table_size *= 2;
		small_entries = TRUE;
	}
	else
	{
		table_size *= 4;
		small_entries = FALSE;
	}
	table_size = (table_size + block_size - 1) & ~(block_size - 1);
	size -= header_size;
	if (table_size > (unsigned __int64)size)
	{
		NtClose(volume);
		SetLastError(112);
		return FALSE;
	}
	size -= table_size;
	if (cluster_size > (unsigned __int64)size)
	{
		NtClose(volume);
		SetLastError(112);
		return FALSE;
	}

	block = (DWORD *)function_012280(block_size, MEMORY_ATTRIBUTES);
	if (block == 0)
	{
		NtClose(volume);
		XapiSetLastNTError(0xc000009a);
		return FALSE;
	}
	memset(block, 0xff, block_size);
	block[0] = 0x58544146;
	block[3] = 1;
	block[2] = (UCHAR)(cluster_size >> sector_shift);
	*(WORD *)&block[4] = 0;
	KeQuerySystemTime(&time);
	block[1] = time.LowPart;
	offset.QuadPart = 0;
	left = header_size;
	do
	{
		status = NtWriteFile(volume, 0, 0, 0, &io, block, block_size, &offset);
		if (!NT_SUCCESS(status))
		{
			function_0122c0(block, MEMORY_ATTRIBUTES);
			goto dismount;
		}
		memset(block, 0, block_size);
		offset.QuadPart += block_size;
		left -= block_size;
	} while (left != 0);

	memset(block, 0, block_size);
	offset.QuadPart = header_size;
	left = table_size;
	if (small_entries)
	{
		((WORD *)block)[0] = 0xfff8;
		((WORD *)block)[1] = 0xffff;
	}
	else
	{
		block[0] = 0xfffffff8;
		block[1] = 0xffffffff;
	}
	do
	{
		status = NtWriteFile(volume, 0, 0, 0, &io, block, block_size, &offset);
		if (!NT_SUCCESS(status))
			goto done;
		memset(block, 0, 8);
		offset.QuadPart += block_size;
		left -= block_size;
	} while (left != 0);

	memset(block, 0xff, block_size);
	left = cluster_size;
	do
	{
		status = NtWriteFile(volume, 0, 0, 0, &io, block, block_size, &offset);
		if (!NT_SUCCESS(status))
			break;
		offset.QuadPart += block_size;
		left -= block_size;
	} while (left != 0);
done:
	function_0122c0(block, MEMORY_ATTRIBUTES);
dismount:
	NtFsControlFile(volume, 0, 0, 0, &io, FSCTL_DISMOUNT_VOLUME, 0, 0, 0, 0);
	NtClose(volume);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

extern "C" DWORD WINAPI lstrlenW(const wchar_t *text)
{
	if (text != 0)
	{
		__try
		{
			return wcslen(text);
		}
		__except (1)
		{
		}
	}
	return 0;
}
