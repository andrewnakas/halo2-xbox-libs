// The heap of the base library. heap_blocks.cpp allocates, frees and resizes blocks: begin there, with RtlAllocateHeap and
// RtlFreeHeap. heap_segments.cpp gets memory from the kernel and gives it back, heap_create.cpp makes and destroys heaps.
//
// A heap has up to 64 segments. A segment is a piece of reserved address space of which a part, or all, is committed, that is, has
// memory behind it. The ranges of a segment say which parts have none. The committed memory is divided into blocks without gaps.
// A block in a segment begins with its header. Its size counts in units of 16 bytes, the header included.
//
// Free blocks hang in lists. There is one for each size below 128 units, and a bit for each of these says whether it has blocks.
// All longer blocks are in the first list, the shortest first, which needs no bit.
//
// A block of 128 units or more that is also longer than direct_threshold gets memory of its own straight from the kernel, if the heap
// may grow; else it is refused. Such a direct block has an s_heap_direct in front. Its size field counts the excess bytes.
#pragma once
#include "xapi_lib.h"
#include "layout_checks.h"

#define k_unit sizeof(s_heap_block)            // 16 bytes on the console
#define k_free_lists 128                       // a block of fewer units is in the list of its size, a longer one in the first list
#define k_heap_segments 64
#define k_maximum_units 0xff00                 // of one block
#define k_fill_pattern 0xfeeefeee              // free memory with k_block_filled; nothing in this library fills it

// ---- flags for a heap or one call (public names of Windows)

#define HEAP_NO_SERIALIZE 1                  // without the lock
#define HEAP_GROWABLE 2
#define HEAP_GENERATE_EXCEPTIONS 4
#define HEAP_REALLOC_IN_PLACE_ONLY 0x10
#define HEAP_DISABLE_COALESCE_ON_FREE 0x80
#define k_heap_settable_user_value 0x100       // a caller wants to keep a value with the block. RtlReAllocateHeap counts an s_heap_extra for it;
                                               // but RtlAllocateHeap makes one only for a direct block, and that one always has it
#define k_heap_settable_user_flags 0xe00       // three bits that a caller may keep with a block, see k_block_user_flags. Only a block that grows in
                                               // its place takes them over; RtlAllocateHeap ignores them
#define k_user_flags_shift 4                   // in the flags of the block they are this many bits lower
#define k_heap_private 0x1000                  // the class of heaps that HeapCreate makes
#define k_heap_lock_from_caller 0x80000000
#define k_heap_tag_shift 18                    // twelve bits: a number that groups blocks for debugging
#define k_heap_tag_mask 0x3ffc0000
#define k_extra_tag_stays 0x8000               // in s_heap_extra.tag: the tag does not go along when the block moves
#define k_heap_forced_flags 0x6001007d         // which flags of a heap hold for each call as well

#define k_heap_debug_tags 0x800                // flags of g_heap_debug_flags, as in the global flags of Windows: tags in use
#define k_heap_debug_no_coalesce 0x200000      // only leaves a flag in the heap: RtlFreeHeap joins freed blocks anyway

struct s_heap;

struct s_heap_parameters                     // 0x30 bytes
{
	DWORD length;                            // of this record, which counts only if this is right. Sizes are in bytes, and 0 means the default
	SIZE_T segment_reserve;                  // 0x4: address space of a new segment
	SIZE_T segment_commit;                   // 0x8: how much of it is committed at once
	SIZE_T decommit_block_threshold;         // 0xc: only a free block of at least this size gives pages back to the kernel ..
	SIZE_T decommit_total_threshold;         // 0x10: .. and only when at least this much is free in the whole heap
	SIZE_T maximum_size;                     // 0x14: is only copied into the heap; nothing in this library uses it there
	SIZE_T direct_threshold;                 // 0x18: longer blocks come straight from the kernel, see the head of this file
	SIZE_T initial_commit;                   // 0x1c: these two count only with `commit`, and must not be 0 then
	SIZE_T initial_reserve;                  // 0x20
	NTSTATUS (__stdcall *commit)(s_heap *heap, void **address, SIZE_T *size);   // 0x24: the caller's way to commit memory
	DWORD reserved[2];                       // 0x28: nothing here looks at them
};
CHECK_SIZE(s_heap_parameters, 0x30);

#define k_block_busy 1
#define k_block_extra 2                        // the block has an s_heap_extra, see RtlpGetExtraStuffPointer
#define k_block_filled 4                       // free, and filled with k_fill_pattern
#define k_block_direct 8                       // memory straight from the kernel
#define k_block_last 0x10                      // the last one before memory that is not committed, or before the end of the segment
#define k_block_user_flags 0xe0                // k_heap_settable_user_flags, k_user_flags_shift bits lower

struct s_heap_block                          // one unit
{
	WORD size;                               // in units with the header. For a direct block, excess bytes instead
	WORD previous_size;                      // that of the block in front, in units; 0 if there is none
	BYTE segment;                            // its index in the heap
	BYTE flags;                              // k_block_ flags
	BYTE unused_bytes;                       // header and rounding for a busy segment block, including any extra record
	BYTE tag;                                // see k_heap_tag_shift
	LIST_ENTRY free;                         // 0x8: only while the block is free
};
CHECK_SIZE(s_heap_block, 0x10);

struct s_heap_extra                          // more about a block, 16 bytes: in its last unit, or for a direct block in its s_heap_direct
{
	WORD unknown_0;                          // nothing uses it
	WORD tag;                                // see k_heap_tag_shift and k_extra_tag_stays
	DWORD carried_value;                     // 0x4: goes along when the block moves, if the new block has such a record too
	DWORD unknown_8[2];                      // nothing uses them
};
CHECK_SIZE(s_heap_extra, 0x10);

struct s_heap_direct                         // in front of memory straight from the kernel, 0x30 bytes
{
	LIST_ENTRY entry;                        // in s_heap.direct_blocks
	s_heap_extra extra;                      // 0x8
	SIZE_T committed;                        // 0x18: bytes, with this record
	SIZE_T reserved;                         // 0x1c: bytes originally allocated, unchanged when the block shrinks
	s_heap_block block;                      // 0x20: here `size` is no length, but the number of bytes that the caller did not ask for
};
CHECK_SIZE(s_heap_direct, 0x30);

struct s_heap_notify { void *memory; SIZE_T size; DWORD field_8; };   // debug monitor. Size is in bytes, 0 on free. field_8 is always 0
CHECK_SIZE(s_heap_notify, 0xc);

struct s_heap_range                          // reserved memory that is not committed
{
	s_heap_range *next;                      // with a higher address, or the next record that is not in use
	ULONG_PTR address;
	SIZE_T size;                             // bytes from address
	DWORD unknown_c;                         // nothing uses it
};
CHECK_SIZE(s_heap_range, 0x10);

struct s_heap_range_page                     // memory for the records of ranges; they are after this one
{
	s_heap_range_page *next;
	SIZE_T reserved;                         // bytes for this group of records
	SIZE_T committed;                        // bytes committed so far, including this header
	DWORD unknown_c;                         // nothing uses it
};
CHECK_SIZE(s_heap_range_page, 0x10);

struct s_heap_segment                        // 0x48 bytes
{
	s_heap_block entry;                      // a block in use, which covers this record
	DWORD signature;                         // 0x10: k_segment_signature
	DWORD flags;                             // 0x14: k_segment_from_caller
	s_heap *heap;                            // 0x18
	SIZE_T largest_range;                    // 0x1c, in bytes
	void *base;                              // 0x20
	DWORD page_count;                        // 0x24: all pages, committed or not
	s_heap_block *first;                     // 0x28: first block after the segment header
	s_heap_block *end;                       // 0x2c: first block past the reserved memory
	DWORD uncommitted_pages;                 // 0x30
	DWORD range_count;                       // 0x34
	s_heap_range *ranges;                    // 0x38: uncommitted ranges in order of increasing address
	DWORD unknown_3c;                        // nothing uses it
	s_heap_block *last;                      // 0x40: where to look first for a block with k_block_last: the newest one, or `first`
	DWORD unknown_44;                        // nothing uses it
};
CHECK_SIZE(s_heap_segment, 0x48);

#define k_segment_signature 0xffeeffee
#define k_segment_from_caller 1                // its memory is not the heap's own

struct s_heap                                // 0x590 bytes
{
	s_heap_block entry;                      // a block in use, which covers this record and what belongs to it: ranges, tags and the lock
	DWORD signature;                         // 0x10: k_heap_signature
	DWORD flags;                             // 0x14: HEAP_ flags and the private flags above, including k_heap_lock_from_caller
	DWORD forced_flags;                      // 0x18: those that hold for each call
	DWORD direct_threshold;                  // 0x1c, in units
	SIZE_T segment_reserve;                  // 0x20: bytes for the next segment; grows with each one
	SIZE_T segment_commit;                   // 0x24: minimum bytes to commit when a new segment is added
	DWORD decommit_block_threshold;          // 0x28, in units
	DWORD decommit_total_threshold;          // 0x2c, in units
	DWORD total_free;                        // 0x30: in units. RtlpGrowBlockInPlace can count the same free units twice
	SIZE_T maximum_size;                     // 0x34: never read
	WORD field_38;                           // set to 0; nothing reads it
	WORD header_size;                        // 0x3a: bytes of this record with ranges and tags, without the lock; never read
	void *field_3c;                          // set to 0; nothing reads it
	DWORD unknown_40[2];                     // nothing uses them
	s_heap_range_page *range_pages;          // 0x48
	s_heap_range *unused_ranges;             // 0x4c: records of ranges that are not in use
	DWORD alignment_round;                   // 0x50: 31, for a header and rounding up
	DWORD alignment_mask;                    // 0x54: ~15
	LIST_ENTRY direct_blocks;                // 0x58: s_heap_direct
	s_heap_segment *segments[k_heap_segments];  // 0x60
	BYTE free_bits[16];                      // 0x160: which free lists have blocks; says nothing about the first one
	WORD field_170;                          // set to 0xffff; nothing reads it
	WORD unknown_172[5];                     // nothing uses them
	void *tag_records;                       // 0x17c: 0 without k_heap_debug_tags
	LIST_ENTRY free_lists[k_free_lists];     // 0x180
	RTL_CRITICAL_SECTION *lock;              // 0x580: 0 with HEAP_NO_SERIALIZE
	NTSTATUS (__stdcall *commit)(s_heap *heap, void **address, SIZE_T *size);   // 0x584: the caller's way to commit memory, or 0
	DWORD unknown_588[2];                    // nothing uses them
};
CHECK_SIZE(s_heap, 0x590);

#define k_heap_signature 0xeeffeeff

extern "C"
{
	HANDLE WINAPI RtlCreateHeap(ULONG flags, void *base, SIZE_T reserve, SIZE_T commit, void *lock, s_heap_parameters *parameters);
	HANDLE WINAPI RtlDestroyHeap(HANDLE heap);
	SIZE_T WINAPI RtlSizeHeap(HANDLE heap, ULONG flags, void *memory);
	s_heap_range *WINAPI RtlpCreateUnCommittedRange(s_heap_segment *segment);
	void WINAPI RtlpDestroyUnCommittedRange(s_heap_segment *segment, s_heap_range *range);
	void WINAPI RtlpInsertUnCommittedPages(s_heap_segment *segment, ULONG_PTR address, SIZE_T size);
	s_heap_block *WINAPI RtlpFindAndCommitPages(s_heap *heap, s_heap_segment *segment, SIZE_T *size, void *wanted);
	NTSTATUS WINAPI RtlpDestroyHeapSegment(s_heap_segment *segment);
	s_heap_block *WINAPI RtlpCoalesceFreeBlocks(s_heap *heap, s_heap_block *block, SIZE_T *size_in_units, BOOLEAN listed);
	void WINAPI RtlpInsertFreeBlock(s_heap *heap, s_heap_block *block, SIZE_T size_in_units);
	void *WINAPI RtlpGetExtraStuffPointer(s_heap_block *block);
	BOOLEAN WINAPI RtlpGrowBlockInPlace(s_heap *heap, ULONG flags, s_heap_block *block, SIZE_T bytes, SIZE_T units);
	BOOLEAN WINAPI RtlpInitializeHeapSegment(s_heap *heap, s_heap_segment *segment, UCHAR index, ULONG flags, void *base, void *uncommitted, void *end);
	s_heap_block *WINAPI RtlpExtendHeap(s_heap *heap, SIZE_T size);
	void WINAPI RtlpDeCommitFreeBlock(s_heap *heap, s_heap_block *block, SIZE_T units);
	void *WINAPI RtlAllocateHeap(HANDLE heap, ULONG flags, SIZE_T size);
	BOOLEAN WINAPI RtlFreeHeap(HANDLE heap, ULONG flags, void *memory);
	void *WINAPI RtlReAllocateHeap(HANDLE heap, ULONG flags, void *memory, SIZE_T size);
}

// ---- macros for the free lists. They are macros because each use must become code of its own

// Notes that the list of the block's size has blocks.
#define SET_FREE_BIT(heap, block) \
	{ \
		DWORD bit_byte = (block)->size >> 3; \
		DWORD bit_mask = 1 << ((block)->size & 7); \
		(heap)->free_bits[bit_byte] |= bit_mask; \
	}

// Notes that the list of the block's size is empty. The bit must be set.
#define CLEAR_FREE_BIT(heap, block) \
	{ \
		DWORD bit_byte = (block)->size >> 3; \
		DWORD bit_mask = 1 << ((block)->size & 7); \
		(heap)->free_bits[bit_byte] ^= bit_mask; \
	}

// Marks a block as free and puts it into its list; `units` is its length. The caller counts it in total_free.
#define INSERT_FREE_BLOCK(heap, block, units) \
	{ \
		LIST_ENTRY *place, *item; \
		s_heap_block *other; \
		(block)->flags &= ~(k_block_busy | k_block_extra | k_block_filled); \
		if ((units) < k_free_lists) \
		{ \
			place = &(heap)->free_lists[units]; \
			if (IsListEmpty(place)) \
				SET_FREE_BIT(heap, block) \
		} \
		else \
		{ \
			place = &(heap)->free_lists[0]; \
			item = place->Flink; \
			while (place != item) \
			{ \
				other = CONTAINING_RECORD(item, s_heap_block, free); \
				if ((units) <= other->size) \
					break; \
				item = item->Flink; \
			} \
			place = item; \
		} \
		InsertTailList(place, &(block)->free) \
	}
