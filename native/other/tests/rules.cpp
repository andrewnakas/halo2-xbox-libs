// Live allocations have separate storage, retain every byte and return all areas to the source.
#include "pc.h"
#include "heap_setup.h"
#include "initializers_lib.h"
#include <assert.h>

struct s_block
{
	byte *data;
	long capacity;
	byte mark;
};

static void check_bytes(const byte *data, long count, byte mark)
{
	for (long i = 0; i < count; i++)
		assert(data[i] == mark);
}

// The size queries and a walk must account for every live allocation, including its last byte.
static void check_live(void *heap, s_block *blocks, int count)
{
	bool found[128] = {};
	for (int i = 0; i < count; i++)
	{
		auto a = blocks[i];
		long size = 0;
		assert(piece_size(heap, a.data, &size) && size == a.capacity);
		size = -1;
		assert(allocated(heap, a.data, &size) && size == a.capacity);
		// The page lookup covers the first 64 KB of an external allocation.
		assert(contains(heap, a.data + MIN(size, 65536) - 1));
		for (int j = 0; j < i; j++)
		{
			auto b = blocks[j];
			assert((size_t)a.data >= (size_t)b.data + b.capacity || (size_t)b.data >= (size_t)a.data + a.capacity);
		}
		check_bytes(a.data, size, a.mark);
	}
	bool busy;
	void *at = 0;
	long size;
	while (next_piece(heap, &busy, &at, &size))
		for (int i = 0; i < count; i++)
			if (at == blocks[i].data)
			{
				assert(busy && !found[i] && size == blocks[i].capacity);
				found[i] = true;
			}
	for (int i = 0; i < count; i++)
		assert(found[i]);
}

// Growing the page table must preserve every block. Freeing in a different order must find each one.
static void many_pages(void *heap)
{
	static void *pieces[8192];
	long size;
	for (int i = 0; i < 8192; i += 512)
	{
		assert(new_pieces(heap, 0, pieces + i, 512, 56, &size, false) && size == 56);
		for (int j = i; j < i + 512; j++)
			memcpy(pieces[j], &j, sizeof(j));
	}
	for (int i = 0; i < 8192; i++)
	{
		int index = (i * 101) % 8192;
		assert(allocated(heap, pieces[index], &size) && size == 56);
		assert(!memcmp(pieces[index], &index, sizeof(index)));
		assert(delete_piece(heap, pieces[index], 0));
	}
	assert(trim(heap, 0));
}

// A resize preserves the common prefix. If moving is forbidden, a failed growth leaves the block intact.
static void exercise(long ready, bool locks)
{
	c_area_source source;
	alignas(16) byte heap[128];
	const s_left before = what_is_left();
	start_heap(heap, source, ready, locks);
	const long requests[] = { 1, 4, 5, 16, 17, 55, 56, 57, 191, 960, 961, 1024, 4095, 4096, 8193, 65536, 65537 };
	s_block live[128];
	const int kinds = sizeof(requests) / sizeof(requests[0]);
	const int count = kinds * 5;
	for (int i = 0; i < count; i++)
	{
		auto &a = live[i];
		long request = requests[i % kinds];
		a.data = (byte *)new_piece(heap, request, &a.capacity, true);
		assert(a.data && a.capacity >= request);
		check_bytes(a.data, a.capacity, 0);
		a.mark = i + 1;
		memset(a.data, a.mark, a.capacity);
	}
	check_live(heap, live, count);
	for (int i = 0; i < count; i += 2)
	{
		auto &a = live[i];
		long capacity;
		assert(!resize(heap, a.data, a.capacity + 1, 0, &capacity, false, false));
		check_bytes(a.data, a.capacity, a.mark);
		const long request = i % 4 ? 8 : a.capacity + 101;
		byte *now = (byte *)resize(heap, a.data, request, 1, &capacity, false, true);
		assert(now && capacity >= request);
		const long kept = MIN(request, a.capacity);
		check_bytes(now, kept, a.mark);
		if (now != a.data)
			check_bytes(now + kept, capacity - kept, 0);
		a.data = now;
		a.capacity = capacity;
		memset(now, a.mark, capacity);
	}
	check_live(heap, live, count);
	for (int i = count - 1; i >= 0; i--)
	{
		auto a = live[i];
		check_bytes(a.data, a.capacity, a.mark);
		assert(delete_piece(heap, a.data, i % 2 ? a.capacity : 0));
	}

	// A batch may reuse freed pages. Every requested piece must be available and independently writable.
	void *pieces[128];
	long got, size;
	assert(new_pieces(heap, &got, pieces, 128, 56, &size, true) && got == 128 && size == 56);
	for (int i = 0; i < got; i++)
	{
		live[i] = { (byte *)pieces[i], size, (byte)(i + 1) };
		check_bytes(live[i].data, size, 0);
		memset(pieces[i], live[i].mark, size);
	}
	check_live(heap, live, got);
	assert(delete_pieces(heap, got, pieces, size));
	assert(trim(heap, 0));

	// Batch outputs are optional. A copy leaves two independent live blocks.
	assert(new_pieces(heap, 0, pieces, 3, 64, 0, false));
	assert(delete_pieces(heap, 3, pieces, 0));
	byte *first = (byte *)new_piece(heap, 64, &size, false);
	assert(first && size == 64);
	memset(first, 45, 64);
	byte *copy = (byte *)resize(heap, first, 66000, 1, &size, true, false);
	assert(copy && copy != first && size == 66000 && allocated(heap, first, 0));
	check_bytes(copy, 64, 45);
	memset(copy, 10, 64);
	check_bytes(first, 64, 45);
	assert(resize(heap, copy, 65999, 0, &size, false, false) == copy && size == 66000);
	assert(delete_piece(heap, first, 64) && delete_piece(heap, copy, 0));
	assert(trim(heap, 0));
	many_pages(heap);
	heap_end(heap);
	const s_left after = what_is_left();
	assert(after.ranges == before.ranges && after.pages == before.pages && after.blocks == before.blocks);
}

// Five 20-byte blocks fit in a 104-byte chunk. The four spare bytes separate consecutive chunks.
static void shared_pages()
{
	const s_left before = what_is_left();
	c_area_source source;
	alignas(16) byte a[128], b[128];
	start_heap(a, source, 0, true, true, 104);
	start_heap(b, source, 0, true, true);
	lock_heap(a);
	lock_heap(a);
	void *blocks[60];
	long actual, width;
	assert(new_pieces(a, &actual, blocks, 60, 20, &width, false) && actual == 60 && width == 20);
	unlock_heap(a);
	unlock_heap(a);
	int gaps = 0;
	for (int i = 0; i < 60; i++)
	{
		auto p = (byte *)blocks[i];
		assert(contains(b, p) && piece_size(b, p, &width) && width == 20);
		assert(allocated(a, p, 0) && !allocated(a, p + 4, 0));
		for (void *q : blocks)
			if ((size_t)q + 24 == (size_t)p)
				gaps++;
	}
	assert(gaps);
	for (void *p : blocks)
		assert(delete_piece(b, p, 0));
	heap_end(a);
	assert(new_piece(b, 1, 0, false));
	clear_heap(b, false);
	heap_end(b);
	assert(what_is_left().ranges == before.ranges);
}

// Each permanent block takes most of a 4 KB page. Even a table with four-byte pointers needs another page.
static void permanent_pages()
{
	const s_left before = what_is_left();
	c_area_source source;
	alignas(16) byte heap[128];
	start_heap(heap, source, 8, true);
	byte *saved[1025];
	assert(!permanent(heap, 0) && !new_piece(heap, -1, 0, false));
	for (int i = 0; i < 1025; i++)
	{
		saved[i] = (byte *)permanent(heap, 4095);
		assert(saved[i]);
		memcpy(saved[i], &i, sizeof(i));
		saved[i][4094] = (byte)i;
	}
	for (int pass = 0; pass < 2; pass++)
	{
		void *pieces[12];
		long size;
		assert(!new_pieces(heap, 0, pieces, 0, 1, 0, false) && !delete_pieces(heap, 0, pieces, 0));
		assert(new_pieces(heap, 0, pieces, 8, 0, &size, false) && size == 4);
		for (int i = 0; i < 8; i++)
			memset(pieces[i], 57, size);
		assert(delete_pieces(heap, 8, pieces, size));
		assert(new_pieces(heap, 0, pieces, 8, 4, &size, true) && size == 4);
		for (int i = 0; i < 8; i++)
			check_bytes((byte *)pieces[i], size, 0);
		assert(new_piece(heap, 65537, 0, false));
		clear_heap(heap, !pass);
		assert(trim(heap, 0));
		for (int i = 0; i < 1025; i++)
			assert(!memcmp(saved[i], &i, sizeof(i)) && saved[i][4094] == (byte)i);
	}
	heap_end(heap);
	assert(what_is_left().ranges == before.ranges);
}

// Give the caller two external blocks, then decline the rest of the batch.
struct c_small_source : c_area_source
{
	int left = 2;
	void *new_area(long mask, long bytes, bool page) override
	{
		if (page && bytes > 65536)
		{
			if (!left)
				return 0;
			left--;
		}
		return c_area_source::new_area(mask, bytes, page);
	}
};

static void short_batch()
{
	c_small_source source;
	alignas(16) byte heap[128];
	start_heap(heap, source, 8, true);
	void *pieces[4];
	long got, size;
	assert(!new_pieces(heap, &got, pieces, 4, 70000, &size, false));
	assert(got == 2 && size == 70000 && pieces[0] != pieces[1]);
	assert(allocated(heap, pieces[0], 0) && allocated(heap, pieces[1], 0));
	assert(delete_pieces(heap, got, pieces, size));

	// Leave blocks on both stacks. Trim must give them all back to their pages.
	for (int i = 0; i < 2; i++)
	{
		auto before = what_is_left();
		assert(new_pieces(heap, &got, pieces, 4, 32, &size, false) && got == 4);
		for (void *p : pieces)
			assert(delete_piece(heap, p, size));
		assert(trim(heap, 0));
		for (void *p : pieces)
			assert(!allocated(heap, p, 0));
		if (i)
			assert(what_is_left().pages == before.pages);
	}
	heap_end(heap);
}

static void (*cleanup)();
extern "C" int title_atexit(void (*function)()) { cleanup = function; return 0; }
extern s_virtual_object g_heap_area_source;
extern const t_method g_heap_area_source_methods[];
void construct_heap_area_source();
void destroy_heap_area_source();

void heap_rules()
{
	construct_heap_area_source();
	assert(cleanup == destroy_heap_area_source);
	short_batch();
	shared_pages();
	permanent_pages();
	exercise(0, false);
	exercise(8, true);
	cleanup();
	assert(g_heap_area_source.methods == g_heap_area_source_methods);
}
