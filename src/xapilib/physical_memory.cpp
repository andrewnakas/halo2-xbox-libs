// Memory that is contiguous in physical memory too. A file of its own because XMemFreeDefault, in memory.cpp, must not see
// physical_memory_free when it is compiled.
// @flags /O1 /Oi
#include "xapi_lib.h"

// Allocates memory that is contiguous in physical memory too, at `address`, or anywhere if that is k_any_address; only then
// `alignment` counts. Both are in bytes. Returns 0 with ERROR_NOT_ENOUGH_MEMORY on failure.
// @retail 0x2d156a
void *WINAPI XPhysicalAlloc(SIZE_T size, ULONG_PTR address, ULONG_PTR alignment, DWORD protect)
{
	ULONG_PTR lowest, highest;
	if (address != k_any_address)
	{
		alignment = 0;
		lowest = address;
		highest = address + size - 1;
	}
	else
	{
		lowest = 0;
		highest = 0xffffffff;
	}
	void *memory = MmAllocateContiguousMemoryEx(size, lowest, highest, alignment, protect);
	if (memory == 0)
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
	return memory;
}

// The same, between two physical addresses; `highest` is the last byte that may be used. Returns 0 with ERROR_NOT_ENOUGH_MEMORY on failure.
// @retail 0x2d15ad
void *WINAPI XPhysicalAllocEx(SIZE_T size, ULONG_PTR lowest, ULONG_PTR highest, ULONG_PTR alignment, DWORD protect)
{
	void *memory = MmAllocateContiguousMemoryEx(size, lowest, highest, alignment, protect);
	if (memory == 0)
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
	return memory;
}

// Changes the protection of pages.
// @retail 0x2d15da
void WINAPI XPhysicalProtect(void *address, SIZE_T size, DWORD protect)
{
	if (size != 0)
		MmSetAddressProtect(address, size, protect);
}

// Frees memory of XPhysicalAlloc and XPhysicalAllocEx.
// @retail 0x2d15ea
extern "C" void WINAPI physical_memory_free(void *memory)
{
	MmFreeContiguousMemory(memory);
}
