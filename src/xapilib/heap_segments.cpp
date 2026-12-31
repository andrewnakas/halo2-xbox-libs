// The segments of a heap, which get memory from the kernel and give it back. Begin with RtlpExtendHeap, which the allocation
// calls when no free block is long enough, and RtlpDeCommitFreeBlock.
// @flags /O1 /Oi
#include "xapi_heap.h"

#define k_range_page_reserve 0x10000           // bytes reserved for records of ranges, which are committed page by page

// Takes a record for a range out of the list of those that are not in use. If the list is empty, it first commits another page of
// records. Returns 0 if there is no memory.
// @retail 0x2d3115
s_heap_range *WINAPI RtlpCreateUnCommittedRange(s_heap_segment *segment)
{
	s_heap_range *range, **link;
	s_heap_range_page *page;
	void *first;
	SIZE_T reserved, committed;

	link = &segment->heap->unused_ranges;
	if (*link == 0)
	{
		// commit one more page of the newest block of records
		page = segment->heap->range_pages;
		if (page != 0 && page->committed != page->reserved)
		{
			committed = PAGE_SIZE;
			first = (BYTE *)page + page->committed;
			if (!NT_SUCCESS(NtAllocateVirtualMemory(&first, 0, &committed, MEM_COMMIT, PAGE_READWRITE)))
				return 0;
			page->committed += committed;
		}
		else
		{
			// or reserve a new block and commit its first page
			reserved = k_range_page_reserve;
			page = 0;
			if (!NT_SUCCESS(NtAllocateVirtualMemory((void **)&page, 0, &reserved, MEM_RESERVE, PAGE_READWRITE)))
				return 0;
			committed = PAGE_SIZE;
			if (!NT_SUCCESS(NtAllocateVirtualMemory((void **)&page, 0, &committed, MEM_COMMIT, PAGE_READWRITE)))
			{
				NtFreeVirtualMemory((void **)&page, &reserved, MEM_RELEASE);
				range = 0;
				goto done;
			}
			page->next = segment->heap->range_pages;
			segment->heap->range_pages = page;
			page->reserved = reserved;
			page->committed = committed;
			first = page + 1;
		}
		// chain the new records
		range = (s_heap_range *)first;
		s_heap_range *end = (s_heap_range *)((BYTE *)page + page->committed);
		link = &segment->heap->unused_ranges;
		while (range < end)
		{
			*link = range;
			link = &range->next;
			range++;
		}
		*link = 0;
		link = &segment->heap->unused_ranges;
	}
	// take the first one
	range = *link;
	*link = range->next;
done:
	return range;
}

// Puts the record of a range back into the list of those that are not in use.
// @retail 0x2d3235
void WINAPI RtlpDestroyUnCommittedRange(s_heap_segment *segment, s_heap_range *range)
{
	range->next = segment->heap->unused_ranges;
	segment->heap->unused_ranges = range;
	range->address = 0;
	range->size = 0;
}

// Notes that `size` bytes of a segment from `address` on are only reserved now, and joins them with the ranges beside them. The
// ranges are in the order of their addresses. If there is no record for the new range, it is forgotten.
// @retail 0x2d3256
void WINAPI RtlpInsertUnCommittedPages(s_heap_segment *segment, ULONG_PTR address, SIZE_T size)
{
	s_heap_range *range, **link;

	link = &segment->ranges;
	while ((range = *link) != 0)
	{
		if (range->address > address)
		{
			// the new one belongs in front of this range, or becomes its beginning
			if (address + size == range->address)
			{
				range->address = address;
				range->size += size;
				if (range->size > segment->largest_range)
					segment->largest_range = range->size;
				return;
			}
			break;
		}
		else if (range->address + range->size == address)
		{
			// this range ends where the new one begins: its record goes, and the search goes on with both as one
			address = range->address;
			size += range->size;
			*link = range->next;
			RtlpDestroyUnCommittedRange(segment, range);
			segment->range_count--;
			if (size > segment->largest_range)
				segment->largest_range = size;
		}
		else
			link = &range->next;
	}
	range = RtlpCreateUnCommittedRange(segment);
	if (range != 0)
	{
		range->address = address;
		range->size = size;
		range->next = *link;
		*link = range;
		segment->range_count++;
		if (size >= segment->largest_range)
			segment->largest_range = size;
	}
}

// Commits memory with the function that the caller of RtlCreateHeap has given, or with the kernel's. Returns the status.
__forceinline NTSTATUS commit_pages(s_heap *heap, void **address, SIZE_T *size)
{
	if (heap->commit != 0)
		return heap->commit(heap, address, size);
	else
		return NtAllocateVirtualMemory(address, 0, size, MEM_COMMIT, PAGE_READWRITE);
}

// Finds the block in front of `range`, which is the one with k_block_last. If segment->last is not that block, goes from block to block: from the
// first one after `previous`, the range before, or from the beginning of the segment. False if the chain ends without such a block. If it ends at
// `next`, where the range begins, the one before that counts.
__forceinline bool find_last_block(s_heap_segment *segment, s_heap_range *range, s_heap_range *&previous, s_heap_block *next, s_heap_block *&last)
{
	s_heap_block *before, *entry;

	last = segment->last;
	if (!(last->flags & k_block_last) || (ULONG_PTR)(last + last->size) != range->address)
	{
		if (previous == 0)
			entry = segment->first;
		else
		{
			entry = (s_heap_block *)previous->size;
			entry = (s_heap_block *)((BYTE *)entry + ((s_heap_range *volatile &)previous)->address);   // volatile only for the compiler
		}
		while (!(entry->flags & k_block_last))
		{
			before = entry;
			entry += entry->size;
			if (entry >= segment->end || entry->size == 0)
			{
				if (entry != next)
					return false;
				entry = before;
				break;
			}
		}
		last = entry;
	}
	return true;
}

__forceinline void find_largest_range(s_heap_segment *segment)
{
	s_heap_range *range;

	range = segment->ranges;
	while (range != 0)
	{
		if (range->size >= segment->largest_range)
			segment->largest_range = range->size;
		range = range->next;
	}
}

// Commits memory from the first range of a segment that is large enough and makes one block of it, which is in no list yet. If
// `wanted` is not 0, the range must begin there. `size` is in bytes: the callers give whole pages, and it comes back as what was
// committed. Returns 0 if there is no such range or no memory. The block in front of the range is the one that is marked as the last;
// where that ends is not checked. As in the original this also returns 0 if the chain of blocks has no such block and ends elsewhere, as in
// a damaged heap: the memory then stays committed though no block has it.
// @retail 0x2d32e9
s_heap_block *WINAPI RtlpFindAndCommitPages(s_heap *heap, s_heap_segment *segment, SIZE_T *size, void *wanted)
{
	s_heap_range *range, *previous, **link;
	s_heap_block *last, *block;
	void *address;

	previous = 0;
	link = &segment->ranges;
	while ((range = *link) != 0)
	{
		if (range->size >= *size && (wanted == 0 || range->address == (ULONG_PTR)wanted))
		{
			address = (void *)range->address;
			if (!NT_SUCCESS(commit_pages(heap, &address, size)))
				return 0;
			segment->uncommitted_pages -= *size / PAGE_SIZE;
			if (segment->largest_range == range->size)
				segment->largest_range = 0;
			block = (s_heap_block *)address;
			if (!find_last_block(segment, range, previous, block, last))
				return 0;
			last->flags &= ~k_block_last;
			// Takes the memory out of the range. If nothing is left of it, the new block reaches the end of the segment or the blocks behind the range, of
			// which the last one is marked already
			range->address += *size;
			range->size -= *size;
			if (range->size == 0)
			{
				if (range->address == (ULONG_PTR)segment->end)
				{
					block->flags = k_block_last;
					segment->last = block;
				}
				else
				{
					block->flags = 0;
					segment->last = segment->first;
				}
				*link = range->next;
				RtlpDestroyUnCommittedRange(segment, range);
				segment->range_count--;
			}
			else
			{
				block->flags = k_block_last;
				segment->last = block;
			}
			// the header of the new block
			block->segment = last->segment;
			block->size = (WORD)(*size / k_unit);
			block->previous_size = last->size;
			if (!(block->flags & k_block_last))
				(block + block->size)->previous_size = block->size;
			// the range was the largest one
			if (segment->largest_range == 0)
				find_largest_range(segment);
			return block;
		}
		previous = range;
		link = &range->next;
	}
	return 0;
}

// Frees the memory of a segment, unless the caller of RtlCreateHeap has brought it. Returns the kernel's status, or 0.
// @retail 0x2d3474
NTSTATUS WINAPI RtlpDestroyHeapSegment(s_heap_segment *segment)
{
	void *base;
	SIZE_T size;
	if (!(segment->flags & k_segment_from_caller))
	{
		base = segment->base;
		size = 0;
		return NtFreeVirtualMemory(&base, &size, MEM_RELEASE);
	}
	return 0;
}

// Sets up a segment from `base` to `end`, of which the part up to `uncommitted` is committed, and puts the committed memory
// after its record into the heap's free lists. `segment` is the place for the record, `index` its place in the heap, and `flags`
// can be k_segment_from_caller. If there is no memory after the record yet, commits some. Returns FALSE if that fails or if the
// segment has no room for a block.
// @retail 0x2d3d1d
BOOLEAN WINAPI RtlpInitializeHeapSegment(s_heap *heap, s_heap_segment *segment, UCHAR index, ULONG flags, void *base, void *uncommitted, void *end)
{
	s_heap_block *first;
	DWORD uncommitted_pages;
	WORD size;
	DWORD page_count;
	SIZE_T committed;
	WORD previous_size;

	first = (s_heap_block *)(((ULONG_PTR)(segment + 1) + (k_unit - 1)) & ~(k_unit - 1));
	page_count = ((BYTE *)end - (BYTE *)base) / PAGE_SIZE;
	if (heap == base)
		previous_size = heap->entry.size;
	else
		previous_size = 0;
	size = (WORD)(first - &segment->entry);
	// the header of the first block must be committed as well
	if ((void *)(first + 1) >= uncommitted)
	{
		if ((void *)(first + 1) >= end)
			return FALSE;
		committed = (BYTE *)(first + 1) - (BYTE *)uncommitted;
		if (!NT_SUCCESS(NtAllocateVirtualMemory(&uncommitted, 0, &committed, MEM_COMMIT, PAGE_READWRITE)))
			return FALSE;
		uncommitted = (BYTE *)uncommitted + committed;
	}
	uncommitted_pages = ((BYTE *)end - (BYTE *)uncommitted) / PAGE_SIZE;
	segment->entry.previous_size = previous_size;
	segment->entry.size = size;
	segment->entry.flags = k_block_busy;
	segment->entry.segment = index;
	segment->flags = flags;
	segment->heap = heap;
	segment->base = base;
	segment->end = (s_heap_block *)((BYTE *)base + page_count * PAGE_SIZE);
	segment->signature = k_segment_signature;
	segment->first = first;
	segment->page_count = page_count;
	segment->uncommitted_pages = uncommitted_pages;
	if (uncommitted_pages != 0)
		RtlpInsertUnCommittedPages(segment, (ULONG_PTR)uncommitted, uncommitted_pages * PAGE_SIZE);
	heap->segments[index] = segment;
	size = segment->entry.size;
	first->flags = k_block_last;
	segment->last = first;
	first->previous_size = size;
	first->segment = index;
	RtlpInsertFreeBlock(heap, first, (s_heap_block *)uncommitted - first);
	return TRUE;
}

// Gets new memory for a heap and returns a free block of at least `size` bytes, which is in the free lists already. The memory is taken
// from what a segment has reserved, and joined with the free blocks next to it, or it is a new segment if the heap may grow. It comes
// from the kernel, or from the heap's own commit function if it has one. Returns 0 if there is no more.
// @retail 0x2d3e3b
s_heap_block *WINAPI RtlpExtendHeap(s_heap *heap, SIZE_T size)
{
	s_heap_segment *segment;
	s_heap_block *block;
	SIZE_T needed, reserved, committed, length;
	DWORD page_count;
	BYTE index, unused_index;
	NTSTATUS status;

	// a segment that has a range of enough pages
	page_count = (size + (PAGE_SIZE - 1)) / PAGE_SIZE;
	length = page_count * PAGE_SIZE;
	unused_index = k_heap_segments;
	for (index = 0; index < k_heap_segments; index++)
	{
		segment = heap->segments[index];
		if (segment != 0)
		{
			if (page_count <= segment->uncommitted_pages && length <= segment->largest_range)
			{
				block = RtlpFindAndCommitPages(heap, segment, &length, 0);
				if (block != 0)
				{
					length = length / k_unit;      // in bytes until here, from here on in units
					block = RtlpCoalesceFreeBlocks(heap, block, &length, FALSE);
					RtlpInsertFreeBlock(heap, block, length);
					return block;
				}
			}
		}
		else if (unused_index == k_heap_segments)
			unused_index = index;
	}
	// A new segment. If the kernel does not have that much address space, asks for half of it, and so on down to what is needed.
	if (unused_index != k_heap_segments && (heap->flags & HEAP_GROWABLE))
	{
		segment = 0;
		needed = size + PAGE_SIZE;
		if (needed > heap->segment_reserve)
			reserved = needed;
		else
			reserved = heap->segment_reserve;
		status = NtAllocateVirtualMemory((void **)&segment, 0, &reserved, MEM_RESERVE, PAGE_READWRITE);
		while (!NT_SUCCESS(status) && reserved != needed)
		{
			reserved /= 2;
			if (reserved < needed)
				reserved = needed;
			status = NtAllocateVirtualMemory((void **)&segment, 0, &reserved, MEM_RESERVE, PAGE_READWRITE);
		}
		if (NT_SUCCESS(status))
		{
			heap->segment_reserve += reserved;
			if (needed > heap->segment_commit)
				committed = needed;
			else
				committed = heap->segment_commit;
			status = NtAllocateVirtualMemory((void **)&segment, 0, &committed, MEM_COMMIT, PAGE_READWRITE);
			if (NT_SUCCESS(status)
				&& !RtlpInitializeHeapSegment(heap, segment, unused_index, 0, segment, (BYTE *)segment + committed, (BYTE *)segment + reserved))
				status = STATUS_NO_MEMORY;
			if (NT_SUCCESS(status))
				return segment->first;
			NtFreeVirtualMemory((void **)&segment, &reserved, MEM_RELEASE);
		}
	}
	return 0;
}

// Gives the whole pages inside a free block back to the kernel and puts what is left at both ends into the lists. `units` is the
// length of the block, which is in no list. If nothing can be given back, or if the heap has its caller's `commit` function, the
// whole block goes into the lists.
// @retail 0x2d3fc2
void WINAPI RtlpDeCommitFreeBlock(s_heap *heap, s_heap_block *block, SIZE_T units)
{
	s_heap_segment *segment;
	ULONG_PTR address;
	SIZE_T size;
	s_heap_block *previous, *next, *rest;
	WORD leading, trailing;
	s_heap_range *range;
	NTSTATUS status;

	if (heap->commit != 0)
	{
		RtlpInsertFreeBlock(heap, block, units);
		return;
	}
	// The front end: `address` is the first page that can go, `leading` the units in front of it. A single unit is of no use,
	// as the shortest block has two, so one page more stays. If nothing is left in front, `previous` is the block before.
	previous = 0;
	segment = heap->segments[block->segment];
	address = ((ULONG_PTR)block + (PAGE_SIZE - 1)) & ~(PAGE_SIZE - 1);
	leading = (WORD)((s_heap_block *)address - block);
	if (leading == 1)
	{
		address += PAGE_SIZE;
		leading += PAGE_SIZE / k_unit;
	}
	else if (block->previous_size != 0 && address == (ULONG_PTR)block)
		previous = block - block->previous_size;
	// The back end in the same way, with `trailing` units and the block `next`. `size` is an address until both ends are known.
	next = 0;
	rest = block + units;
	size = (ULONG_PTR)rest & ~(PAGE_SIZE - 1);
	trailing = (WORD)(rest - (s_heap_block *)size);
	if (trailing == 1)
	{
		size -= PAGE_SIZE;
		trailing += PAGE_SIZE / k_unit;
	}
	else if (trailing == 0 && !(block->flags & k_block_last))
		next = rest;
	rest -= trailing;
	if (size > address)
		size -= address;
	else
		size = 0;
	if (size == 0)
	{
		RtlpInsertFreeBlock(heap, block, units);
		return;
	}
	range = RtlpCreateUnCommittedRange(segment);   // only makes sure that there is a record for the pages; it goes back at once
	if (range == 0)
	{
		RtlpInsertFreeBlock(heap, block, units);
		return;
	}
	status = NtFreeVirtualMemory((void **)&address, &size, MEM_DECOMMIT);
	RtlpDestroyUnCommittedRange(segment, range);
	if (NT_SUCCESS(status))
	{
		// a range for the pages, and free blocks for what is left at the two ends
		RtlpInsertUnCommittedPages(segment, address, size);
		segment->uncommitted_pages += size / PAGE_SIZE;
		if (leading != 0)
		{
			block->flags = k_block_last;
			block->size = leading;
			heap->total_free += leading;
			segment->last = block;
			INSERT_FREE_BLOCK(heap, block, leading)
		}
		else if (previous != 0)
		{
			previous->flags |= k_block_last;
			segment->last = previous;
		}
		else if ((ULONG_PTR)segment->last >= address && (ULONG_PTR)segment->last < address + size)
			segment->last = segment->first;
		if (trailing != 0)
		{
			rest->previous_size = 0;
			rest->segment = segment->entry.segment;
			rest->flags = 0;
			rest->size = trailing;
			(rest + trailing)->previous_size = trailing;
			INSERT_FREE_BLOCK(heap, rest, trailing)
			heap->total_free += trailing;
		}
		else if (next != 0)
			next->previous_size = 0;
	}
	else
		RtlpInsertFreeBlock(heap, block, units);
}
