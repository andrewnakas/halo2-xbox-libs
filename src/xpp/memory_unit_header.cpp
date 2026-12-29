// Memory units: reads from the first block of a memory unit's file system. There is only one function, memory_unit_read_header,
// with which the online library finds the accounts on memory units.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern RTL_CRITICAL_SECTION g_mount_lock;
extern dword g_mounted_units;             // one bit for each unit that the title has mounted, bit 0 for the drive k_first_drive
// @symbol ?XMemAlloc@@YGPAXKK@Z 0x12280
void *__stdcall XMemAlloc(dword size, dword attributes);      // the game's: allocates memory, 0 if there is none
// @symbol ?XMemFree@@YGXPAXK@Z 0x122c0
void __stdcall XMemFree(void *memory, dword attributes);     // the game's: frees it

#define k_first_drive 'F'                 // each memory unit has a letter: F and G for the gamepad at port 0, H and I at port 1, ..
#define IS_MOUNTED(letter) (g_mounted_units & 1 << (letter) - k_first_drive)     // not 0: the title has mounted the memory unit itself
#define k_header_bytes 0x1000             // the first block
#define k_header_signature 'XTAF'         // "FATX" in memory: the name of the console's file system
#define k_memory_attributes 0x24830000    // for XMemAlloc

// Copies `length` bytes from `offset` in the first block of a memory unit to `to`, if the memory unit has the console's file
// system. It does not check that they lie inside that block. If the memory unit is not mounted, it is mounted for this and
// unmounted again. Returns 0 or a Win32 error, for example that of STATUS_UNRECOGNIZED_VOLUME for another file system. The only
// caller, in xonline/accounts.cpp, takes the result for an HRESULT, in which such an error counts as a success.
// @retail 0x41136f
dword __stdcall memory_unit_read_header(dword port, dword socket_index, void *to, dword offset, dword length)
{
	long status;
	char buffer[0x40];
	STRING name;
	byte letter = (byte)((port + k_first_drive / 2) * 2 + socket_index);
	RtlEnterCriticalSection(&g_mount_lock);
	if (!IS_MOUNTED(letter))
	{
		name.Length = 0;
		name.MaximumLength = sizeof(buffer) - 2;
		name.Buffer = buffer;
		status = memory_unit_mount(port, socket_index, &name);
	}
	else
		status = 0;
	if (status >= 0)
	{
		DISK_GEOMETRY geometry;
		DEVICE_OBJECT *device = memory_unit_device(port, socket_index);
		status = IoSynchronousDeviceIoControlRequest(IOCTL_DISK_GET_DRIVE_GEOMETRY, device, 0, 0, &geometry, sizeof(geometry), 0, 0);
		if (status >= 0)
		{
			// The size of the memory unit. As in the original it is compared even if this request has failed and there is no size; the status is
			// an error in any case then.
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
		if (!IS_MOUNTED(letter))
			memory_unit_unmount(port, socket_index);
	}
	RtlLeaveCriticalSection(&g_mount_lock);
	return RtlNtStatusToDosError(status);
}
