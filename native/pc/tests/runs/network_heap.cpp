// A run of the heap for the network code of the game (src/other): asks for pieces in a random row, makes them longer and shorter, and gives them back, as
// native/other/tests/test_other.py does it beside the original.
#include "runs.h"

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
bool length_of(void *heap, void *piece, long *size) __asm__("_ZN11c_front_end19get_allocation_sizeEPvP" L);
bool contains(void *heap, void *piece) __asm__("_ZN11c_front_end8containsEPv");
bool next_piece(void *heap, bool *allocated, void **piece, long *size) __asm__("_ZN11c_front_end15next_allocationEPbPPvP" L);
bool trim(void *heap, long kept) __asm__("_ZN11c_front_end4trimE" L);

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

static void random_pieces(long ready, bool locks)
{
	static const long k_small[] = { 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 640, 768, 896, 960 };
	static const long k_large[] = { 0x400, 0x800, 0xc00, 0x1000, 0x1400, 0x1800, 0x1c00, 0x2000, 0x2800, 0x3000, 0x4000, 0x5400, 0x8000, 0x10000, 0x10000 };
	static const long k_vectors[] = { 1, 4, 16, 64, 0 };
	s_cache_description small[29], large[16];
	struct { void *piece; long size; } pieces[60] = {};
	static byte heap[0x80] __attribute__((aligned(16)));
	c_area_source source;
	long actual = 0, size = 0;

	describe(small, k_small, 28, ready);
	describe(large, k_large, 15, ready);
	heap_make(heap, small, large, 0x80, 0, 0x400, 0x40000, k_vectors, &source, ready > 0, false, 4, 0x400, locks);
	for (dword i = 0; i < 1200; i++)
	{
		const dword number = random_number(60);
		auto &one = pieces[number];
		const byte mark = (byte)(number + 1);
		size = random_number(random_number(6) == 0 ? 100000 : random_number(3) == 0 ? 3000 : 200) + 1;
		if (one.piece == 0)
		{
			const bool zeros = random_number(3) == 0;
			one.piece = new_piece(heap, size, &actual, zeros);
			say("%d bytes: %d %d, in the heap: %d\n", (int)size, one.piece != 0, (int)actual, contains(heap, one.piece));
			if (zeros && !is_filled(one.piece, size, 0))
				say("  it is not empty\n");
		}
		else if (random_number(4) == 0)
		{
			void *now = resize(heap, one.piece, size, 64, &actual, false, false);
			say("%d bytes now: %d %d\n", (int)size, now != 0, (int)actual);
			if (now == 0)                               // it need not move for so few bytes more, but is too short: it stays as it was
				continue;
			if (!is_filled(now, MIN(size, one.size), mark))
				say("  the content is another one\n");
			one.piece = now;
		}
		else
		{
			if (!is_filled(one.piece, one.size, mark))
				say("  something was written over a piece of %d bytes\n", (int)one.size);
			say("freed: %d\n", delete_piece(heap, one.piece, 0));
			one.piece = 0;
			continue;
		}
		one.size = size;
		fill(one.piece, size, mark);
	}
	// many at the same time, and a walk through all that is there
	void *many[200];
	say("many: %d", new_pieces(heap, &size, many, 200, 56, &actual, false));
	say(", %d of %d bytes\n", (int)size, (int)actual);
	bool allocated = false;
	void *at = 0;
	dword count = 0, bytes = 0;
	while (ready == 0 && next_piece(heap, &allocated, &at, &size))
		if (allocated)
		{
			count++;
			bytes += size;
		}
	say("a walk finds %u pieces with %u bytes\n", (unsigned)count, (unsigned)bytes);
	say("freed: %d\n", delete_pieces(heap, 200, many, 56));
	for (auto &one : pieces)
		if (one.piece != 0)
			delete_piece(heap, one.piece, 0);
	say("nothing is kept: %d\n", trim(heap, 0));
	heap_end(heap);
}

void network_heap()
{
	random_pieces(0, false);
	random_pieces(8, false);
	random_pieces(32, true);
}
