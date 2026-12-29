// Physical memory: memory whose pages also follow each other without gaps in the console's memory chips, for hardware that knows
// no page table. This is a file of its own because XMemFreeDefault, in memory.cpp, must not see physical_memory_free when it is
// compiled.
// @flags /O1 /Oi
#include "xapi_lib.h"

// Allocates physical memory between two physical addresses, for the two functions below.
__forceinline void *allocate_between(SIZE_T size, ULONG_PTR lowest, ULONG_PTR highest, ULONG_PTR alignment, DWORD protect)
{
	void *memory = MmAllocateContiguousMemoryEx(size, lowest, highest, alignment, protect);
	if (memory == 0)
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
	return memory;
}

// Allocates `size` bytes of physical memory at the physical address `address`, or anywhere if that is k_any_address. Only then
// `alignment` counts, which is in bytes. `protect` is a page protection of the kernel (PAGE_). Returns 0 with
// ERROR_NOT_ENOUGH_MEMORY on failure.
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
	return allocate_between(size, lowest, highest, alignment, protect);
}

// Allocates `size` bytes of physical memory between two physical addresses; `highest` is the last byte that may be used. Returns
// 0 with ERROR_NOT_ENOUGH_MEMORY on failure.
// @retail 0x2d15ad
void *WINAPI XPhysicalAllocEx(SIZE_T size, ULONG_PTR lowest, ULONG_PTR highest, ULONG_PTR alignment, DWORD protect)
{
	return allocate_between(size, lowest, highest, alignment, protect);
}

// Changes the protection of the pages from `address` on. Does nothing if `size` is 0.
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
