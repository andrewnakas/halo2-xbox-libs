// The utility drives Z: and N:, for temporary files. All titles share a number of partitions; a table on the disk says who used
// which one last (s_cache_table). Begin with XMountUtilityDrive.
// @flags /O1 /Oi
#include "xapi_lib.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);

	extern DWORD g_utility_drive_entry;                       // the entry of the cache table that drive Z: uses; -1 before it is mounted
	extern OBJECT_STRING g_whole_disk;                        // "\\Device\\Harddisk0\\partition0"
	extern DWORD g_secondary_drive_entry;                     // the same for the secondary drive; -1 if there is none
	extern OBJECT_STRING g_drive_z;                           // "\\??\\Z:", the utility drive
	extern OBJECT_STRING g_drive_n;                           // "\\??\\N:", the secondary utility drive
}

#define CLUSTER_SIZE (0x4000 << (EXECUTABLE->flags >> k_executable_cluster_shift))   // of the utility drives, in bytes
#define k_partition_path "\\Device\\Harddisk0\\Partition%d\\"

#define k_no_entry 0xffffffff

// Chooses the partition for the utility drive and notes it in the table on the disk. The title keeps the one that it had; else
// it gets one that no valid entry names, else the one used longest ago. `format` says whether that must be formatted. If the content
// is `temporary`, the title's entry goes to the end of the table and is not valid, so the partition is the next to be taken.
// @retail 0x2d592c
NTSTATUS WINAPI XapiSelectCachePartition(BOOL temporary, DWORD *result, BOOL *format)
{
	BYTE sector[k_sector_size];
	s_cache_table *table = (s_cache_table *)sector;
	s_cache_partition *entries = table->entries;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	LARGE_INTEGER offset;
	HANDLE disk;
	NTSTATUS status;
	DWORD title_id = EXECUTABLE->certificate->title_id;
	DWORD count, last, partition, found, i, p;

	InitializeObjectAttributes(&attributes, &g_whole_disk, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenFile(&disk, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &attributes, &io, k_share_read_write, FILE_SYNCHRONOUS_IO_ALERT);
	if (NT_SUCCESS(status))
	{
		offset.LowPart = k_cache_table_offset;
		offset.HighPart = 0;
		status = NtReadFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
		if (NT_SUCCESS(status))
		{
			found = HalDiskCachePartitionCount - 1;   // the entry that makes room; as in the original not limited to k_cache_partitions
			if (table->magic != k_cache_table_magic || table->end != k_cache_table_end || table->version != k_cache_table_version)
			{
				memset(table, 0, sizeof(sector));
				table->magic = k_cache_table_magic;
				table->version = k_cache_table_version;
				table->end = k_cache_table_end;
			}
			*format = TRUE;
			count = HalDiskCachePartitionCount;
			if (count > k_cache_partitions)
				count = k_cache_partitions;
			last = count - 1;
			partition = 0;
			for (i = 0; i < count; i++)
			{
				if (title_id == entries[i].title_id && entries[i].valid)
				{
					partition = entries[i].partition + k_first_cache_partition;
					found = i;
					*format = FALSE;
					break;
				}
			}
			if (partition == 0)
			{
				for (p = 0; p < count; p++)
				{
					for (i = 0; i < count; i++)
						if (entries[i].valid && entries[i].partition == p)
							break;
					if (i == count)
						partition = p + k_first_cache_partition;
				}
				if (partition == 0)
					partition = entries[last].partition + k_first_cache_partition;
			}
			if (partition >= count + k_first_cache_partition)
				partition = count + k_first_cache_partition - 1;
			*result = partition;
			g_utility_drive_entry = temporary ? last : 0;
			if (g_utility_drive_entry < found)
				memmove(&entries[1], &entries[0], found * sizeof(entries[0]));
			else if (g_utility_drive_entry > found)
				memmove(&entries[found], &entries[found + 1], (last - found) * sizeof(entries[0]));
			entries[g_utility_drive_entry].title_id = title_id;
			entries[g_utility_drive_entry].partition = partition - k_first_cache_partition;
			entries[g_utility_drive_entry].valid = temporary == 0;
			NtWriteFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
		}
		NtClose(disk);
	}
	return status;
}

// Connects drive Z: with a partition for temporary files, which is formatted if `format` is set, if another title had it or if
// it is not usable. FALSE on failure.
// @retail 0x2d5b77
extern "C" BOOL WINAPI XMountUtilityDrive(BOOL format)
{
	char path[k_path_size];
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
			_snprintf(path, sizeof(path), k_partition_path, partition);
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
			status = IoCreateSymbolicLink(&g_drive_z, &volume);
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

// Formats drive Z: again. FALSE on failure, and if it is not mounted.
// @retail 0x2d5c7c
extern "C" BOOL WINAPI XFormatUtilityDrive(void)
{
	char path[k_path_size];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING target;
	ULONG length;
	HANDLE link;
	NTSTATUS status;

	InitializeObjectAttributes(&attributes, &g_drive_z, OBJ_CASE_INSENSITIVE, 0, 0);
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

// Connects drive N: with a second partition for temporary files and formats it. Its entry in the table is not valid, so the next title
// that needs a partition can take it. Drive Z: must be mounted already. FALSE on failure.
// @retail 0x2d5d0a
extern "C" BOOL WINAPI XMountSecondaryUtilityDrive(void)
{
	IO_STATUS_BLOCK io;
	NTSTATUS status;
	DWORD partition = 0;

	{
		BYTE sector[k_sector_size];
		s_cache_table *table = (s_cache_table *)sector;
		s_cache_partition *entries = table->entries;
		OBJECT_ATTRIBUTES attributes;
		LARGE_INTEGER offset;
		HANDLE disk;
		DWORD title_id = EXECUTABLE->certificate->title_id;
		DWORD count, last, primary, p, i;

		if (g_utility_drive_entry == k_no_entry)
		{
			XapiSetLastNTError(STATUS_UNSUCCESSFUL);
			return FALSE;
		}
		InitializeObjectAttributes(&attributes, &g_whole_disk, OBJ_CASE_INSENSITIVE, 0, 0);
		status = NtOpenFile(&disk, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &attributes, &io, k_share_read_write, FILE_SYNCHRONOUS_IO_ALERT);
		if (NT_SUCCESS(status))
		{
			offset.LowPart = k_cache_table_offset;
			offset.HighPart = 0;
			status = NtReadFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
			if (NT_SUCCESS(status))
			{
				count = HalDiskCachePartitionCount;
				last = count - 1;                // as in the original: before the count is limited
				if (count > k_cache_partitions)
					count = k_cache_partitions;
				if (table->magic == k_cache_table_magic && table->end == k_cache_table_end && table->version == k_cache_table_version)
				{
					primary = entries[g_utility_drive_entry].partition;
					for (p = 0; p < count; p++)
					{
						if (primary != p)
						{
							for (i = 0; i < count; i++)
								if (entries[i].valid && entries[i].partition == p)
									break;
							if (i == count)
								partition = p + k_first_cache_partition;
						}
					}
					if (g_utility_drive_entry == last)
						g_secondary_drive_entry = last - 1;
					else
						g_secondary_drive_entry = last;
					if (partition == 0)
						partition = entries[g_secondary_drive_entry].partition + k_first_cache_partition;
					else
						entries[g_secondary_drive_entry].partition = partition - k_first_cache_partition;
					entries[g_secondary_drive_entry].valid = 0;
					entries[g_secondary_drive_entry].title_id = title_id;
					NtWriteFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
				}
				else
					status = STATUS_INTERNAL_DB_CORRUPTION;
			}
			NtClose(disk);
		}
	}
	if (partition != 0)
	{
		char path[k_path_size];
		OBJECT_STRING root, volume;
		ULONG cluster_size = CLUSTER_SIZE;
		_snprintf(path, sizeof(path), k_partition_path, partition);
		RtlInitAnsiString(&root, path);
		RtlInitAnsiString(&volume, path);
		volume.Length--;
		if (XapiFormatFATVolumeEx(&volume, cluster_size))
		{
			status = XapiValidateDiskPartitionEx(&root, cluster_size);
			if (NT_SUCCESS(status))
				status = IoCreateSymbolicLink(&g_drive_n, &volume);
		}
		else
		{
			g_secondary_drive_entry = k_no_entry;
			return FALSE;
		}
	}
	if (NT_ERROR(status))
	{
		g_secondary_drive_entry = k_no_entry;
		XapiSetLastNTError(status);
		return FALSE;
	}
	return TRUE;
}
