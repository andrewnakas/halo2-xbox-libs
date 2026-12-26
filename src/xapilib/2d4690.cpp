// Base library: sections of the executable, free space of a disk, and the choice of a partition for the utility drive.
// @flags /O1 /Oi
#include "xapi_lib.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);

	extern DWORD data_461d80;                // the entry of the cache table that drive Z: uses
	extern OBJECT_STRING data_411cb4;        // the whole disk
}

// ---- sections of the executable

HANDLE WINAPI XGetSectionHandleA(const char *name)
{
	OBJECT_STRING wanted, found;
	XBE_SECTION_HEADER *section, *end;

	RtlInitAnsiString(&wanted, name);
	section = EXECUTABLE->sections;
	end = section + EXECUTABLE->section_count;
	for (; section < end; section++)
	{
		RtlInitAnsiString(&found, (const char *)section->SectionName);
		if (RtlEqualString(&wanted, &found, TRUE))
			return section;
	}
	SetLastError(1168);
	return INVALID_HANDLE_VALUE;
}

void *WINAPI XLoadSectionByHandle(HANDLE section)
{
	NTSTATUS status = XeLoadSection((XBE_SECTION_HEADER *)section);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return 0;
	}
	return (void *)((XBE_SECTION_HEADER *)section)->VirtualAddress;
}

BOOL WINAPI XFreeSectionByHandle(HANDLE section)
{
	NTSTATUS status = XeUnloadSection((XBE_SECTION_HEADER *)section);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	return TRUE;
}

extern "C" void *WINAPI function_2d57d3(const char *name)
{
	HANDLE section = XGetSectionHandleA(name);
	if (section != INVALID_HANDLE_VALUE)
		return XLoadSectionByHandle(section);
	return 0;
}

extern "C" BOOL WINAPI function_2d57ee(const char *name)
{
	HANDLE section = XGetSectionHandleA(name);
	if (section != INVALID_HANDLE_VALUE)
		return XFreeSectionByHandle(section);
	return FALSE;
}

DWORD WINAPI XGetSectionSize(HANDLE section)
{
	return ((XBE_SECTION_HEADER *)section)->VirtualSize;
}

DWORD WINAPI XGetParentalControlSetting(void)
{
	ULONG type, value;
	if (NT_SUCCESS(function_2d6f9c(XC_P_CONTROL_GAMES, &type, &value, sizeof(value), 0)))
		return value;
	return 0;
}

// ---- disks

BOOL WINAPI GetDiskFreeSpaceExA(const char *path, ULARGE_INTEGER *available, ULARGE_INTEGER *total, ULARGE_INTEGER *free)
{
	FILE_FS_SIZE_INFORMATION information;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	OBJECT_STRING name;
	HANDLE file;
	NTSTATUS status;
	DWORD cluster_size;
	unsigned __int64 free_bytes, total_bytes;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtOpenFile(&file, 0x100001, &attributes, &io, 3, 0x800021);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		if (GetLastError() == 2)
			SetLastError(3);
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

// the title keeps its partition; else one that no entry names, else the one used longest ago
NTSTATUS WINAPI XapiSelectCachePartition(BOOL secondary, DWORD *result, BOOL *format)
{
	BYTE sector[512];
	s_cache_table *table = (s_cache_table *)sector;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	LARGE_INTEGER offset;
	HANDLE disk;
	NTSTATUS status;
	DWORD title_id = EXECUTABLE->certificate->title_id;
	DWORD count, last, partition, found, i, p;

	InitializeObjectAttributes(&attributes, &data_411cb4, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenFile(&disk, 0xc0100000, &attributes, &io, 3, 0x10);
	if (NT_SUCCESS(status))
	{
		offset.LowPart = 0x800;
		offset.HighPart = 0;
		status = NtReadFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
		if (NT_SUCCESS(status))
		{
			found = HalDiskCachePartitionCount - 1;
			if (table->magic != CACHE_TABLE_MAGIC || table->end != CACHE_TABLE_END || table->version != 2)
			{
				memset(table, 0, sizeof(sector));
				table->magic = CACHE_TABLE_MAGIC;
				table->version = 2;
				table->end = CACHE_TABLE_END;
			}
			*format = TRUE;
			count = HalDiskCachePartitionCount;
			if (count > CACHE_PARTITIONS)
				count = CACHE_PARTITIONS;
			last = count - 1;
			partition = 0;
			for (i = 0; i < count; i++)
			{
				if (title_id == table->entries[i].title_id && table->entries[i].valid)
				{
					partition = table->entries[i].partition + FIRST_CACHE_PARTITION;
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
						if (table->entries[i].valid && table->entries[i].partition == p)
							break;
					if (i == count)
						partition = p + FIRST_CACHE_PARTITION;
				}
				if (partition == 0)
					partition = table->entries[last].partition + FIRST_CACHE_PARTITION;
			}
			if (partition >= count + FIRST_CACHE_PARTITION)
				partition = count + FIRST_CACHE_PARTITION - 1;
			*result = partition;
			data_461d80 = secondary ? last : 0;
			if (data_461d80 < found)
				memmove(&table->entries[1], &table->entries[0], found * sizeof(table->entries[0]));
			else if (data_461d80 > found)
				memmove(&table->entries[found], &table->entries[found + 1], (last - found) * sizeof(table->entries[0]));
			table->entries[data_461d80].title_id = title_id;
			table->entries[data_461d80].partition = partition - FIRST_CACHE_PARTITION;
			table->entries[data_461d80].valid = secondary == 0;
			NtWriteFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
		}
		NtClose(disk);
	}
	return status;
}
