// Volumes of the disk: checking them, their size and free space, and formatting. Begin with XapiFormatFATVolumeEx, which formats
// a volume and shows how one is built. XapiFormatFATVolume only checks one, in spite of its name.
// @flags /O1 /Oi
#include "xapi_lib.h"

// A cluster is the piece in which a volume gives disk space to files.
#define k_data_cluster_size 0x4000             // bytes, on the partitions of the dashboard and of the titles

#define k_volume_magic 0x58544146              // 'FATX'
#define k_small_entries_limit 0xfff0           // an allocation table with fewer entries than this has entries of 16 bits, else of 32
#define k_disk_kind_entry 0xfffffff8           // entry 0 of the table, which belongs to no cluster: a fixed disk. A small entry has the lower half
#define k_last_cluster_entry 0xffffffff        // the entry of a cluster with which a file ends; the lower half in a small one

struct s_volume_header                       // what is at the beginning of a volume
{
	DWORD magic;                             // k_volume_magic
	DWORD volume_number;                     // 0x4: the lower half of the time at which it was formatted
	DWORD sectors_per_cluster;               // 0x8
	DWORD root_cluster;                      // 0xc: the first cluster of the root folder; clusters are counted from 1
	WORD field_10;                           // 0x10: set to 0; nothing here reads it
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

// Asks the kernel for the sizes of the disk on which `path` is. On failure returns `failure` from the function. As an inline function
// this gives other code.
#define QUERY_DISK_SIZE(path, failure) \
	set_path(&attributes, &name, path, ObDosDevicesDirectory()); \
	status = NtOpenFile(&file, k_read_directory, &attributes, &io, k_share_read_write, k_open_for_sizes); \
	if (!NT_SUCCESS(status)) \
	{ \
		XapiSetLastNTError(status); \
		if (GetLastError() == ERROR_FILE_NOT_FOUND) \
			SetLastError(ERROR_PATH_NOT_FOUND); \
		return failure; \
	} \
	status = NtQueryVolumeInformationFile(file, &io, &information, sizeof(information), FileFsSizeInformation); \
	NtClose(file); \
	if (!win32_result(status)) \
		return failure;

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

	QUERY_DISK_SIZE(path, FALSE)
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

	QUERY_DISK_SIZE(path, 0)
	return information.BytesPerSector * information.SectorsPerAllocationUnit;
}

// Returns the number of the lowest bit that is set, counted from 0. Undefined if none is set.
// @retail 0x2d6c00
CCHAR __fastcall lowest_bit_number(DWORD bits)
{
	__asm bsf eax, ecx
}

// Asks the driver of a volume a question, an IOCTL_ number. On failure this closes the volume, sets the last error and returns FALSE
// from the function. As an inline function it gives other code.
#define ASK_VOLUME(question, answer) \
	status = NtDeviceIoControlFile(volume, 0, 0, 0, &io, question, 0, 0, &answer, sizeof(answer)); \
	if (!NT_SUCCESS(status)) \
	{ \
		NtClose(volume); \
		XapiSetLastNTError(status); \
		return FALSE; \
	}

// Works out how long the header and the allocation table of a new volume are and whether the entries of the table have 16 bits. All sizes
// are in bytes. `block_size` is what is written at once: a page, or whole pages if a sector is longer; a smaller `cluster_size` becomes one
// block. The table gets entries for the whole partition, a few more than there are clusters behind it. Returns FALSE with ERROR_DISK_FULL,
// and closes the volume, if the two and one cluster do not fit. With the parameters in another order the caller's registers differ.
__forceinline BOOL find_sizes(HANDLE volume, const DISK_GEOMETRY &geometry, const PARTITION_INFORMATION &partition, ULONG &cluster_size,
	DWORD &header_size, DWORD &table_size, DWORD &block_size, BOOLEAN &small_entries)
{
	__int64 bytes_left;                      // the whole partition at first, then what the parts before leave of it
	block_size = (geometry.BytesPerSector + (PAGE_SIZE - 1)) & ~(PAGE_SIZE - 1);
	if (cluster_size < block_size)
		cluster_size = block_size;
	header_size = PAGE_SIZE;
	if (block_size > header_size)
		header_size = block_size;
	bytes_left = partition.PartitionLength.QuadPart;
	if (header_size >= (unsigned __int64)bytes_left)
	{
		NtClose(volume);
		SetLastError(ERROR_DISK_FULL);
		return FALSE;
	}
	table_size = (DWORD)(bytes_left / cluster_size) + 1;       // first the number of entries, one for each cluster and entry 0; then bytes
	if (table_size < k_small_entries_limit)
	{
		table_size *= sizeof(WORD);
		small_entries = TRUE;
	}
	else
	{
		table_size *= sizeof(DWORD);
		small_entries = FALSE;
	}
	table_size = (table_size + block_size - 1) & ~(block_size - 1);
	bytes_left -= header_size;
	if (table_size > (unsigned __int64)bytes_left)
	{
		NtClose(volume);
		SetLastError(ERROR_DISK_FULL);
		return FALSE;
	}
	bytes_left -= table_size;
	if (cluster_size > (unsigned __int64)bytes_left)
	{
		NtClose(volume);
		SetLastError(ERROR_DISK_FULL);
		return FALSE;
	}
	return TRUE;
}

// Writes the only two entries of the allocation table that are not 0 to the front of a block: the kind of the disk, and the root folder,
// which ends with its first cluster.
__forceinline void begin_table(DWORD *block, BOOLEAN small_entries)
{
	if (small_entries)
	{
		((WORD *)block)[0] = (WORD)k_disk_kind_entry;
		((WORD *)block)[1] = (WORD)k_last_cluster_entry;
	}
	else
	{
		block[0] = k_disk_kind_entry;
		block[1] = k_last_cluster_entry;
	}
}

// Formats a volume: writes a header, an allocation table and an empty root folder, then asks the kernel to forget what it knows of
// the volume, also if a write has failed; whether it does is not looked at. The allocation table has an entry for each cluster,
// which says where a file goes on.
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
	BOOLEAN small_entries;
	DWORD *block;                            // what is written, `block_size` bytes at once

	InitializeObjectAttributes(&attributes, name, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenFile(&volume, SYNCHRONIZE | FILE_READ_DATA | FILE_WRITE_DATA, &attributes, &io, 0,
		FILE_SYNCHRONOUS_IO_ALERT | FILE_NO_INTERMEDIATE_BUFFERING);
	if (!win32_result(status))
		return FALSE;
	// how long a sector and the partition are
	ASK_VOLUME(IOCTL_DISK_GET_DRIVE_GEOMETRY, geometry)
	sector_shift = (UCHAR)lowest_bit_number(geometry.BytesPerSector);
	ASK_VOLUME(IOCTL_DISK_GET_PARTITION_INFO, partition)
	if (!find_sizes(volume, geometry, partition, cluster_size, header_size, table_size, block_size, small_entries))
		return FALSE;

	// the header, which is one block: its fields, and 0xff up to the end
	block = (DWORD *)XMemAlloc(block_size, k_memory_attributes);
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
	// as in the original the number of sectors in a cluster is cut to one byte: 256 of them, 128 KB with sectors of 512 bytes, are noted as 0
	header->sectors_per_cluster = (UCHAR)(cluster_size >> sector_shift);
	header->field_10 = 0;
	KeQuerySystemTime(&time);
	header->volume_number = time.LowPart;
	offset.QuadPart = 0;
	left = header_size;
	// Write the header first and fill the rest of its reserved space with zeros.
	do
	{
		status = NtWriteFile(volume, 0, 0, 0, &io, block, block_size, &offset);
		if (!NT_SUCCESS(status))
		{
			XMemFree(block, k_memory_attributes);
			goto dismount;
		}
		memset(block, 0, block_size);
		offset.QuadPart += block_size;
		left -= block_size;
	} while (left != 0);

	// the allocation table
	memset(block, 0, block_size);
	offset.QuadPart = header_size;
	left = table_size;
	begin_table(block, small_entries);
	do
	{
		status = NtWriteFile(volume, 0, 0, 0, &io, block, block_size, &offset);
		if (!NT_SUCCESS(status))
			goto done;
		memset(block, 0, 2 * sizeof(DWORD));                   // the two entries, which only the first block has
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
done:               // A table or root write error still leaves the buffer to free.
	XMemFree(block, k_memory_attributes);
dismount:           // A header write error arrives here with the buffer already freed.
	NtFsControlFile(volume, 0, 0, 0, &io, FSCTL_DISMOUNT_VOLUME, 0, 0, 0, 0);
	NtClose(volume);
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}
