// Heap library: the front end: the calls that others see. Each one checks that the heap is alive and turns an exception
// inside the heap (its pages were overwritten) into a dead heap and a report.
// @flags /O2 /GX
#include "other_lib.h"
#include "layout_checks.h"

extern "C" int __cdecl atexit(void (__cdecl *function)());
// @symbol _atexit 0x320fb4

#define k_alive 0xdeadbeef
#define GUARDED __try {
#define END_GUARDED } __except (1) { state = 0; report_exception_72c70("(unknown exception type)"); }

struct s_cache_size { long allocation_size; long cache_size; long chunk_size; long page_size; };
CHECK_SIZE(s_cache_size, 0x10);

// @symbol ??0c_front_end@@QAE@PBUs_cache_size@@0JJJJPBJPAUc_area_source@@_N3JJ3@Z 0x32a850
// the bit that says that the shared lock was made
// @symbol ?$S1@?BD@???0c_front_end@@QAE@PBUs_cache_size@@0JJJJPBJPAUc_area_source@@_N3JJ3@Z@4IA 0x480fb4
// @symbol ??1c_front_end@@UAE@XZ 0x32ac90
// @symbol ??_Gc_front_end@@UAEPAXI@Z 0x32ae00
// @symbol ??_7c_front_end@@6B@ 0x454980
struct c_front_end                      // 0x34 bytes
{
	c_cache **table;                // 0x4
	c_cache *caches;                // 0x8
	c_heap *heap;                   // 0xc
	c_new_pages *new_pages;         // 0x10
	c_find *private_find;           // 0x14
	c_find *public_find;            // 0x18
	c_area_source *source;          // 0x1c
	c_thread_safe *thread_safe;     // 0x20
	bool single_image;              // 0x24
	dword state;                    // 0x28
	long cache_count;               // 0x2c
	long size;                      // 0x30: of everything in the first area

	c_front_end(const s_cache_size *small_sizes, const s_cache_size *large_sizes, long lookaside_size, long lookaside_threshold,
		long hash_size, long maximum_free_space, const long *page_sizes, c_area_source *source, bool recycle, bool single_image,
		long small_stride, long large_stride, bool lock_needed);

	virtual bool delete_allocation_329e40(void *address, long size);
	virtual bool find_details_329f70(void *address, long *size);
	virtual bool known_32a020(void *address);
	virtual bool multiple_delete_32a140(long count, void **addresses, long size);
	virtual bool multiple_new_32a1f0(long *actual, void **addresses, long requested, long size, long *space, bool zero);
	virtual void *new_allocation_32a2c0(long size, long *space, bool zero);
	virtual void *resize_32a370(void *address, long new_size, long move, long *space, bool keep, bool zero);
	virtual bool verify_32a630(void *address, long *size);
	virtual void delete_all_329ef0(bool recycle);
	virtual void lock_all_32a0c0();
	virtual bool truncate_32a510(long maximum_free_space);
	virtual void unlock_all_32a5b0();
	virtual bool walk_32a6f0(bool *active, void **address, long *size);
	virtual ~c_front_end();
	virtual void report_exception_72c70(const char *message);
	virtual void *new_special_32a460(long size);
};
CHECK_SIZE(c_front_end, 0x34);

bool c_front_end::delete_allocation_329e40(void *address, long size)
{
	GUARDED
		if (state == k_alive)
			return heap->delete_allocation_32ca20(address, size) ? true : false;
	END_GUARDED
	return false;
}

void c_front_end::delete_all_329ef0(bool recycle)
{
	GUARDED
		if (state == k_alive)
			heap->delete_all_32cab0(recycle);
	END_GUARDED
}

bool c_front_end::find_details_329f70(void *address, long *size)
{
	GUARDED
		if (state == k_alive)
			return heap->find_details_32be10(address, 0, size) ? true : false;
	END_GUARDED
	return false;
}

bool c_front_end::known_32a020(void *address)
{
	GUARDED
		if (state == k_alive)
			return heap->known_32beb0(address) ? true : false;
	END_GUARDED
	return false;
}

void c_front_end::lock_all_32a0c0()
{
	GUARDED
		if (state == k_alive)
			heap->lock_all_32bf00();
	END_GUARDED
}

bool c_front_end::multiple_delete_32a140(long count, void **addresses, long size)
{
	GUARDED
		if (count > 0 && addresses != 0 && state == k_alive)
			return heap->multiple_delete_32c020(count, addresses, size) ? true : false;
	END_GUARDED
	return false;
}

bool c_front_end::multiple_new_32a1f0(long *actual, void **addresses, long requested, long size, long *space, bool zero)
{
	GUARDED
		if (addresses != 0 && state == k_alive && requested > 0 && size >= 0)
			return heap->multiple_new_32cb20(actual, addresses, requested, size > 0 ? size : 1, space, zero) ? true : false;
	END_GUARDED
	return false;
}

void *c_front_end::new_allocation_32a2c0(long size, long *space, bool zero)
{
	GUARDED
		if (state == k_alive && size >= 0)
			return heap->new_allocation_32c110(size > 0 ? size : 1, space, zero);
	END_GUARDED
	return 0;
}

void *c_front_end::resize_32a370(void *address, long new_size, long move, long *space, bool keep, bool zero)
{
	GUARDED
		if (address != 0)
		{
			if (state == k_alive && new_size >= 0)
				return heap->resize_32cc40(address, new_size > 0 ? new_size : 1, move, space, keep, zero);
		}
		else
			return new_allocation_32a2c0(new_size, space, zero);
	END_GUARDED
	return 0;
}

void *c_front_end::new_special_32a460(long size)
{
	GUARDED
		if (state == k_alive && size > 0)
			return heap->new_special(size);
	END_GUARDED
	return 0;
}

bool c_front_end::truncate_32a510(long maximum_free_space)
{
	GUARDED
		if (state == k_alive)
			return heap->truncate_32c180(maximum_free_space) ? true : false;
	END_GUARDED
	return false;
}

void c_front_end::unlock_all_32a5b0()
{
	GUARDED
		if (state == k_alive)
			heap->unlock_all_32c1e0(false);
	END_GUARDED
}

bool c_front_end::verify_32a630(void *address, long *size)
{
	GUARDED
		if (state == k_alive)
			return address == 0 || heap->verify_32c300(address, size);
	END_GUARDED
	return false;
}

bool c_front_end::walk_32a6f0(bool *active, void **address, long *size)
{
	GUARDED
		bool found;
		if (state == k_alive && heap->walk_32c380(&found, address, size))
		{
			*active = found ? 1 : 0;
			return true;
		}
	END_GUARDED
	return false;
}

// ---- everything of the heaps that belong to nobody else

static byte g_480ef8[sizeof(c_find)];        // the table that all heaps share
static long g_480f78;                        // heaps that use it
extern c_spinlock g_heap_table_lock;

// the entries of a list that ends with a zero
inline long count_entries(const byte *list, long size)
{
	long offset = 0;
	for (; *(const long *)&list[offset] != 0; offset += size)
		;
	return offset / size;
}

c_front_end::c_front_end(const s_cache_size *small_sizes, const s_cache_size *large_sizes, long lookaside_size, long lookaside_threshold,
	long hash_size, long maximum_free_space, const long *page_sizes, c_area_source *area_source, bool recycle, bool single,
	long small_stride, long large_stride, bool lock_needed)
{
	long mask = area_source->get_page_size_329d60() - 1;
	long small_count = count_entries((const byte *)small_sizes, sizeof(s_cache_size));
	long large_count = count_entries((const byte *)large_sizes, sizeof(s_cache_size));
	long page_size_count = count_entries((const byte *)page_sizes, sizeof(long));
	long i;

	table = 0;
	caches = 0;
	heap = 0;
	new_pages = 0;
	private_find = 0;
	public_find = 0;
	source = area_source;
	single_image = single;
	cache_count = small_count + large_count;
	size = cache_count * (sizeof(c_cache) + sizeof(c_cache *)) + sizeof(c_thread_safe) + sizeof(c_find) + sizeof(c_new_pages) + sizeof(c_heap);
	state = k_alive;

	if (c_sizes::is_power_of_two_32ee00(mask + 1) && small_count >= 1 && large_count >= 3 && small_stride > 0
		&& c_sizes::is_power_of_two_32ee00(small_stride) && large_stride >= small_stride && c_sizes::is_power_of_two_32ee00(large_stride))
	{
		byte *memory = (byte *)source->new_area_329d80(mask, size, false);
		if (memory != 0)
		{
			thread_safe = (c_thread_safe *)memory;
			memory += sizeof(c_thread_safe);
			new (thread_safe) c_thread_safe(lock_needed);

			caches = (c_cache *)memory;
			memory += cache_count * sizeof(c_cache);
			for (i = 0; i < small_count; i++)
			{
				const s_cache_size *entry = &small_sizes[i];
				new (&caches[i]) c_cache(entry->allocation_size, entry->cache_size, entry->chunk_size, entry->page_size, recycle, thread_safe);
			}
			for (i = 0; i < large_count; i++)
			{
				const s_cache_size *entry = &large_sizes[i];
				new (&caches[i + small_count]) c_cache(entry->allocation_size, entry->cache_size, entry->chunk_size, entry->page_size, recycle, thread_safe);
			}

			table = (c_cache **)memory;
			memory += cache_count * sizeof(c_cache *);
			for (i = 0; i < cache_count; i++)
				table[i] = &caches[i];

			private_find = (c_find *)memory;
			memory += sizeof(c_find);
			new (private_find) c_find(hash_size, lookaside_size, lookaside_threshold, false, true, source, thread_safe);

			if (single_image)
			{
				g_heap_table_lock.claim();
				if (g_480f78++ == 0)
				{
					static c_thread_safe g_heap_table_guard(true);
					public_find = (c_find *)g_480ef8;
					new (public_find) c_find(hash_size, lookaside_size, 0, true, true, source, &g_heap_table_guard);
				}
				else
					public_find = (c_find *)g_480ef8;
				g_heap_table_lock.release();
			}

			new_pages = (c_new_pages *)memory;
			memory += sizeof(c_new_pages);
			new (new_pages) c_new_pages(page_sizes, source, page_size_count, thread_safe);

			heap = (c_heap *)memory;
			new (heap) c_heap(table, &table[small_count], maximum_free_space, new_pages, private_find, public_find, source,
				small_count, large_count, small_stride, large_stride, thread_safe);
		}
		else
			report_failure_32ae60("Heap constructor failed in ROCKALL_FRONT_END", true);
	}
	else
		report_failure_32ae60("Cache size in constructor for ROCKALL_FRONT_END", true);
}

c_front_end::~c_front_end()
{
	__try
	{
		if (state == k_alive && cache_count > 0 && size > 0)
		{
			heap->~c_heap();
			new_pages->~c_new_pages();
			if (single_image)
			{
				g_heap_table_lock.claim();
				if (--g_480f78 == 0)
					public_find->~c_find();
				g_heap_table_lock.release();
			}
			private_find->~c_find();
			for (long i = 0; i < cache_count; i++)
				caches[i].~c_cache();
			thread_safe->~c_thread_safe();
			source->delete_area_329d30(caches, size, false);
			size = 0;
			cache_count = 0;
			state = 0;
			single_image = false;
			thread_safe = 0;
			source = 0;
			public_find = 0;
			private_find = 0;
			new_pages = 0;
			heap = 0;
			caches = 0;
			table = 0;
		}
	}
	__except (1)
	{
		state = 0;
	}
}
