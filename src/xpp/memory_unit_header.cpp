// Memory units: reads from the first block of a unit's file system. One function, memory_unit_read_header; the online library finds the
// accounts on memory units with it.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern RTL_CRITICAL_SECTION g_mount_lock;
extern dword g_mounted_units;         // one bit per mounted unit
// @symbol ?XMemAlloc@@YGPAXKK@Z 0x12280
void *__stdcall XMemAlloc(dword size, dword attributes);      // the game's: allocates memory, 0 if there is none
// @symbol ?XMemFree@@YGXPAXK@Z 0x122c0
void __stdcall XMemFree(void *memory, dword attributes);     // the game's: frees it
long __stdcall memory_unit_mount(dword port, dword which, STRING *name);
void __stdcall memory_unit_unmount(dword port, dword which);
DEVICE_OBJECT *__stdcall unit_device(dword port, dword which);

#define k_first_drive 'F'                 // each memory unit has a letter: F and G for the first controller, H and I for the second, ..
#define k_header_bytes 0x1000
#define k_header_signature 'XTAF'         // "FATX" in memory
#define k_memory_attributes 0x24830000

// Copies `length` bytes from `offset` in the first block of the file system of the memory unit at a port and slot. The part must lie in the
// first k_header_bytes bytes: that is not checked. A unit that is not mounted is mounted for this and unmounted again. Returns a Win32 error,
// 0 if all is well. (The only caller, in xonline/accounts.cpp, looks at it as an HRESULT, so an error counts as a success there.)
// @retail 0x41136f
dword __stdcall memory_unit_read_header(dword port, dword which, void *to, dword offset, dword length)
{
	long status;
	char buffer[0x40];
	STRING name;
	byte letter = (byte)((port + k_first_drive / 2) * 2 + which);
	RtlEnterCriticalSection(&g_mount_lock);
	if (!(g_mounted_units & 1 << letter - k_first_drive))
	{
		name.Length = 0;
		name.MaximumLength = sizeof(buffer) - 2;
		name.Buffer = buffer;
		status = memory_unit_mount(port, which, &name);
	}
	else
		status = 0;
	if (status >= 0)
	{
		DISK_GEOMETRY geometry;
		DEVICE_OBJECT *device = unit_device(port, which);
		status = IoSynchronousDeviceIoControlRequest(IOCTL_DISK_GET_DRIVE_GEOMETRY, device, 0, 0, &geometry, sizeof(geometry), 0, 0);
		if (status >= 0)
		{
			PARTITION_INFORMATION partition;
			status = IoSynchronousDeviceIoControlRequest(IOCTL_DISK_GET_PARTITION_INFO, device, 0, 0, &partition, sizeof(partition), 0, 0);
			if (partition.PartitionLength.QuadPart < k_header_bytes)
				status = STATUS_UNRECOGNIZED_VOLUME;
			if (status >= 0)
			{
				byte *block = (byte *)XMemAlloc(k_header_bytes, k_memory_attributes);
				if (block != 0)
				{
					LARGE_INTEGER start;
					start.QuadPart = 0;
					status = IoSynchronousFsdRequest(IRP_MJ_READ, device, block, k_header_bytes, &start);
					if (status >= 0)
					{
						if (*(dword *)block == k_header_signature)
						{
							memcpy(to, block + offset, length);
							status = 0;
						}
						else
							status = STATUS_UNRECOGNIZED_VOLUME;
					}
					XMemFree(block, k_memory_attributes);
				}
				else
					status = STATUS_INSUFFICIENT_RESOURCES;
			}
		}
		if (!(g_mounted_units & 1 << letter - k_first_drive))
			memory_unit_unmount(port, which);
	}
	RtlLeaveCriticalSection(&g_mount_lock);
	return RtlNtStatusToDosError(status);
}
