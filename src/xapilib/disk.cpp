// Volumes of the disk: checking them, their size and free space, and formatting. Begin with XapiFormatFATVolumeEx, which formats
// a volume and shows how one is built. XapiFormatFATVolume only checks one, in spite of its name.
// @flags /O1 /Oi
#include "xapi_lib.h"

// A cluster is the piece in which a volume gives disk space to files.
#define k_data_cluster_size 0x4000             // bytes, on the partitions of the dashboard and of the titles

#define k_volume_magic 0x58544146              // 'FATX'
#define k_small_entries_limit 0xfff0           // an allocation table with fewer entries than this has entries of 16 bits, else of 32

struct s_volume_header                       // what stands at the beginning of a volume
{
	DWORD magic;                             // k_volume_magic
	DWORD volume_number;                     // 0x4: the lower half of the time at which it was formatted
	DWORD sectors_per_cluster;               // 0x8
	DWORD root_cluster;                      // 0xc: the first cluster of the root folder; clusters are counted from 1
	WORD field_10;                           // 0
};
CHECK_SIZE(s_volume_header, 0x14);

// Checks that a volume can be opened and that its clusters have this size in bytes. Returns 0 if so, STATUS_UNRECOGNIZED_VOLUME
// if they have another one, or the status of what failed.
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

// Checks that a volume can be used and has clusters of 16,384 bytes. Formats nothing, in spite of its name.
// @retail 0x2d1b3d
NTSTATUS WINAPI XapiFormatFATVolume(OBJECT_STRING *name)
{
	return XapiValidateDiskPartitionEx(name, k_data_cluster_size);
}

// Writes the free and the whole space of a disk, in bytes. What the caller may use (`available`) and what is free are the same
// here. A result that is not wanted may be 0. Returns FALSE on failure; the results are not written then.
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
	if (!win32_result(status))
		return FALSE;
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

// Returns the number of bytes in a cluster of a disk, or 0 with the last error on failure.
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
	if (!win32_result(status))
		return 0;
	return information.BytesPerSector * information.SectorsPerAllocationUnit;
}

// Returns the number of the lowest bit that is set, counted from 0. Undefined if none is set.
// @retail 0x2d6c00
CCHAR __fastcall lowest_bit_number(DWORD bits)
{
	__asm bsf eax, ecx
}

// Formats a volume: writes a header, an allocation table and an empty root folder, then makes the kernel forget what it knows of
// the volume, also if a write has failed. The allocation table has an entry for each cluster, which says where a file goes on.
// `cluster_size` is in bytes and must be a multiple of the block that is written at once: 4,096 bytes, or more if a sector is
// longer. A smaller number counts as one block. Returns FALSE on failure, with ERROR_DISK_FULL if the volume is too small.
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
	DWORD *block;                            // what is written, `block_size` bytes at once

	InitializeObjectAttributes(&attributes, name, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenFile(&volume, SYNCHRONIZE | FILE_READ_DATA | FILE_WRITE_DATA, &attributes, &io, 0,
		FILE_SYNCHRONOUS_IO_ALERT | FILE_NO_INTERMEDIATE_BUFFERING);
	if (!win32_result(status))
		return FALSE;
	// how long a sector and the partition are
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

	// The sizes of the three parts, all in bytes. `block_size` is what is written at once: a page, or whole pages if a sector is longer.
	// `size` is what the parts before leave.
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
	table_size = (DWORD)(size / cluster_size) + 1;             // first the number of entries, one for each cluster and entry 0; then bytes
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

	// the header: its fields, 0xff up to the end of the block, and zeros in further blocks
	block = (DWORD *)title_allocate_012280(block_size, k_memory_attributes);
	if (block == 0)
	{
		NtClose(volume);
		XapiSetLastNTError(STATUS_INSUFFICIENT_RESOURCES);
		return FALSE;
	}
	s_volume_header *header = (s_volume_header *)block;
	memset(block, 0xff, block_size);
	header->magic = k_volume_magic;
	header->root_cluster = 1;
	header->sectors_per_cluster = (UCHAR)(cluster_size >> sector_shift);   // as in the original only one byte: 256 sectors become 0
	header->field_10 = 0;
	KeQuerySystemTime(&time);
	header->volume_number = time.LowPart;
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

	// the allocation table: only the first two entries are not 0
	memset(block, 0, block_size);
	offset.QuadPart = header_size;
	left = table_size;
	if (small_entries)
	{
		((WORD *)block)[0] = 0xfff8;                           // entry 0 belongs to no cluster and tells the kind of disk
		((WORD *)block)[1] = 0xffff;                           // the root folder ends with its first cluster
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
		memset(block, 0, 2 * sizeof(DWORD));                   // the two entries
		offset.QuadPart += block_size;
		left -= block_size;
	} while (left != 0);

	// the root folder, one cluster: 0xff stands for an empty folder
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
	title_free_0122c0(block, k_memory_attributes);
dismount:
	NtFsControlFile(volume, 0, 0, 0, &io, FSCTL_DISMOUNT_VOLUME, 0, 0, 0, 0);
	NtClose(volume);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}
