// Making and destroying heaps: RtlCreateHeap and RtlDestroyHeap. xapi_heap.h explains how a heap is built.
// @flags /O1 /Oi
#include "xapi_heap.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);
	unsigned long __cdecl _exception_code(void);

	extern DWORD g_heap_debug_flags;                          // k_heap_debug_ flags; nothing in this library sets them
	extern SIZE_T g_heap_segment_reserve;                     // default: bytes of address space of a new segment
	extern SIZE_T g_heap_segment_commit;                      // default: bytes of a new segment that are committed at once
	// default: the pages of a free block go back to the kernel only if the heap then has this many free bytes
	extern SIZE_T g_heap_decommit_total_threshold;
	extern SIZE_T g_heap_decommit_block_threshold;            // default: only a free block of at least this many bytes gives pages back to the kernel
}

#define k_maximum_direct_threshold (k_maximum_units * k_unit)
#define k_default_reserve (64 * PAGE_SIZE)     // bytes of address space for a new heap, if the caller gives no size at all
#define k_highest_address 0x7ffdefff           // the default of maximum_size
#define k_reserve_granularity 0x10000          // bytes: a `reserve` that is worked out from `commit` is rounded up to this
#define k_tag_records_size 0x60c               // bytes
#define k_first_ranges 8                       // records of ranges that are after the heap's own record
#define k_record_alignment 8                   // bytes, for these records and for the tags
#define k_own_lock ((void *)-1)                // the lock will be after the heap's own record

// Gives a setting that is 0 its default and goes on with `next`, which is in both arms only for the compiler.
#define DEFAULT_THEN(field, value, next) \
	if (settings.field == 0) \
	{ \
		settings.field = value; \
		next \
	} \
	else \
	{ \
		next \
	}
#define LIMIT_DIRECT_THRESHOLD \
	if (settings.direct_threshold == 0 || settings.direct_threshold > k_maximum_direct_threshold) \
		settings.direct_threshold = k_maximum_direct_threshold;

// Makes a heap, in memory of its own or in memory that the caller brings (`base`). Sizes are in bytes, and 0 means a default.
// `lock` is the caller's critical section, or 0 for one of the heap's own; with HEAP_NO_SERIALIZE it must be 0. `parameters` may
// be 0, and are ignored if their `length` is wrong. If they have a `commit` function, the caller must bring the memory, and their
// `initial_commit` and `initial_reserve` count in place of the arguments `commit` and `reserve`: neither may be 0, nor the first larger
// than the second. The heap cannot be HEAP_GROWABLE then. Memory that the caller brings loses what is in its first page, unless it is only
// reserved. Returns 0 on failure.
// @retail 0x2d426c
HANDLE WINAPI RtlCreateHeap(ULONG flags, void *base, SIZE_T reserve, SIZE_T commit, void *lock, s_heap_parameters *parameters)
{
	s_heap_parameters settings;
	MEMORY_BASIC_INFORMATION information;
	s_heap *heap = 0;
	void *committed, *uncommitted;
	SIZE_T size;
	ULONG segment_flags;
	s_heap_range *range, **link;
	LIST_ENTRY *list;
	BYTE *header_end;
	DWORD i;
	NTSTATUS status = 0;

	// the settings and their defaults
	memset(&settings, 0, sizeof(settings));
	if (parameters != 0)
	{
		__try
		{
			if (parameters->length == sizeof(settings))
				memmove(&settings, parameters, sizeof(settings));
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			status = _exception_code();
		}
		if (!NT_SUCCESS(status))
			return 0;
	}
	if (g_heap_debug_flags & k_heap_debug_no_coalesce)
		flags |= HEAP_DISABLE_COALESCE_ON_FREE;
	if (settings.segment_reserve == 0)
		settings.segment_reserve = g_heap_segment_reserve;
	if (settings.segment_commit == 0)
		settings.segment_commit = g_heap_segment_commit;
	DEFAULT_THEN(decommit_block_threshold, g_heap_decommit_block_threshold,
		DEFAULT_THEN(decommit_total_threshold, g_heap_decommit_total_threshold,
			DEFAULT_THEN(maximum_size, k_highest_address, LIMIT_DIRECT_THRESHOLD)))
	if (commit == 0)
	{
		commit = PAGE_SIZE;
		if (reserve == 0)
			reserve = k_default_reserve;
		else
			reserve = ROUND_TO_PAGES(reserve);
	}
	else
	{
		commit = ROUND_TO_PAGES(commit);
		if (reserve == 0)
			reserve = commit + (k_reserve_granularity - 1) & ~(k_reserve_granularity - 1);
		else
			reserve = ROUND_TO_PAGES(reserve);
	}
	// `size` counts the heap's record and what is after it: the lock, some ranges and the tags
	size = sizeof(s_heap);
	if (!(flags & HEAP_NO_SERIALIZE))
	{
		if (lock != 0)
			flags |= k_heap_lock_from_caller;
		else
		{
			size += sizeof(RTL_CRITICAL_SECTION);
			lock = k_own_lock;
		}
	}
	else if (lock != 0)
		return 0;

	// The first segment: memory from `committed` to `uncommitted` can be used, `reserve` bytes from `committed` on belong to it.
	if (base != 0)
	{
		if (settings.commit != 0)
		{
			if (settings.initial_commit == 0)
				return 0;
			if (settings.initial_reserve == 0)
				return 0;
			if (settings.initial_commit > settings.initial_reserve)
				return 0;
			if (flags & HEAP_GROWABLE)
				return 0;
			committed = base;
			uncommitted = (BYTE *)base + settings.initial_commit;
			reserve = settings.initial_reserve;
			memset(base, 0, PAGE_SIZE);
		}
		else
		{
			// asks the kernel what the caller has brought
			if (!NT_SUCCESS(NtQueryVirtualMemory(base, &information)))
				return 0;
			if (information.BaseAddress != base)
				return 0;
			if (information.State == MEM_FREE)
				return 0;
			committed = information.BaseAddress;
			// committed memory at the start, and behind it perhaps some that is only reserved; or all of it is only reserved
			if (information.State == MEM_COMMIT)
			{
				memset(committed, 0, PAGE_SIZE);
				commit = information.RegionSize;
				uncommitted = (BYTE *)committed + commit;
				status = NtQueryVirtualMemory(uncommitted, &information);
				reserve = commit;
				if (NT_SUCCESS(status) && information.State == MEM_RESERVE)
					reserve = information.RegionSize + commit;
			}
			else
			{
				commit = PAGE_SIZE;
				uncommitted = committed;
			}
		}
		segment_flags = k_segment_from_caller;
		heap = (s_heap *)base;
	}
	else
	{
		if (settings.commit != 0)
			return 0;
		if (!NT_SUCCESS(NtAllocateVirtualMemory((void **)&heap, 0, &reserve, MEM_RESERVE, PAGE_READWRITE)))
			return 0;
		segment_flags = 0;
		if (commit == 0)
			commit = PAGE_SIZE;
		uncommitted = committed = heap;
	}
	// nothing is committed yet: the first part
	if (committed == uncommitted)
	{
		if (!NT_SUCCESS(NtAllocateVirtualMemory(&committed, 0, &commit, MEM_COMMIT, PAGE_READWRITE)))
		{
			if (base == 0)
				NtFreeVirtualMemory((void **)&heap, &reserve, MEM_RELEASE);
			return 0;
		}
		uncommitted = (BYTE *)uncommitted + commit;
	}

	// the records after the heap's own: ranges that are not in use yet, and the tags
	range = (s_heap_range *)((ULONG_PTR)(heap + 1) + (k_record_alignment - 1) & ~(k_record_alignment - 1));
	size += k_first_ranges * sizeof(s_heap_range);
	link = &heap->unused_ranges;
	i = k_first_ranges;
	while (i--)
	{
		*link = range;
		link = &range->next;
		range++;
	}
	header_end = (BYTE *)range;
	*link = 0;
	if (g_heap_debug_flags & k_heap_debug_tags)
	{
		heap->tag_records = (void *)((ULONG_PTR)header_end + (k_record_alignment - 1) & ~(k_record_alignment - 1));
		size += k_tag_records_size;
		header_end = (BYTE *)heap->tag_records + k_tag_records_size;
	}
	// the heap's own record, with empty lists
	size = size + (k_unit - 1) & ~(k_unit - 1);
	heap->entry.size = (WORD)(size / k_unit);
	heap->entry.flags = k_block_busy;
	heap->signature = k_heap_signature;
	heap->flags = flags;
	heap->forced_flags = flags & k_heap_forced_flags;
	heap->field_170 = 0xffff;
	heap->header_size = (WORD)(header_end - (BYTE *)heap);
	heap->field_3c = 0;
	list = &heap->free_lists[0];
	i = k_free_lists;
	while (i--)
	{
		InitializeListHead(list);
		list++;
	}
	InitializeListHead(&heap->direct_blocks);
	// Set up the lock before handing the remaining space to the first segment.
	if (lock == k_own_lock)
	{
		lock = header_end;
		RtlInitializeCriticalSection((PRTL_CRITICAL_SECTION)lock);
	}
	heap->lock = (PRTL_CRITICAL_SECTION)lock;
	if (!RtlpInitializeHeapSegment(heap, (s_heap_segment *)((BYTE *)heap + size), 0, segment_flags, committed, uncommitted, (BYTE *)committed + reserve))
		return 0;                            // as in the original the memory for the heap, which this function has taken, is not given back
	heap->field_38 = 0;
	heap->segment_reserve = settings.segment_reserve;
	heap->segment_commit = settings.segment_commit;
	// The block lists count heap units. The caller gave the thresholds in bytes.
	heap->decommit_block_threshold = settings.decommit_block_threshold / k_unit;
	heap->decommit_total_threshold = settings.decommit_total_threshold / k_unit;
	heap->maximum_size = settings.maximum_size;
	heap->direct_threshold = (settings.direct_threshold + (k_unit - 1)) / k_unit;
	heap->commit = settings.commit;
	heap->alignment_round = k_unit + (k_unit - 1);
	heap->alignment_mask = ~(k_unit - 1);
	return heap;
}

// Gives all memory of a heap back to the kernel, except what the caller of RtlCreateHeap has brought. Always returns 0.
// @retail 0x2d3861
HANDLE WINAPI RtlDestroyHeap(HANDLE handle)
{
	s_heap *heap = (s_heap *)handle;
	LIST_ENTRY *entry;
	s_heap_range_page *page;
	void *base;
	SIZE_T size;
	DWORD i;

	if (heap == 0)
		return 0;
	entry = heap->direct_blocks.Flink;
	while (&heap->direct_blocks != entry)
	{
		base = entry;
		entry = entry->Flink;
		size = 0;
		NtFreeVirtualMemory(&base, &size, MEM_RELEASE);
	}
	if (!(heap->flags & HEAP_NO_SERIALIZE))
		heap->lock = 0;
	page = heap->range_pages;
	heap->range_pages = 0;
	while (page != 0)
	{
		base = page;
		page = page->next;
		size = 0;
		NtFreeVirtualMemory(&base, &size, MEM_RELEASE);
	}
	// the first segment comes last, because the heap's own record is in it
	i = k_heap_segments;
	while (i--)
	{
		s_heap_segment *segment = heap->segments[i];
		if (segment != 0)
			RtlpDestroyHeapSegment(segment);
	}
	return 0;
}
