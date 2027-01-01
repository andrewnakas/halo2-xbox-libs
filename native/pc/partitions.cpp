// The parts of the disk, as the base library asks for them: how large they are, how much room is free, and how one is emptied. Begin with find_place in
// paths.cpp, which says where each lies on the PC.
#include "parts.h"

const dword k_sector = 512;                             // bytes: in such pieces the disk is read

// ---- what is known of one

struct s_volume_head { char magic[4]; dword number, sectors_in_cluster; };         // the first bytes of a partition that was formatted

// Reads the first bytes of a partition. Returns false if nobody has formatted it: then it is one with files from the start.
static bool read_head(const s_place *place, s_volume_head *head)
{
	char path[k_path_size];
	dword moved = 0;
	s_system_file *bytes;

	if (!partition_file(place->console_path, path) || system_file_open(path, false, &bytes) != _answer_good)
		return false;
	system_file_read(bytes, 0, head, sizeof(*head), &moved);
	system_file_close(bytes);
	return moved == sizeof(*head) && memcmp(head->magic, "FATX", sizeof(head->magic)) == 0;
}

// The number of a partition on the disk, of which 0 is the whole disk, or -1 for the disc.
static long number_of(const s_place *place)
{
	return place->is_disc ? -1 : place->console_path[strlen(place->console_path) - 1] - '0';
}

extern "C"
{
	// Tells how many clusters a partition has and how many are free: the room of the PC's disk, in clusters of the console.
	NTSTATUS NTAPI NtQueryVolumeInformationFile(HANDLE handle, PIO_STATUS_BLOCK io, PVOID information, ULONG size, FS_INFORMATION_CLASS kind)
	{
		const s_place *place = place_behind(handle);
		FILE_FS_SIZE_INFORMATION *room = (FILE_FS_SIZE_INFORMATION *)information;
		s_volume_head head;
		int64 total, left;

		if (place == 0)
			return STATUS_INVALID_HANDLE;
		if (kind != FileFsSizeInformation)
			return STATUS_INVALID_PARAMETER;
		const int64 cluster = read_head(place, &head) ? head.sectors_in_cluster * k_sector : k_cluster;
		system_room(place->path, &total, &left);
		room->TotalAllocationUnits.QuadPart = total / cluster;
		room->AvailableAllocationUnits.QuadPart = left / cluster;
		room->SectorsPerAllocationUnit = (ULONG)(cluster / k_sector);
		room->BytesPerSector = k_sector;
		return finish_call(io, STATUS_SUCCESS, size);
	}

	// Tells the geometry of the disk, or how large a partition is: 750 MB, as on the console those for temporary files, and 8 GB for the whole disk.
	NTSTATUS NTAPI NtDeviceIoControlFile(HANDLE handle, HANDLE, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK io, ULONG code, PVOID, ULONG, PVOID answer, ULONG size)
	{
		const dword k_heads = 255, k_sectors = 63;      // heads and sectors per track for the simulated disk
		const MEDIA_TYPE k_fixed_disk = (MEDIA_TYPE)12; // FixedMedia of Win32
		const s_place *place = place_behind(handle);

		if (place == 0 || !place->is_partition)
			return STATUS_INVALID_HANDLE;
		const int64 bytes = number_of(place) == 0 ? (int64)8 << 30 : 750 << 20;
		const DISK_GEOMETRY geometry = { { { (dword)(bytes / k_sector / k_sectors / k_heads), 0 } }, k_fixed_disk, k_heads, k_sectors, k_sector };
		PARTITION_INFORMATION partition = {};
		partition.PartitionLength.QuadPart = bytes;
		memset(answer, 0, size);
		if (code == IOCTL_DISK_GET_DRIVE_GEOMETRY)
			memcpy(answer, &geometry, MIN(size, sizeof(geometry)));
		else if (code == IOCTL_DISK_GET_PARTITION_INFO)
			memcpy(answer, &partition, MIN(size, sizeof(partition)));
		else
			return STATUS_INVALID_DEVICE_REQUEST;
		return finish_call(io, STATUS_SUCCESS, size);
	}
}

// ---- emptying one

const dword k_link = 0x400;                             // an attribute that only Windows has: FILE_ATTRIBUTE_REPARSE_POINT

// Deletes something in a folder, with all that is in it. A link that the owner of the PC has put there goes, but not what it leads to: so this first tries to
// delete the name itself, and only looks into a folder that has something in it. Under Wine a link to a folder cannot be deleted: it stays.
static void delete_all(void *folder, const char *name)
{
	char path[2 * k_path_size];
	s_entry entry;

	snprintf(path, sizeof(path), "%s/%s", (const char *)folder, name);
	if (system_delete(path, false) == _answer_good || system_delete(path, true) == _answer_good || !system_look(path, &entry)
		|| entry.attributes & k_link)
		return;
	const bool is_folder = (entry.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
	if (is_folder)
		system_folder_list(path, delete_all, path);
	system_set_attributes(path, entry.attributes & FILE_ATTRIBUTE_DIRECTORY);          // Windows keeps a file that can only be read
	system_delete(path, is_folder);
}

// The library has formatted a partition and wants the file system to look at it anew: so its folder has to be empty. This is only done for one of those with
// temporary files, whatever the library says.
extern "C" NTSTATUS NTAPI NtFsControlFile(HANDLE handle, HANDLE, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK io, ULONG, PVOID, ULONG, PVOID, ULONG)
{
	const s_place *place = place_behind(handle);
	char folder[k_path_size];
	s_volume_head head;

	if (place == 0 || !place->is_partition || !partition_folder(place->console_path, folder))
		return STATUS_INVALID_HANDLE;
	if (number_of(place) >= 3 && number_of(place) <= 5 && read_head(place, &head))
		system_folder_list(folder, delete_all, folder);
	return finish_call(io, STATUS_SUCCESS, 0);
}
