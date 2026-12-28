// Volumes of the disk: checking them, their size and free space, and formatting (XapiFormatFATVolumeEx).
// @flags /O1 /Oi
#include "xapi_lib.h"

#define k_data_cluster_size 0x4000             // bytes, on the partitions of the dashboard and of the titles

#define k_volume_magic 0x58544146              // 'FATX'
#define k_small_entries_limit 0xfff0           // with fewer clusters an entry of the allocation table has 16 bits, else 32

// Checks that a volume can be opened and that its clusters have this size in bytes; STATUS_UNRECOGNIZED_VOLUME if they have
// another one.
// @retail 0x2d15f0
NTSTATUS WINAPI XapiValidateDiskPartitionEx(OBJECT_STRING *name, ULONG cluster_size)
{
	HANDLE volume;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	FILE_FS_SIZE_INFORMATION information;
	InitializeObjectAttributes(&attributes, name, OBJ_CASE_INSENSITIVE, 0, 0);
	NTSTATUS status = NtOpenFile(&volume, k_read_directory, &attributes, &io, k_share_read_write, k_open_for_sizes);
	if (NT_SUCCESS(status))
	{
		status = NtQueryVolumeInformationFile(volume, &io, &information, sizeof(information), FileFsSizeInformation);
		NtClose(volume);
		if (NT_SUCCESS(status) && information.BytesPerSector * information.SectorsPerAllocationUnit != cluster_size)
			status = STATUS_UNRECOGNIZED_VOLUME;
	}
	return status;
}

// Despite its name formats nothing: checks that a volume is usable and has clusters of 16,384 bytes.
// @retail 0x2d1b3d
NTSTATUS WINAPI XapiFormatFATVolume(OBJECT_STRING *name)
{
	return XapiValidateDiskPartitionEx(name, k_data_cluster_size);
}

// The free and the whole space of a disk in bytes; what may be used and what is free are the same here. Each result may be left out
// with 0. FALSE on failure; the results are not written then.
// @retail 0x2d5838
BOOL WINAPI GetDiskFreeSpaceExA(const char *path, ULARGE_INTEGER *available, ULARGE_INTEGER *total, ULARGE_INTEGER *free)
{
	FILE_FS_SIZE_INFORMATION information;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	OBJECT_STRING name;
	HANDLE file;
	NTSTATUS status;
	unsigned __int64 cluster_size;
	unsigned __int64 free_bytes, total_bytes;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtOpenFile(&file, k_read_directory, &attributes, &io, k_share_read_write, k_open_for_sizes);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		if (GetLastError() == ERROR_FILE_NOT_FOUND)
			SetLastError(ERROR_PATH_NOT_FOUND);
		return FALSE;
	}
	status = NtQueryVolumeInformationFile(file, &io, &information, sizeof(information), FileFsSizeInformation);
	NtClose(file);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	cluster_size = information.BytesPerSector * information.SectorsPerAllocationUnit;
	free_bytes = (unsigned __int64)cluster_size * information.AvailableAllocationUnits.QuadPart;
	total_bytes = (unsigned __int64)cluster_size * information.TotalAllocationUnits.QuadPart;
	if (available != 0)
		available->QuadPart = free_bytes;
	if (total != 0)
		total->QuadPart = total_bytes;
	if (free != 0)
		free->QuadPart = free_bytes;
	return TRUE;
}

// The bytes in a cluster of a disk; 0 on failure.
// @retail 0x2d5f65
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
	status = NtOpenFile(&file, k_read_directory, &attributes, &io, k_share_read_write, k_open_for_sizes);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		if (GetLastError() == ERROR_FILE_NOT_FOUND)
			SetLastError(ERROR_PATH_NOT_FOUND);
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

// The number of the lowest set bit; undefined if none is set.
// @retail 0x2d6c00
CCHAR __fastcall lowest_bit_number(DWORD bits)
{
	__asm bsf eax, ecx
}

// Formats a volume: writes the header, an allocation table and an empty root folder, then makes the kernel forget what it knows
// of it. The size of a cluster is in bytes, a multiple of 4,096; less than that counts as 4,096. FALSE on failure: ERROR_DISK_FULL
// if the volume is too small.
// @retail 0x2d6c04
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
	status = NtOpenFile(&volume, SYNCHRONIZE | FILE_READ_DATA | FILE_WRITE_DATA, &attributes, &io, 0,
		FILE_SYNCHRONOUS_IO_ALERT | FILE_NO_INTERMEDIATE_BUFFERING);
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
	sector_shift = (UCHAR)lowest_bit_number(geometry.BytesPerSector);
	status = NtDeviceIoControlFile(volume, 0, 0, 0, &io, IOCTL_DISK_GET_PARTITION_INFO, 0, 0, &partition, sizeof(partition));
	if (!NT_SUCCESS(status))
	{
		NtClose(volume);
		XapiSetLastNTError(status);
		return FALSE;
	}

	block_size = (geometry.BytesPerSector + (PAGE_SIZE - 1)) & ~(PAGE_SIZE - 1);
	if (cluster_size < block_size)
		cluster_size = block_size;
	header_size = PAGE_SIZE;
	if (block_size > header_size)
		header_size = block_size;
	size = partition.PartitionLength.QuadPart;
	if (header_size >= (unsigned __int64)size)
	{
		NtClose(volume);
		SetLastError(ERROR_DISK_FULL);
		return FALSE;
	}
	table_size = (DWORD)(size / cluster_size) + 1;             // first the number of entries, one for each cluster, then bytes
	if (table_size < k_small_entries_limit)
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
		SetLastError(ERROR_DISK_FULL);
		return FALSE;
	}
	size -= table_size;
	if (cluster_size > (unsigned __int64)size)
	{
		NtClose(volume);
		SetLastError(ERROR_DISK_FULL);
		return FALSE;
	}

	block = (DWORD *)title_allocate_012280(block_size, k_memory_attributes);
	if (block == 0)
	{
		NtClose(volume);
		XapiSetLastNTError(STATUS_INSUFFICIENT_RESOURCES);
		return FALSE;
	}
	memset(block, 0xff, block_size);
	block[0] = k_volume_magic;
	block[3] = 1;                                              // the cluster of the root folder
	block[2] = (UCHAR)(cluster_size >> sector_shift);          // sectors in a cluster; as in the original one byte: 256 sectors become 0
	*(WORD *)&block[4] = 0;
	KeQuerySystemTime(&time);
	block[1] = time.LowPart;                                   // the number of the volume
	offset.QuadPart = 0;
	left = header_size;
	do
	{
		status = NtWriteFile(volume, 0, 0, 0, &io, block, block_size, &offset);
		if (!NT_SUCCESS(status))
		{
			title_free_0122c0(block, k_memory_attributes);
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
		((WORD *)block)[0] = 0xfff8;                           // the first two entries: the kind of disk, and the end of the root folder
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

	memset(block, 0xff, block_size);                           // an empty folder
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
	title_free_0122c0(block, k_memory_attributes);
dismount:
	NtFsControlFile(volume, 0, 0, 0, &io, FSCTL_DISMOUNT_VOLUME, 0, 0, 0, 0);
	NtClose(volume);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}
