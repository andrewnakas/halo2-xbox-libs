// Build the same test heap for the PC comparison and the independent allocation checks.
#pragma once
struct s_cache_description { long allocation_size, stack_size, chunk_size, page_size; };         // as in src/other/heap_front_end.cpp
struct c_area_source              // the usual source of the heap's memory, as in other_lib.h, whose pointers to methods are longer than those of the network library
{
	c_area_source();
	virtual void delete_area(void *address, long size, bool for_page);
	virtual long get_page_size();
	virtual void *new_area(long alignment_mask, long size, bool for_page);
	virtual ~c_area_source();
};

// The heap's constructor and its methods stand in heap_front_end.cpp, and no header has them. For the linker a method is a function that gets the object first. In
// the names of its parameters `long` is an `int` where it has 64 bits (native/port.h).
#if __SIZEOF_LONG__ == 8
#define L "i"
#else
#define L "l"
#endif
void heap_make(void *heap, const s_cache_description *small, const s_cache_description *large, long recent, long threshold, long hash, long kept,
	const long *vectors, c_area_source *source, bool keeps_ready, bool shared, long small_stride, long large_stride, bool locks)
	__asm__("_ZN11c_front_endC1EPK19s_cache_descriptionS2_" L L L L "PK" L "P13c_area_sourcebb" L L "b");
void heap_end(void *heap) __asm__("_ZN11c_front_endD1Ev");
void *new_piece(void *heap, long size, long *actual, bool zero) __asm__("_ZN11c_front_end14new_allocationE" L "P" L "b");
bool delete_piece(void *heap, void *piece, long size) __asm__("_ZN11c_front_end17delete_allocationEPv" L);
void *resize(void *heap, void *piece, long size, long change, long *actual, bool keep_old, bool zero) __asm__("_ZN11c_front_end6resizeEPv" L L "P" L "bb");
bool new_pieces(void *heap, long *got, void **pieces, long count, long size, long *actual, bool zero)
	__asm__("_ZN11c_front_end12multiple_newEP" L "PPv" L L "S0_b");
bool delete_pieces(void *heap, long count, void **pieces, long size) __asm__("_ZN11c_front_end15multiple_deleteE" L "PPv" L);
bool contains(void *heap, void *piece) __asm__("_ZN11c_front_end8containsEPv");
bool next_piece(void *heap, bool *allocated, void **piece, long *size) __asm__("_ZN11c_front_end15next_allocationEPbPPvP" L);
bool trim(void *heap, long kept) __asm__("_ZN11c_front_end4trimE" L);

bool piece_size(void *heap, void *piece, long *size) __asm__("_ZN11c_front_end19get_allocation_sizeEPvP" L);
bool allocated(void *heap, void *piece, long *size) __asm__("_ZN11c_front_end12is_allocatedEPvP" L);
void lock_heap(void *) __asm__("_ZN11c_front_end8lock_allEv");
void unlock_heap(void *) __asm__("_ZN11c_front_end10unlock_allEv");
void clear_heap(void *, bool) __asm__("_ZN11c_front_end10delete_allEb");
void *permanent(void *, long) __asm__("_ZN11c_front_end13new_permanentE" L);
#undef L

// The descriptions of the caches, as in test_other.py: each has the length of its pieces, how many it keeps ready, and the lengths of its chunks and pages.
static void describe(s_cache_description *row, const long *lengths, dword count, long ready)
{
	static const long k_pages[][2] = { { 56, 0x200 }, { 112, 0x400 }, { 224, 0x800 }, { 960, 0x1000 }, { 0xc00, 0x2000 }, { 0x10000, 0x10000 } };
	for (dword i = 0; i < count; i++, row++)
	{
		dword page = 0;
		while (lengths[i] > k_pages[page][0])
			page++;
		const long values[] = { lengths[i], lengths[i] < 0x2000 ? ready : 0, lengths[i] < 0x18 ? 0x40 : k_pages[page][1], k_pages[page][1] };
		memcpy(row, values, sizeof(values));
	}
	memset(row, 0, sizeof(*row));
}

static void start_heap(void *heap, c_area_source &source, long ready, bool locks, bool shared = false, long chunk = 0)
{
	static const long k_small[] = { 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 640, 768, 896, 960 };
	static const long k_large[] = { 0x400, 0x800, 0xc00, 0x1000, 0x1400, 0x1800, 0x1c00, 0x2000, 0x2800, 0x3000, 0x4000, 0x5400, 0x8000, 0x10000, 0x10000 };
	static const long k_vectors[] = { 1, 4, 16, 64, 0 };
	s_cache_description small[29], large[16];
	describe(small, k_small, 28, ready);
	describe(large, k_large, 15, ready);
	if (chunk)
		small[4].chunk_size = chunk;

	heap_make(heap, small, large, 0x80, 0, 0x400, 0x40000, k_vectors, &source, ready > 0, shared, 4, 0x400, locks);
}
