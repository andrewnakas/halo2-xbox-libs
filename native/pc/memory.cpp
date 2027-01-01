// Memory in pages: ranges of addresses that a program reserves and uses page by page (NtAllocateVirtualMemory), and memory in one piece for the chips. The pool
// and the search for pages in one piece are in native/console/memory.cpp.
//
// All ranges lie in one region of addresses, and each new one at the lowest place that is free, as on the console. The console has 64 MB of memory, and here
// a program gets no more either: so what it does without memory can be seen on a PC, too. g_most_pages changes that for the ranges, up to k_region_size.
#include "parts.h"
#include "win32_values.h"

const dword k_region_size = 0x10000000;                 // bytes: 256 MB of addresses. A program can reserve more of them than there is memory
const dword k_range_unit = 0x10000;                     // a range begins at a multiple of this

struct s_range
{
	LIST_ENTRY all;               // its place in g_ranges
	byte *begin;
	dword size, protection;       // bytes; PAGE_READWRITE or another word of Win32
	bool used[];                  // of each page whether the program may use it
};

static byte *g_region;                                  // where it begins, 0 = nobody has asked for a range yet
static LIST_ENTRY g_ranges = { &g_ranges, &g_ranges };  // in the order of their addresses
static dword g_used_pages;                              // of all ranges
dword g_most_pages = k_console_pages;

dword pages_left()
{
	dword blocks, bytes;
	kernel_count_memory(&blocks, &bytes);
	const dword taken = g_used_pages + kernel_count_pages() + bytes / PAGE_SIZE;
	return taken < g_most_pages ? g_most_pages - taken : 0;
}

bool pages_are_left(dword count) { return count <= pages_left(); }

s_stretch memory_of_ranges()
{
	const s_stretch region = { g_region, g_region != 0 ? k_region_size : 0 };
	return region;
}

static s_range *range_at(LIST_ENTRY *entry) { return CONTAINING_RECORD(entry, s_range, all); }

dword ranges_count()
{
	dword count = 0;
	for (LIST_ENTRY *entry = g_ranges.Flink; entry != &g_ranges; entry = entry->Flink)
		count++;
	return count;
}

// The range in which an address lies, or 0.
static s_range *range_of(const void *address)
{
	for (LIST_ENTRY *entry = g_ranges.Flink; entry != &g_ranges; entry = entry->Flink)
		if (address >= range_at(entry)->begin && address < range_at(entry)->begin + range_at(entry)->size)
			return range_at(entry);
	return 0;
}

static dword page_of(const s_range *range, const void *address) { return (dword)((const byte *)address - range->begin) / PAGE_SIZE; }
static dword rounded_up(dword size, dword multiple) { return (size + multiple - 1) / multiple * multiple; }

// Makes a range of whole pages at the lowest free place. Returns 0 if there is none.
static s_range *reserve(SIZE_T wanted, dword protection)
{
	if (wanted > k_region_size)
		return 0;
	const dword size = rounded_up((dword)wanted, PAGE_SIZE);
	if (g_region == 0)
		g_region = (byte *)system_memory_reserve(k_region_size);
	dword place = 0;                                    // in the region
	LIST_ENTRY *next = g_ranges.Flink;
	for (; next != &g_ranges && (dword)(range_at(next)->begin - g_region) - place < size; next = next->Flink)
		place = rounded_up((dword)(range_at(next)->begin - g_region) + range_at(next)->size, k_range_unit);
	if (g_region == 0 || size > k_region_size - place)
		return 0;
	s_range *range = (s_range *)calloc(1, sizeof(s_range) + size / PAGE_SIZE);
	range->begin = g_region + place;
	range->size = size;
	range->protection = protection;
	InsertTailList(next, &range->all)                   // in front of the next one
	return range;
}

// Lets the program use the pages from `first` up to `end`. New ones are full of zeros, and those that it has already keep their contents. Returns false if there
// is no memory.
static bool use_pages(s_range *range, dword first, dword end)
{
	dword wanted = 0;
	for (dword page = first; page < end; page++)
		wanted += !range->used[page];
	if (!pages_are_left(wanted))
		return false;
	for (dword page = first; page < end; page++)
	{
		if (range->used[page])
			continue;
		if (!system_memory_use(range->begin + page * PAGE_SIZE, PAGE_SIZE))
			return false;
		range->used[page] = true;
		g_used_pages++;
	}
	return true;
}

// Takes these pages away from the program, with what is in them.
static void drop_pages(s_range *range, dword first, dword end)
{
	for (dword page = first; page < end; page++)
	{
		if (!range->used[page])
			continue;
		system_memory_drop(range->begin + page * PAGE_SIZE, PAGE_SIZE);
		range->used[page] = false;
		g_used_pages--;
	}
}

static void give_back(s_range *range)
{
	drop_pages(range, 0, range->size / PAGE_SIZE);
	RemoveEntryList(&range->all)
	free(range);
}

extern "C"
{
	// Reserves a range of addresses (MEM_RESERVE, or without an address), or makes pages of one usable (MEM_COMMIT), or both. The kernel chooses where a new range
	// lies: nobody counts on an address. `address` and `size` get what was done, in whole pages.
	NTSTATUS NTAPI NtAllocateVirtualMemory(PVOID *address, ULONG_PTR, PSIZE_T size, ULONG kind, ULONG protection)
	{
		if (*size == 0 || !(kind & (MEM_COMMIT | MEM_RESERVE)))
			return STATUS_INVALID_PARAMETER;
		const bool is_new = kind & MEM_RESERVE || *address == 0;
		s_range *range = is_new ? reserve(*size, protection) : range_of(*address);
		if (range == 0)
			return is_new ? STATUS_NO_MEMORY : STATUS_CONFLICTING_ADDRESSES;
		const dword begin = is_new ? 0 : (dword)((byte *)*address - range->begin);        // in the range
		if (*size > range->size - begin)
			return STATUS_CONFLICTING_ADDRESSES;
		const dword first = begin / PAGE_SIZE, end = rounded_up(begin + *size, PAGE_SIZE) / PAGE_SIZE;
		if (kind & MEM_COMMIT && !use_pages(range, first, end))
		{
			if (is_new)
				give_back(range);
			return STATUS_NO_MEMORY;
		}
		*address = range->begin + first * PAGE_SIZE;
		*size = (end - first) * PAGE_SIZE;
		return STATUS_SUCCESS;
	}

	// Makes pages unusable (MEM_DECOMMIT), or also their addresses free again (MEM_RELEASE), which here happens when the whole range is given back. A size of 0
	// stands for all up to the end of the range. `address` and `size` get what was done.
	NTSTATUS NTAPI NtFreeVirtualMemory(PVOID *address, PSIZE_T size, ULONG kind)
	{
		s_range *range = range_of(*address);
		if (range == 0)
			return STATUS_MEMORY_NOT_ALLOCATED;
		const dword first = page_of(range, *address), rest = range->size - first * PAGE_SIZE;
		if (*size > rest)
			return STATUS_INVALID_PARAMETER;
		*address = range->begin + first * PAGE_SIZE;
		*size = *size != 0 ? rounded_up(*size, PAGE_SIZE) : rest;
		if (kind & MEM_RELEASE && *size == range->size)
			give_back(range);
		else
			drop_pages(range, first, first + *size / PAGE_SIZE);
		return STATUS_SUCCESS;
	}

	// Tells of the pages from an address on that are alike. Memory that the program has not from here counts as free.
	NTSTATUS NTAPI NtQueryVirtualMemory(PVOID address, PMEMORY_BASIC_INFORMATION information)
	{
		const s_range *range = range_of(address);

		memset(information, 0, sizeof(*information));
		information->BaseAddress = (byte *)address - ADDRESS_BITS(address, PAGE_SIZE - 1);
		information->RegionSize = PAGE_SIZE;
		information->State = MEM_FREE;
		information->Protect = PAGE_NOACCESS;
		if (range == 0)
			return STATUS_SUCCESS;
		const dword first = page_of(range, address);
		dword end = first;
		while (end < range->size / PAGE_SIZE && range->used[end] == range->used[first])
			end++;
		information->AllocationBase = range->begin;
		information->AllocationProtect = range->protection;
		information->RegionSize = (end - first) * PAGE_SIZE;
		information->State = range->used[first] ? MEM_COMMIT : MEM_RESERVE;
		information->Protect = range->used[first] ? range->protection : 0;
		information->Type = MEM_PRIVATE;
		return STATUS_SUCCESS;
	}

	// ---- memory for the chips, and for the system

	// Both give pages side by side, or 0 if there are not so many, as MmAllocateContiguousMemoryEx does (native/console/memory.cpp).
	PVOID NTAPI MmAllocateContiguousMemory(SIZE_T size) { return MmAllocateContiguousMemoryEx(size, 0, 0xffffffff, 0, PAGE_READWRITE); }
	PVOID NTAPI MmAllocateSystemMemory(SIZE_T size, ULONG) { return MmAllocateContiguousMemory(size); }

	// Frees the block and returns the given size in whole pages, rounded down.
	ULONG NTAPI MmFreeSystemMemory(PVOID memory, SIZE_T size)
	{
		MmFreeContiguousMemory(memory);
		return size / PAGE_SIZE;
	}

	// The protection of such pages matters to the cache of the console's processor. A PC needs none of it.
	VOID NTAPI MmSetAddressProtect(PVOID, ULONG, ULONG) {}
	ULONG NTAPI MmQueryAddressProtect(PVOID) { return PAGE_READWRITE; }

	// Only one page has to outlive a restart, and launch_data_keep sees to that.
	VOID NTAPI MmPersistContiguousMemory(PVOID, SIZE_T, BOOLEAN) {}

	// Tells how much memory there is, and how much of it is in use.
	NTSTATUS NTAPI MmQueryStatistics(PMM_STATISTICS statistics)
	{
		dword reserved = 0;
		for (LIST_ENTRY *entry = g_ranges.Flink; entry != &g_ranges; entry = entry->Flink)
			reserved += range_at(entry)->size;
		memset(&statistics->TotalPhysicalPages, 0, sizeof(*statistics) - sizeof(statistics->Length));
		statistics->TotalPhysicalPages = g_most_pages;
		statistics->AvailablePages = pages_left();
		statistics->VirtualMemoryBytesCommitted = g_used_pages * PAGE_SIZE;
		statistics->VirtualMemoryBytesReserved = reserved;
		return STATUS_SUCCESS;
	}

	// Returns how many bytes from the address on are filled with this number, which has 32 bits.
	SIZE_T NTAPI RtlCompareMemoryUlong(PVOID memory, SIZE_T size, ULONG pattern)
	{
		dword i = 0;
		while (i < size / sizeof(ULONG) && ((const ULONG *)memory)[i] == pattern)
			i++;
		return i * sizeof(ULONG);
	}
}
