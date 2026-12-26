// The headset: detaching and closing. Start of the communicators. Memory units: the certificate file of a unit.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __stdcall function_411295(c_node *node)
{
	c_communicator *communicator = (c_communicator *)node->function_40b12a();
	communicator->connected = 0;
	communicator->removed = 1;
	if (communicator->open)
		communicator->function_411173();
	else if (!communicator->busy)
	{
		communicator->node = 0;
		node->function_40b12e(0);
		node->function_40c4e6();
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

dword __stdcall c_communicator::function_4112dc()
{
	long left = decrement(&references);
	if (left < 0)
		return 0;
	if (left == 0)
		function_4111ce();
	return left;
}

// @symbol _$E1 0x41130f
// @symbol _$E3 0x41133f
c_communicator data_4842b0[4];
c_communicator data_484320[4];

// ---- memory units: a signature that is kept on the unit

extern RTL_CRITICAL_SECTION data_408920;
extern dword data_480108;         // one bit per mounted unit
void *__stdcall function_012280(dword size, dword flags);
void __stdcall function_0122c0(void *memory, dword flags);
long __stdcall function_409e96(dword port, dword which, STRING *name);
void __stdcall function_409e29(dword port, dword which);
DEVICE_OBJECT *__stdcall function_409ceb(dword port, dword which);

__forceinline byte letter_of(dword port, dword which) { return (byte)((port + 0x23) * 2 + which); }
__forceinline dword bit_of(byte letter) { return 1 << letter - 0x46; }

dword __stdcall function_41136f(dword port, dword which, void *to, dword offset, dword length)
{
	long status;
	char buffer[0x40];
	byte letter = (byte)((port + 0x23) * 2 + which);
	RtlEnterCriticalSection(&data_408920);
	dword mask = 1 << letter - 'F';
	if (!(data_480108 & mask))
	{
		STRING name;
		name.Length = 0;
		name.MaximumLength = sizeof(buffer) - 2;
		name.Buffer = buffer;
		status = function_409e96(port, which, &name);
	}
	else
		status = 0;
	if (status >= 0)
	{
		DISK_GEOMETRY geometry;
		DEVICE_OBJECT *device = function_409ceb(port, which);
		status = IoSynchronousDeviceIoControlRequest(0x70000, device, 0, 0, &geometry, sizeof(geometry), 0, 0);
		if (status >= 0)
		{
			PARTITION_INFORMATION partition;
			status = IoSynchronousDeviceIoControlRequest(0x74004, device, 0, 0, &partition, sizeof(partition), 0, 0);
			if (partition.PartitionLength.QuadPart < 0x1000)
				status = 0xc000014f;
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
							status = 0xc000014f;
					}
					function_0122c0(block, 0x24830000);
				}
				else
					status = 0xc000009a;
			}
		}
		if (!(data_480108 & mask))
			function_409e29(port, which);
	}
	RtlLeaveCriticalSection(&data_408920);
	return RtlNtStatusToDosError(status);
}
