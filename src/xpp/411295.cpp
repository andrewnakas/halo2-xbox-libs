// The headset: detaching and closing. Start of the communicators. Memory units: the certificate file of a unit.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Driver detach: the headset was taken out.
void __stdcall detach_communicator_411295(c_node *node)
{
	c_communicator *communicator = (c_communicator *)node->get_extension_40b12a();
	communicator->connected = 0;
	communicator->removed = 1;
	if (communicator->open)
		communicator->begin_close_411173();
	else if (!communicator->busy)
	{
		communicator->node = 0;
		node->set_extension_40b12e(0);
		node->detach_done_40c4e6();
		communicator->removed = 0;
	}
}

inline long decrement(long *number)
{
	__asm
	{
		mov eax, 0xffffffff
		mov ecx, number
		xadd [ecx], eax
		dec eax
	}
}

dword __stdcall c_communicator::release_4112dc()
{
	long left = decrement(&references);
	if (left < 0)
		return 0;
	if (left == 0)
		close_4111ce();
	return left;
}

// @symbol _$E1 0x41130f
// @symbol _$E3 0x41133f
c_communicator microphones_4842b0[4];
c_communicator earphones_484320[4];

// ---- memory units: a signature that is kept on the unit

extern RTL_CRITICAL_SECTION mount_lock_408920;
extern dword mounted_units_480108;         // one bit per mounted unit
void *__stdcall function_012280(dword size, dword flags);
void __stdcall function_0122c0(void *memory, dword flags);
long __stdcall mount_unit_409e96(dword port, dword which, STRING *name);
void __stdcall unmount_unit_409e29(dword port, dword which);
DEVICE_OBJECT *__stdcall unit_device_409ceb(dword port, dword which);

// Mounts a memory unit if need be and copies a part of the first block of its file system.
dword __stdcall read_unit_header_41136f(dword port, dword which, void *to, dword offset, dword length)
{
	long status;
	char buffer[0x40];
	STRING name;
	byte letter = (byte)((port + 0x23) * 2 + which);
	RtlEnterCriticalSection(&mount_lock_408920);
	if (!(mounted_units_480108 & 1 << letter - 'F'))
	{
		name.Length = 0;
		name.MaximumLength = sizeof(buffer) - 2;
		name.Buffer = buffer;
		status = mount_unit_409e96(port, which, &name);
	}
	else
		status = 0;
	if (status >= 0)
	{
		DISK_GEOMETRY geometry;
		DEVICE_OBJECT *device = unit_device_409ceb(port, which);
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
		if (!(mounted_units_480108 & 1 << letter - 'F'))
			unmount_unit_409e29(port, which);
	}
	RtlLeaveCriticalSection(&mount_lock_408920);
	return RtlNtStatusToDosError(status);
}
