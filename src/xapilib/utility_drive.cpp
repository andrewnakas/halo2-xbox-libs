// The utility drives Z: and N:, for temporary files. All titles share a number of partitions of the disk, the cache partitions,
// and a table on the disk says which title has which one (s_cache_table). Begin with XMountUtilityDrive.
// @flags /O1 /Oi
#include "xapi_lib.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);

	extern DWORD g_utility_drive_entry;                       // the entry of the cache table that was chosen for drive Z:; -1 before that
	extern OBJECT_STRING g_whole_disk;                        // "\\Device\\Harddisk0\\partition0": the whole disk
	extern DWORD g_secondary_drive_entry;                     // the entry of the cache table that was chosen for drive N:; -1 if there is none
	extern OBJECT_STRING g_drive_z;                           // "\\??\\Z:", the utility drive
	extern OBJECT_STRING g_drive_n;                           // "\\??\\N:", the secondary utility drive
}

// The bytes in a cluster of a utility drive, as the title's executable wants them: the smallest number, or twice, four or eight times that
#define k_smallest_cluster 0x4000
#define CLUSTER_SIZE (k_smallest_cluster << (EXECUTABLE->flags >> k_executable_cluster_shift))
#define k_partition_path "\\Device\\Harddisk0\\Partition%d\\"
#define k_no_entry 0xffffffff

// Opens the whole disk, for the table of the cache partitions. The caller closes it. Returns the kernel's status.
__forceinline NTSTATUS open_whole_disk(HANDLE *disk, IO_STATUS_BLOCK *io)
{
	OBJECT_ATTRIBUTES attributes;
	InitializeObjectAttributes(&attributes, &g_whole_disk, OBJ_CASE_INSENSITIVE, 0, 0);
	return NtOpenFile(disk, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &attributes, io, k_share_read_write, FILE_SYNCHRONOUS_IO_ALERT);
}

// Reads the table of the cache partitions from the whole disk into `sector`, which is k_sector_size bytes long. `offset` gets its place,
// for writing it back. Returns the kernel's status.
__forceinline NTSTATUS read_cache_table(HANDLE disk, IO_STATUS_BLOCK *io, BYTE *sector, LARGE_INTEGER *offset)
{
	offset->LowPart = k_cache_table_offset;
	offset->HighPart = 0;
	return NtReadFile(disk, 0, 0, 0, io, sector, k_sector_size, offset);
}

// Says whether the sector holds a table of cache partitions, by its two marks and its version.
__forceinline BOOL is_cache_table(const s_cache_table *table)
{
	return table->magic == k_cache_table_magic && table->end == k_cache_table_end && table->version == k_cache_table_version;
}

// Says whether one of the `count` entries is valid and names this cache partition.
__forceinline BOOL is_taken(s_cache_partition *entries, DWORD count, DWORD partition)
{
	DWORD i;
	for (i = 0; i < count; i++)
		if (entries[i].valid && entries[i].partition == partition)
			break;
	return i != count;
}

// Makes the two names of a partition: `root` with the backslash at the end of `path`, `volume` without it.
__forceinline void set_partition_names(OBJECT_STRING *root, OBJECT_STRING *volume, const char *path)
{
	RtlInitAnsiString(root, path);
	RtlInitAnsiString(volume, path);
	volume->Length--;
}

// Chooses the cache partition for drive Z: and notes the choice in the table on the disk. The title keeps the partition that a
// valid entry of the table gives it. Else it gets the last one that no valid entry names, or if there is none, the one of the last
// entry, which was used longest ago. `result` is the number of the partition on the disk. `format` says whether it must be formatted:
// FALSE if the title had a valid entry, even if that names a partition that this disk does not have and the last one is taken
// instead. With `temporary` the title's entry goes to the end of the table and is not valid, so that another title can take the
// partition; else it goes to the front. Returns the status of opening and reading the disk. That the table could not be written is not
// noticed.
// @retail 0x2d592c
NTSTATUS WINAPI XapiSelectCachePartition(BOOL temporary, DWORD *result, BOOL *format)
{
	BYTE sector[k_sector_size];
	s_cache_table *table = (s_cache_table *)sector;
	s_cache_partition *entries = table->entries;
	IO_STATUS_BLOCK io;
	LARGE_INTEGER offset;
	HANDLE disk;
	NTSTATUS status;
	DWORD title_id = EXECUTABLE->certificate->title_id;
	DWORD count, last, partition, replaced, i, candidate;

	status = open_whole_disk(&disk, &io);
	if (NT_SUCCESS(status))
	{
		status = read_cache_table(disk, &io, sector, &offset);
		if (NT_SUCCESS(status))
		{
			// the entry that makes room for the new one: the title's own, or else the last. As in the original that number is not limited to
			// k_most_cache_partitions, as `count` is below: with more partitions the entries are moved past the end of the table
			replaced = HalDiskCachePartitionCount - 1;
			// if there is no table, begins an empty one
			if (!is_cache_table(table))
			{
				memset(table, 0, sizeof(sector));
				table->magic = k_cache_table_magic;
				table->version = k_cache_table_version;
				table->end = k_cache_table_end;
			}
			*format = TRUE;
			count = HalDiskCachePartitionCount;
			if (count > k_most_cache_partitions)
				count = k_most_cache_partitions;
			last = count - 1;
			partition = 0;                   // none yet
			// the partition that the title has already
			for (i = 0; i < count; i++)
			{
				if (title_id == entries[i].title_id && entries[i].valid)
				{
					partition = entries[i].partition + k_first_cache_partition;
					replaced = i;
					*format = FALSE;
					break;
				}
			}
			if (partition == 0)
			{
				// the last one that no valid entry names
				for (candidate = 0; candidate < count; candidate++)
				{
					if (!is_taken(entries, count, candidate))
						partition = candidate + k_first_cache_partition;
				}
				if (partition == 0)
					partition = entries[last].partition + k_first_cache_partition;
			}
			// the table may name a partition that this disk does not have
			if (partition >= count + k_first_cache_partition)
				partition = count + k_first_cache_partition - 1;
			*result = partition;
			// moves the entries between the two places by one and writes the title's entry into its new place
			g_utility_drive_entry = temporary ? last : 0;
			if (g_utility_drive_entry < replaced)
				memmove(&entries[1], &entries[0], replaced * sizeof(entries[0]));
			else if (g_utility_drive_entry > replaced)
				memmove(&entries[replaced], &entries[replaced + 1], (last - replaced) * sizeof(entries[0]));
			entries[g_utility_drive_entry].title_id = title_id;
			entries[g_utility_drive_entry].partition = partition - k_first_cache_partition;
			entries[g_utility_drive_entry].valid = temporary == 0;
			NtWriteFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
		}
		NtClose(disk);
	}
	return status;
}

// Connects drive Z: with a partition for temporary files. The partition is formatted if `format` is set, if the title did not
// have it before, or if it cannot be used. With `format` the title's entry in the table is only temporary, as the content is not
// kept anyway. Returns FALSE on failure.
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
		set_partition_names(&root, &volume, path);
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

// Formats drive Z: once more. Returns FALSE on failure, also if the drive is not connected.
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
	if (!win32_result(status))
		return FALSE;
	target.Buffer = path;
	target.MaximumLength = sizeof(path);
	status = NtQuerySymbolicLinkObject(link, &target, &length);
	NtClose(link);
	if (!win32_result(status))
		return FALSE;
	return XapiFormatFATVolumeEx(&target, CLUSTER_SIZE);
}

// Connects drive N: with a second partition for temporary files, which is always formatted. Drive N: gets the last entry of the
// table, or the one before it if drive Z: has the last. Its partition is the last one, other than that of drive Z:, that no valid
// entry names, or if there is none, the one that its entry names already. The entry becomes not valid, so that another title can
// take the partition. Returns FALSE on failure, also if no partition was chosen for drive Z: yet or if the disk has no table.
// That the table could not be written is not noticed. As in the original it returns TRUE without having connected drive N: if the
// check of the new volume ends with a mere warning, because the connection asks for success and the result only for an error.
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
		LARGE_INTEGER offset;
		HANDLE disk;
		DWORD title_id = EXECUTABLE->certificate->title_id;
		DWORD count, last, primary, candidate;   // `primary`: the partition of drive Z:, counted from 0 like `candidate`

		// the table, in which drive Z: must have its entry already
		if (g_utility_drive_entry == k_no_entry)
		{
			XapiSetLastNTError(STATUS_UNSUCCESSFUL);
			return FALSE;
		}
		status = open_whole_disk(&disk, &io);
		if (NT_SUCCESS(status))
		{
			status = read_cache_table(disk, &io, sector, &offset);
			if (NT_SUCCESS(status))
			{
				count = HalDiskCachePartitionCount;
				last = count - 1;                // as in the original this is taken before the count is limited: with more than k_most_cache_partitions the entry for drive N: is outside of the table
				if (count > k_most_cache_partitions)
					count = k_most_cache_partitions;
				if (is_cache_table(table))
				{
					// The last partition that no valid entry names, other than that of drive Z:. The table counts from 0; `partition` is the
					// number on the disk, so that 0 means none yet.
					primary = entries[g_utility_drive_entry].partition;
					for (candidate = 0; candidate < count; candidate++)
					{
						if (primary != candidate)
						{
							if (!is_taken(entries, count, candidate))
								partition = candidate + k_first_cache_partition;
						}
					}
					// the last entry is for drive N:, or the one before it if drive Z: has the last; without a free partition its own is taken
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
	// formats the partition, checks it, and connects the drive with it
	if (partition != 0)
	{
		char path[k_path_size];
		OBJECT_STRING root, volume;
		ULONG cluster_size = CLUSTER_SIZE;
		_snprintf(path, sizeof(path), k_partition_path, partition);
		set_partition_names(&root, &volume, path);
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
