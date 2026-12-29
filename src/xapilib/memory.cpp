// Memory for the title: by attributes (XMemAllocDefault), from the process heap (LocalAlloc), and virtual memory. At the end
// stand the tests whether an address can be used. Physical memory is in physical_memory.cpp, the heap itself in heap_blocks.cpp.
// @flags /O1 /Oi
#include "xapi_heap.h"
#include "layout_checks.h"

extern "C"
{
	// by the bits at k_attribute_protection_shift: read only; writable without cache; writable; writable with write combining
	extern DWORD g_physical_protections[4];
	extern HANDLE g_process_heap;                             // the heap behind LocalAlloc, which start-up makes
}

#define k_address_space 0x7ffe0000             // bytes of address space for a title

struct s_memory_status
{
	DWORD length;                            // of this record
	DWORD load;                              // always 0 here
	SIZE_T physical, physical_free;          // 0x8
	SIZE_T page_file, page_file_free;        // 0x10
	SIZE_T address_space, address_space_free;   // 0x18
};
CHECK_SIZE(s_memory_status, 0x20);

#define k_page_mask ~(PAGE_SIZE - 1)

// Allocates `size` bytes as the attributes say: from the process heap, or physical memory with k_attribute_physical. Alignment
// and page protection count for physical memory only. Returns 0 on failure.
// @retail 0x2d09c0
void *WINAPI XMemAllocDefault(SIZE_T size, DWORD attributes)
{
	void *memory;
	if (attributes & k_attribute_physical)
	{
		if ((attributes & k_attribute_alignment_mask << k_attribute_alignment_shift) == 0)
			// the `and` clears two of the four bits, which are all 0 here anyway
			attributes = attributes & ~(3 << k_attribute_alignment_shift) | k_alignment_page << k_attribute_alignment_shift;
		DWORD alignment = attributes >> k_attribute_alignment_shift & k_attribute_alignment_mask;
		if (alignment == k_alignment_low_memory)
			memory = XPhysicalAllocEx(size, 0, k_low_memory_last, PAGE_SIZE,
				g_physical_protections[attributes >> k_attribute_protection_shift & k_attribute_protection_mask]);
		else
			memory = XPhysicalAlloc(size, k_any_address, 1 << alignment,
				g_physical_protections[attributes >> k_attribute_protection_shift & k_attribute_protection_mask]);
		if (memory != 0 && (attributes & k_attribute_zero))
			memset(memory, 0, size);
	}
	else
		memory = LocalAlloc(attributes >> 24 & LMEM_ZEROINIT, size);   // k_attribute_zero becomes LMEM_ZEROINIT
	return memory;
}

// Frees memory of XMemAllocDefault. `attributes` must say again whether it is physical memory; the rest of them does not count.
// @retail 0x2d0a60
void WINAPI XMemFreeDefault(void *memory, DWORD attributes)
{
	if (attributes & k_attribute_physical)
		physical_memory_free(memory);
	else
		LocalFree(memory);
}

// Makes a heap with `initial` bytes committed, or one page for 0. `maximum` is how long the heap may become, but at least one
// page and at least `initial`; with 0 the heap has no such limit and grows when it must. Both are rounded up to whole pages. Of
// `options` only HEAP_NO_SERIALIZE and HEAP_GENERATE_EXCEPTIONS count. Returns 0 with ERROR_NOT_ENOUGH_MEMORY on failure.
// @retail 0x2d14a7
HANDLE WINAPI HeapCreate(DWORD options, SIZE_T initial, SIZE_T maximum)
{
	DWORD flags = options & (HEAP_NO_SERIALIZE | HEAP_GENERATE_EXCEPTIONS) | k_heap_private;
	if (maximum < PAGE_SIZE)
	{
		if (maximum == 0)
		{
			flags |= HEAP_GROWABLE;
			goto create;
		}
		maximum = PAGE_SIZE;
	}
	if (initial > maximum)
		maximum = initial;
create:
	HANDLE heap = RtlCreateHeap(flags, 0, maximum, initial, 0, 0);
	if (heap == 0)
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
	return heap;
}

// Frees a heap with everything in it. Always returns TRUE: the branch for a failure is never taken, because RtlDestroyHeap always
// returns 0.
// @retail 0x2d14f6
BOOL WINAPI HeapDestroy(HANDLE heap)
{
	if (RtlDestroyHeap(heap) == 0)
		return TRUE;
	SetLastError(ERROR_INVALID_HANDLE);
	return FALSE;
}

// Frees a block of a heap. Returns FALSE only if the block had memory of its own straight from the kernel and the kernel did not
// take it back.
// @retail 0x2d1512
BOOL WINAPI HeapFree(HANDLE heap, DWORD flags, void *memory)
{
	return RtlFreeHeap(heap, flags, memory);
}

// Returns the process heap, which start-up makes.
// @retail 0x2d1529
extern "C" HANDLE WINAPI GetProcessHeap(void)
{
	return g_process_heap;
}

// Allocates `size` bytes from the process heap, cleared if LMEM_ZEROINIT is given. Returns 0 if there is no memory.
// @retail 0x2d152f
void *WINAPI LocalAlloc(UINT flags, SIZE_T size)
{
	return RtlAllocateHeap(g_process_heap, (flags & LMEM_ZEROINIT) >> 3, size);   // LMEM_ZEROINIT becomes HEAP_ZERO_MEMORY
}

// Frees a block of the process heap. Returns 0, or the block itself on failure.
// @retail 0x2d154c
void *WINAPI LocalFree(void *memory)
{
	return RtlFreeHeap(g_process_heap, 0, memory) ? 0 : memory;
}

// Reserves or commits virtual memory. `address` 0 leaves the place to the kernel. Returns the address, or 0 on failure.
// @retail 0x3312cc
extern "C" void *WINAPI VirtualAlloc(void *address, SIZE_T size, DWORD type, DWORD protect)
{
	NTSTATUS status = NtAllocateVirtualMemory(&address, 0, &size, type, protect);
	if (NT_SUCCESS(status))
		return address;
	XapiSetLastNTError(status);
	return 0;
}

// Decommits or releases virtual memory. A release frees all that was reserved together, so `size` must be 0 then. Returns FALSE
// on failure.
// @retail 0x3312fa
extern "C" BOOL WINAPI VirtualFree(void *address, SIZE_T size, DWORD type)
{
	NTSTATUS status;
	if ((type & MEM_RELEASE) && size != 0)
	{
		XapiSetLastNTError(STATUS_INVALID_PARAMETER);
		return FALSE;
	}
	status = NtFreeVirtualMemory(&address, &size, type);
	return win32_result(status);
}

// Writes how much memory there is and how much of it is free, in bytes. There is no page file.
// @retail 0x331336
extern "C" void WINAPI GlobalMemoryStatus(s_memory_status *status)
{
	MM_STATISTICS statistics;
	statistics.Length = sizeof(statistics);
	MmQueryStatistics(&statistics);
	status->length = sizeof(*status);
	status->load = 0;
	status->page_file = 0;
	status->page_file_free = 0;
	status->physical = statistics.TotalPhysicalPages << PAGE_SHIFT;
	status->physical_free = statistics.AvailablePages << PAGE_SHIFT;
	status->address_space = k_address_space;
	status->address_space_free = k_address_space - statistics.VirtualMemoryBytesReserved;
}

// Tests whether `size` bytes can be read, by reading one byte of each page. Returns TRUE if they cannot, also if `memory` is 0 or
// the range goes beyond the end of the address space. With `size` 0 returns FALSE.
// @retail 0x3320e1
extern "C" BOOL WINAPI IsBadReadPtr(const void *memory, UINT size)
{
	if (size != 0)
	{
		if (memory == 0)
			return TRUE;
		volatile BYTE *first = (BYTE *)memory;
		volatile BYTE *last = first + size - 1;
		if (last < first)
			return TRUE;
		__try
		{
			*first;
			first = (BYTE *)((ULONG_PTR)first & k_page_mask);
			last = (BYTE *)((ULONG_PTR)last & k_page_mask);
			while (first != last)
			{
				first += PAGE_SIZE;
				*first;
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return TRUE;
		}
	}
	return FALSE;
}

// Tests whether `size` bytes can be written, by reading one byte of each page and writing it back. Returns TRUE if they cannot,
// also if `memory` is 0 or the range goes beyond the end of the address space. With `size` 0 returns FALSE.
// @retail 0x332146
extern "C" BOOL WINAPI IsBadWritePtr(void *memory, UINT size)
{
	if (size != 0)
	{
		if (memory == 0)
			return TRUE;
		volatile BYTE *first = (BYTE *)memory;
		volatile BYTE *last = first + size - 1;
		if (last < first)
			return TRUE;
		__try
		{
			*first = *first;
			first = (BYTE *)((ULONG_PTR)first & k_page_mask);
			last = (BYTE *)((ULONG_PTR)last & k_page_mask);
			while (first != last)
			{
				first += PAGE_SIZE;
				*first = *first;
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return TRUE;
		}
	}
	return FALSE;
}

// Tests whether the byte at an address can be read. Returns TRUE if not. Whether it can be executed is not tested.
// @retail 0x3321af
extern "C" BOOL WINAPI IsBadCodePtr(const void *code)
{
	return IsBadReadPtr(code, 1);
}
