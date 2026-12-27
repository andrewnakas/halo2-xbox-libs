// Memory units: reads from the first block of a unit's file system.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern RTL_CRITICAL_SECTION g_mount_lock;
extern dword g_mounted_units;         // one bit per mounted unit
void *__stdcall function_012280(dword size, dword flags);
void __stdcall function_0122c0(void *memory, dword flags);
long __stdcall memory_unit_mount(dword port, dword which, STRING *name);
void __stdcall memory_unit_unmount(dword port, dword which);
DEVICE_OBJECT *__stdcall unit_device(dword port, dword which);

// Mounts a memory unit if need be and copies a part of the first block of its file system.
// @retail 0x41136f
dword __stdcall memory_unit_read_header(dword port, dword which, void *to, dword offset, dword length)
{
	long status;
	char buffer[0x40];
	STRING name;
	byte letter = (byte)((port + 0x23) * 2 + which);
	RtlEnterCriticalSection(&g_mount_lock);
	if (!(g_mounted_units & 1 << letter - 'F'))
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
			if (partition.PartitionLength.QuadPart < 0x1000)
				status = STATUS_UNRECOGNIZED_VOLUME;
			if (status >= 0)
			{
				byte *block = (byte *)function_012280(0x1000, 0x24830000);
				if (block != 0)
				{
					LARGE_INTEGER start;
					start.QuadPart = 0;
					status = IoSynchronousFsdRequest(2, device, block, 0x1000, &start);
					if (status >= 0)
					{
						if (*(dword *)block == 'XTAF')
						{
							memcpy(to, block + offset, length);
							status = 0;
						}
						else
							status = STATUS_UNRECOGNIZED_VOLUME;
					}
					function_0122c0(block, 0x24830000);
				}
				else
					status = STATUS_INSUFFICIENT_RESOURCES;
			}
		}
		if (!(g_mounted_units & 1 << letter - 'F'))
			memory_unit_unmount(port, which);
	}
	RtlLeaveCriticalSection(&g_mount_lock);
	return RtlNtStatusToDosError(status);
}
