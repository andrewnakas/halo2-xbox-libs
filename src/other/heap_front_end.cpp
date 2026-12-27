// Heap library: the front end: the calls that others see, as virtual functions. Begin here, with the constructor at the end,
// which builds everything. Each call checks that the heap is alive. If an exception comes from inside, because somebody has
// written over the heap's memory or because a failure was reported, the heap is dead from then on: all calls fail, and its
// memory is lost.
// @flags /O2 /GX
#include "other_lib.h"
#include "layout_checks.h"

extern "C" int __cdecl atexit(void (__cdecl *function)());
// @symbol _atexit 0x320fb4

#define k_alive 0xdeadbeef             // the state of a heap that works
#define k_dead 0
#define GUARDED __try {
#define END_GUARDED } __except (1) { state = k_dead; report_exception("(unknown exception type)"); }

// what the constructor is told about each cache, in bytes, stack_size in allocations. A list of these ends with a 0
struct s_cache_description { long allocation_size; long stack_size; long chunk_size; long page_size; };
CHECK_SIZE(s_cache_description, 0x10);

// @symbol ??_7c_front_end@@6B@ 0x454980
// The compiler's functions that destroy an object, and free it if a bit of the argument says so. ~c_front_end calls them without
// that bit.
// @symbol ??_Gc_front_end@@UAEPAXI@Z 0x32ae00
// @symbol ??_Gc_heap@@QAEPAXI@Z 0x32a7b0
// @symbol ??_Gc_new_pages@@QAEPAXI@Z 0x32a7d0
// @symbol ??_Gc_find@@QAEPAXI@Z 0x32a7f0
// @symbol ??_Gc_cache@@QAEPAXI@Z 0x32a810
// @symbol ??_Gc_thread_safe@@QAEPAXI@Z 0x32a830
// report_exception is a function of the game that does nothing
// @symbol ?report_exception@c_front_end@@UAEXPBD@Z 0x72c70
struct c_front_end                      // 0x34 bytes
{
	c_cache **table;                // 0x4: pointers to the caches, as c_heap wants them
	c_cache *caches;                // 0x8: by size
	c_heap *heap;                   // 0xc
	c_new_pages *new_pages;         // 0x10
	c_find *own_find;               // 0x14
	c_find *shared_find;            // 0x18: 0 without use_shared_find
	c_area_source *source;          // 0x1c
	c_thread_safe *thread_safe;     // 0x20
	bool use_shared_find;           // 0x24
	dword state;                    // 0x28: k_alive or k_dead
	long cache_count;               // 0x2c
	long size;                      // 0x30: bytes of the area in which all these parts stand

	c_front_end(const s_cache_description *small_sizes, const s_cache_description *large_sizes, long recent_size, long recent_threshold,
		long hash_size, long free_bytes_kept, const long *vector_sizes, c_area_source *source, bool reuse_deleted, bool with_shared_find,
		long small_stride, long large_stride, bool lock_needed);

	virtual bool delete_allocation(void *address, long size);
	virtual bool get_allocation_size(void *address, long *size);
	virtual bool contains(void *address);
	virtual bool multiple_delete(long count, void **addresses, long size);
	virtual bool multiple_new(long *actual, void **addresses, long requested, long size, long *actual_size, bool zero);
	virtual void *new_allocation(long size, long *actual_size, bool zero);
	virtual void *resize(void *address, long new_size, long minimum_change, long *actual_size, bool keep_old, bool zero);
	virtual bool is_allocated(void *address, long *size);
	virtual void delete_all(bool keep_memory);
	virtual void lock_all();
	virtual bool trim(long free_bytes_kept);
	virtual void unlock_all();
	virtual bool next_allocation(bool *active, void **address, long *size);
	virtual ~c_front_end();
	virtual void report_exception(const char *message);
	virtual void *new_permanent(long size);
};
CHECK_SIZE(c_front_end, 0x34);

// Frees an allocation. `size` may be 0 if the caller does not know it; with it the page is found faster. False if the heap does
// not have the address, or is dead.
// @retail 0x329e40
bool c_front_end::delete_allocation(void *address, long size)
{
	GUARDED
		if (state == k_alive)
			return heap->delete_allocation(address, size) ? true : false;
	END_GUARDED
	return false;
}

// Frees everything at once. With keep_memory the heap keeps its pages for later, as far as its limit allows.
// @retail 0x329ef0
void c_front_end::delete_all(bool keep_memory)
{
	GUARDED
		if (state == k_alive)
			heap->delete_all(keep_memory);
	END_GUARDED
}

// Gives the size in bytes of the allocation at an address. False if the address is in no page of the heap. Whether it is
// allocated is not tested.
// @retail 0x329f70
bool c_front_end::get_allocation_size(void *address, long *size)
{
	GUARDED
		if (state == k_alive)
			return heap->find_allocation(address, 0, size) ? true : false;
	END_GUARDED
	return false;
}

// True if the address lies in the heap's memory, allocated or not.
// @retail 0x32a020
bool c_front_end::contains(void *address)
{
	GUARDED
		if (state == k_alive)
			return heap->contains(address) ? true : false;
	END_GUARDED
	return false;
}

// Claims all locks of the heap for this thread, until unlock_all. Does nothing if the heap was made without locks.
// @retail 0x32a0c0
void c_front_end::lock_all()
{
	GUARDED
		if (state == k_alive)
			heap->lock_all();
	END_GUARDED
}

// Frees `count` allocations, all of the same size, or `size` is 0. False if one of them failed, the others are freed all the
// same.
// @retail 0x32a140
bool c_front_end::multiple_delete(long count, void **addresses, long size)
{
	GUARDED
		if (count > 0 && addresses != 0 && state == k_alive)
			return heap->multiple_delete(count, addresses, size) ? true : false;
	END_GUARDED
	return false;
}

// Makes up to `requested` allocations of `size` bytes. `actual` gets how many there are, actual_size how long each one is.
// False if there are fewer; those that were made belong to the caller. A size of 0 counts as 1.
// @retail 0x32a1f0
bool c_front_end::multiple_new(long *actual, void **addresses, long requested, long size, long *actual_size, bool zero)
{
	GUARDED
		if (addresses != 0 && state == k_alive && requested > 0 && size >= 0)
			return heap->multiple_new(actual, addresses, requested, size > 0 ? size : 1, actual_size, zero) ? true : false;
	END_GUARDED
	return false;
}

// Allocates `size` bytes, 0 counts as 1; actual_size, if it is given, gets how many there really are. With `zero` all of them
// are 0. Returns 0 if there is no memory, or the heap is dead.
// @retail 0x32a2c0
void *c_front_end::new_allocation(long size, long *actual_size, bool zero)
{
	GUARDED
		if (state == k_alive && size >= 0)
			return heap->new_allocation(size > 0 ? size : 1, actual_size, zero);
	END_GUARDED
	return 0;
}

// Changes the size of an allocation; without an address it makes a new one. See c_heap::resize. Returns 0 on failure; then the
// old allocation stays.
// @retail 0x32a370
void *c_front_end::resize(void *address, long new_size, long minimum_change, long *actual_size, bool keep_old, bool zero)
{
	GUARDED
		if (address != 0)
		{
			if (state == k_alive && new_size >= 0)
				return heap->resize(address, new_size > 0 ? new_size : 1, minimum_change, actual_size, keep_old, zero);
		}
		else
			return new_allocation(new_size, actual_size, zero);
	END_GUARDED
	return 0;
}

// Gets memory that stays until the heap goes. Returns 0 if `size` is not shorter than a page, or there is no memory.
// @retail 0x32a460
void *c_front_end::new_permanent(long size)
{
	GUARDED
		if (state == k_alive && size > 0)
			return heap->new_permanent(size);
	END_GUARDED
	return 0;
}

// Gives memory back that nobody uses, all but free_bytes_kept bytes. False if something in a stack of a cache could not go back
// to its page.
// @retail 0x32a510
bool c_front_end::trim(long free_bytes_kept)
{
	GUARDED
		if (state == k_alive)
			return heap->trim(free_bytes_kept) ? true : false;
	END_GUARDED
	return false;
}

// Ends what lock_all began.
// @retail 0x32a5b0
void c_front_end::unlock_all()
{
	GUARDED
		if (state == k_alive)
			heap->unlock_all(false);
	END_GUARDED
}

// True if an allocation that nobody has freed begins at the address; `size`, if it is given, gets its length. True for the
// address 0 too, without a size.
// @retail 0x32a630
bool c_front_end::is_allocated(void *address, long *size)
{
	GUARDED
		if (state == k_alive)
			return address == 0 || heap->is_allocated(address, size);
	END_GUARDED
	return false;
}

// Steps through the heap: begin with *address = 0. Each call gives the next allocation, its size, and in `active` whether it is
// allocated. False at the end; false too if *address is not the start of an allocation.
// @retail 0x32a6f0
bool c_front_end::next_allocation(bool *active, void **address, long *size)
{
	GUARDED
		bool found;
		if (state == k_alive && heap->next_allocation(&found, address, size))
		{
			*active = found ? 1 : 0;
			return true;
		}
	END_GUARDED
	return false;
}

// ---- making and destroying a heap

static byte g_heap_shared_find[sizeof(c_find)];        // made by the first heap that wants to share, destroyed with the last one
static long g_heap_shared_find_users;
extern c_spinlock g_heap_table_lock;

// The number of entries, each `size` bytes, in a list that ends with a 0.
inline long count_entries(const byte *list, long size)
{
	long offset = 0;
	for (; *(const long *)&list[offset] != 0; offset += size)
		;
	return offset / size;
}

// Makes a heap: two lists of caches (at least 1 and 3; the last two large ones are the top cache and the external cache), the
// lengths of the page tables, how much empty memory is kept, the lengths of bit vectors, where areas come from, whether deleted
// allocations are handed out again at once, whether the pages are also entered in the table that heaps share, the steps of
// sizes, and whether locks are needed. All parts stand in one area. What does not fit, and a lack of memory, is reported; here
// nothing catches that exception.
// @symbol ??0c_front_end@@QAE@PBUs_cache_description@@0JJJJPBJPAUc_area_source@@_N3JJ3@Z 0x32a850
// the bit that says that g_heap_table_guard was made
// @symbol ?$S1@?BD@???0c_front_end@@QAE@PBUs_cache_description@@0JJJJPBJPAUc_area_source@@_N3JJ3@Z@4IA 0x480fb4
c_front_end::c_front_end(const s_cache_description *small_sizes, const s_cache_description *large_sizes, long recent_size, long recent_threshold,
	long hash_size, long free_bytes_kept, const long *vector_sizes, c_area_source *area_source, bool reuse_deleted, bool with_shared_find,
	long small_stride, long large_stride, bool lock_needed)
{
	long mask = area_source->get_page_size() - 1;
	long small_count = count_entries((const byte *)small_sizes, sizeof(s_cache_description));
	long large_count = count_entries((const byte *)large_sizes, sizeof(s_cache_description));
	long group_count = count_entries((const byte *)vector_sizes, sizeof(long));
	long i;

	table = 0;
	caches = 0;
	heap = 0;
	new_pages = 0;
	own_find = 0;
	shared_find = 0;
	source = area_source;
	use_shared_find = with_shared_find;
	cache_count = small_count + large_count;
	size = cache_count * (sizeof(c_cache) + sizeof(c_cache *)) + sizeof(c_thread_safe) + sizeof(c_find) + sizeof(c_new_pages) + sizeof(c_heap);
	state = k_alive;

	if (c_sizes::is_power_of_two(mask + 1) && small_count >= 1 && large_count >= 3 && small_stride > 0
		&& c_sizes::is_power_of_two(small_stride) && large_stride >= small_stride && c_sizes::is_power_of_two(large_stride))
	{
		byte *memory = (byte *)source->new_area(mask, size, false);
		if (memory != 0)
		{
			thread_safe = (c_thread_safe *)memory;
			memory += sizeof(c_thread_safe);
			new (thread_safe) c_thread_safe(lock_needed);

			caches = (c_cache *)memory;
			memory += cache_count * sizeof(c_cache);
			for (i = 0; i < small_count; i++)
			{
				const s_cache_description *entry = &small_sizes[i];
				new (&caches[i]) c_cache(entry->allocation_size, entry->stack_size, entry->chunk_size, entry->page_size, reuse_deleted, thread_safe);
			}
			for (i = 0; i < large_count; i++)
			{
				const s_cache_description *entry = &large_sizes[i];
				new (&caches[i + small_count]) c_cache(entry->allocation_size, entry->stack_size, entry->chunk_size, entry->page_size, reuse_deleted, thread_safe);
			}

			table = (c_cache **)memory;
			memory += cache_count * sizeof(c_cache *);
			for (i = 0; i < cache_count; i++)
				table[i] = &caches[i];

			own_find = (c_find *)memory;
			memory += sizeof(c_find);
			new (own_find) c_find(hash_size, recent_size, recent_threshold, false, true, source, thread_safe);

			if (use_shared_find)
			{
				g_heap_table_lock.claim();
				if (g_heap_shared_find_users++ == 0)
				{
					static c_thread_safe g_heap_table_guard(true);
					shared_find = (c_find *)g_heap_shared_find;
					new (shared_find) c_find(hash_size, recent_size, 0, true, true, source, &g_heap_table_guard);
				}
				else
					shared_find = (c_find *)g_heap_shared_find;
				g_heap_table_lock.release();
			}

			new_pages = (c_new_pages *)memory;
			memory += sizeof(c_new_pages);
			new (new_pages) c_new_pages(vector_sizes, source, group_count, thread_safe);

			heap = (c_heap *)memory;
			new (heap) c_heap(table, &table[small_count], free_bytes_kept, new_pages, own_find, shared_find, source,
				small_count, large_count, small_stride, large_stride, thread_safe);
		}
		else
			report_failure("Heap constructor failed in ROCKALL_FRONT_END", true);
	}
	else
		report_failure("Cache size in constructor for ROCKALL_FRONT_END", true);
}

// Gives all memory back. A dead heap keeps its own; an exception is caught and ends the work where it stands.
// @symbol ??1c_front_end@@UAE@XZ 0x32ac90
c_front_end::~c_front_end()
{
	__try
	{
		if (state == k_alive && cache_count > 0 && size > 0)
		{
			heap->~c_heap();
			new_pages->~c_new_pages();
			if (use_shared_find)
			{
				g_heap_table_lock.claim();
				if (--g_heap_shared_find_users == 0)
					shared_find->~c_find();
				g_heap_table_lock.release();
			}
			own_find->~c_find();
			for (long i = 0; i < cache_count; i++)
				caches[i].~c_cache();
			thread_safe->~c_thread_safe();
			source->delete_area(caches, size, false);         // the area begins at thread_safe; the kernel looks at the page only
			size = 0;
			cache_count = 0;
			state = k_dead;
			use_shared_find = false;
			thread_safe = 0;
			source = 0;
			shared_find = 0;
			own_find = 0;
			new_pages = 0;
			heap = 0;
			caches = 0;
			table = 0;
		}
	}
	__except (1)
	{
		state = k_dead;
	}
}
