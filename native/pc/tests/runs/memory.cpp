// Runs with memory: pages, memory for the chips, and the heap of the base library.
#include "runs.h"
#include "xapi_heap.h"

extern "C"
{
	HANDLE WINAPI HeapCreate(DWORD options, SIZE_T initial, SIZE_T maximum);
	BOOL WINAPI HeapDestroy(HANDLE heap);
	HANDLE WINAPI GetProcessHeap(void);
	void *WINAPI VirtualAlloc(void *address, SIZE_T size, DWORD type, DWORD protect);
	BOOL WINAPI VirtualFree(void *address, SIZE_T size, DWORD type);
}

static void look(const byte *address, const byte *base)
{
	MEMORY_BASIC_INFORMATION known;
	NtQueryVirtualMemory((void *)address, &known);
	say("from %x on %x bytes, state %x, protection %x\n", (unsigned)((byte *)known.BaseAddress - base), (unsigned)known.RegionSize, (unsigned)known.State,
		(unsigned)known.Protect);
}

void pages()
{
	byte *base = (byte *)VirtualAlloc(0, 5 * PAGE_SIZE, MEM_RESERVE, PAGE_READWRITE);

	say("reserved: %d, a multiple of %x\n", base != 0, ADDRESS_BITS(base, 0xffff) == 0 ? 0x10000 : 0);
	say("two pages: %d\n", VirtualAlloc(base + PAGE_SIZE + 5, PAGE_SIZE, MEM_COMMIT, PAGE_READWRITE) == base + PAGE_SIZE);
	say("empty: %d\n", is_filled(base + PAGE_SIZE, 2 * PAGE_SIZE, 0));
	fill(base + PAGE_SIZE, 2 * PAGE_SIZE, 0xaa);
	for (dword page = 0; page < 6; page++)
		look(base + page * PAGE_SIZE, base);
	step("one goes", VirtualFree(base + PAGE_SIZE, PAGE_SIZE, MEM_DECOMMIT));
	say("and comes back: %d\n", VirtualAlloc(base + PAGE_SIZE, PAGE_SIZE, MEM_COMMIT, PAGE_READWRITE) == base + PAGE_SIZE);
	say("the first is empty: %d, the second is as before: %d\n", is_filled(base + PAGE_SIZE, PAGE_SIZE, 0), is_filled(base + 2 * PAGE_SIZE, PAGE_SIZE, 0xaa));
	step("too long", VirtualAlloc(base + 4 * PAGE_SIZE, 2 * PAGE_SIZE, MEM_COMMIT, PAGE_READWRITE) != 0);
	step("more than there are addresses", VirtualAlloc(0, ((SIZE_T)1 << (8 * sizeof(SIZE_T) - 1)) + PAGE_SIZE, MEM_RESERVE, PAGE_READWRITE) != 0);
	step("more than there is", VirtualAlloc(0, 65 * 0x100000, MEM_COMMIT, PAGE_READWRITE) != 0);
	step("all of it goes", VirtualFree(base, 0, MEM_RELEASE));
	step("once more", VirtualFree(base, 0, MEM_RELEASE));
	// for the chips
	byte *physical = (byte *)XPhysicalAlloc(3 * PAGE_SIZE + 1, 0xffffffff, 0x10000, PAGE_READWRITE);
	say("a multiple of 64 KB: %d, %x bytes\n", (MmGetPhysicalAddress(physical) & 0xffff) == 0, (unsigned)MmQueryAllocationSize(physical));
	physical_memory_free(physical);
	void *system = XMemAlloc(1000, 0x54000000), *for_a_chip = XMemAlloc(1000, k_attribute_physical | 0x54);
	say("both: %d %d\n", system != 0, for_a_chip != 0);
	XMemFree(for_a_chip, k_attribute_physical | 0x54);
	XMemFree(system, 0x54000000);
}

// Asks for blocks in a random row, makes them longer and shorter, and gives them back. Each keeps what is in it.
static void random_blocks(HANDLE heap, dword steps, dword longest)
{
	struct { byte *memory; dword size; } blocks[40] = {};

	for (dword i = 0; i < steps; i++)
	{
		auto &block = blocks[random_number(40)];
		const byte mark = (byte)(&block - blocks + 1);
		const dword size = random_number(random_number(8) == 0 ? longest : 700);
		if (block.memory == 0 || random_number(3) == 0)
		{
			const dword kept = MIN(size, block.size);
			const bool zeros = random_number(2) != 0;
			byte *now = (byte *)(block.memory == 0 ? RtlAllocateHeap(heap, zeros ? HEAP_ZERO_MEMORY : 0, size) : RtlReAllocateHeap(heap, zeros ? HEAP_ZERO_MEMORY : 0,
				block.memory, size));
			say("%u bytes: %d %u%s\n", (unsigned)size, now != 0, (unsigned)RtlSizeHeap(heap, 0, now), ADDRESS_BITS(now, 15) != 0 ? ", at an odd place" : "");
			if (!is_filled(now, kept, mark) || zeros && !is_filled(now + kept, size - kept, 0))
				say("  the content is another one\n");
			block.memory = now;
			block.size = size;
			fill(now, size, mark);
		}
		else
		{
			if (!is_filled(block.memory, block.size, mark))
				say("  something was written over a block of %u bytes\n", (unsigned)block.size);
			say("freed: %d\n", RtlFreeHeap(heap, 0, block.memory));
			block.memory = 0;
			block.size = 0;
		}
	}
	for (auto &block : blocks)
		if (block.memory != 0)
			RtlFreeHeap(heap, 0, block.memory);
}

void heap()
{
	random_blocks(GetProcessHeap(), 1500, 0x300000);    // the longest ones have pages of their own
	HANDLE own = HeapCreate(0, 0x1000, 0);
	random_blocks(own, 600, 30000);
	step("the heap goes", HeapDestroy(own));
	HANDLE fixed = HeapCreate(HEAP_NO_SERIALIZE, 0x1000, 0x10000);
	step("more than it may have", RtlAllocateHeap(fixed, 0, 0x20000) != 0);
	step("less", RtlAllocateHeap(fixed, 0, 0x8000) != 0);
	HeapDestroy(fixed);
	void *local = LocalAlloc(LMEM_ZEROINIT, 100);
	say("local: %d\n", local != 0 && is_filled(local, 100, 0));
	say("freed: %d\n", LocalFree(local) == 0);
}
