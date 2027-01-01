// Heap library: the front end, which has the calls that a program sees, as virtual functions. Begin with the constructor near the
// end, which builds everything. Each call works only as long as the heap is alive, and catches every exception that comes from
// inside: because somebody has written over the heap's memory, or because a failure was reported. After one the heap is dead: all
// calls fail, and its memory is lost. The constructor catches nothing.
// @flags /O2 /GX
#include "other_lib.h"
#include "layout_checks.h"

extern "C" int __cdecl atexit(void (__cdecl *function)());     // the compiler calls it for the two objects below
// @symbol _atexit 0x320fb4

#define k_alive 0xdeadbeef             // the state of a heap that works
#define k_dead 0
// Each call is between these two: any exception from inside is caught, makes the heap dead, and the call fails.
#define GUARDED __try {
#define END_GUARDED } __except (EXCEPTION_EXECUTE_HANDLER) { state = k_dead; report_exception("(unknown exception type)"); }

// What the constructor is told about a cache: lengths in bytes, and stack_size in allocations. In a list of these the last one
// has an allocation_size of 0.
struct s_cache_description { long allocation_size; long stack_size; long chunk_size; long page_size; };
CHECK_SIZE(s_cache_description, 0x10);

// @symbol ??_7c_front_end@@6B@ 0x454980
// The compiler's functions that destroy an object, and free it if a bit of the argument says so. The first calls
// ~c_front_end, which calls the other five without that bit.
// @symbol ??_Gc_front_end@@UAEPAXI@Z 0x32ae00
// @symbol ??_Gc_heap@@QAEPAXI@Z 0x32a7b0
// @symbol ??_Gc_new_pages@@QAEPAXI@Z 0x32a7d0
// @symbol ??_Gc_find@@QAEPAXI@Z 0x32a7f0
// @symbol ??_Gc_cache@@QAEPAXI@Z 0x32a810
// @symbol ??_Gc_thread_safe@@QAEPAXI@Z 0x32a830
// @symbol ?report_exception@c_front_end@@UAEXPBD@Z 0x72c70

// A heap as a program sees it.
struct c_front_end                      // 0x34 bytes, the table of virtual functions first
{
	c_cache **cache_pointers;       // 0x4: a pointer to each of `caches`, as c_heap wants them
	c_cache *caches;                // 0x8: sorted by the length of their allocations
	c_heap *heap;                   // 0xc
	c_new_pages *new_pages;         // 0x10
	c_find *own_find;               // 0x14: the page table of this heap
	c_find *shared_find;            // 0x18: the one that heaps share; 0 without use_shared_find
	c_area_source *source;          // 0x1c
	c_thread_safe *thread_safe;     // 0x20
	bool use_shared_find;           // 0x24
	dword state;                    // 0x28: k_alive or k_dead
	long cache_count;               // 0x2c
	long size;                      // 0x30: bytes of the area in which all these parts are

	c_front_end(const s_cache_description *small_sizes, const s_cache_description *large_sizes, long recent_size, long recent_threshold,
		long hash_size, long free_bytes_kept, const long *vector_words, c_area_source *source, bool reuse_deleted, bool with_shared_find,
		long small_stride, long large_stride, bool locks_needed);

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
	virtual bool next_allocation(bool *allocated, void **address, long *size);
	virtual ~c_front_end();
	virtual void report_exception(const char *message);     // called when a call has caught an exception
	virtual void *new_permanent(long size);
};
CHECK_SIZE(c_front_end, 0x34);

// Does nothing; a class derived from this one can do something with the message. In the executable one function stands for this one and
// for many others that do nothing, and it is in the game's code.
void c_front_end::report_exception(const char *)
{
}

// Frees an allocation. `size`, its length, may be 0 if the caller does not know it; with it the page can be found faster. False
// if the allocation could not be freed, or the heap is dead.
// @retail 0x329e40
bool c_front_end::delete_allocation(void *address, long size)
{
	GUARDED
		if (state == k_alive)
			return heap->delete_allocation(address, size) ? true : false;
	END_GUARDED
	return false;
}

// Frees all allocations at once, but not the memory of new_permanent. With keep_memory the heap keeps pages for later, see
// c_heap::delete_all.
// @retail 0x329ef0
void c_front_end::delete_all(bool keep_memory)
{
	GUARDED
		if (state == k_alive)
			heap->delete_all(keep_memory);
	END_GUARDED
}

// Gives the length in bytes of the allocation at an address. False if the address is in no page of this heap, or of one that
// shares a table with it. Whether the allocation is free is not tested.
// @retail 0x329f70
bool c_front_end::get_allocation_size(void *address, long *size)
{
	GUARDED
		if (state == k_alive)
			return heap->find_allocation(address, 0, size) ? true : false;
	END_GUARDED
	return false;
}

// Returns true if the address lies in a page of this heap, or of one that shares a table with it, allocated or free. With
// external allocations that is not exact, see c_find::contains.
// @retail 0x32a020
bool c_front_end::contains(void *address)
{
	GUARDED
		if (state == k_alive)
			return heap->contains(address) ? true : false;
	END_GUARDED
	return false;
}

// Claims all locks of the heap for this thread, but not that of the page table that heaps share, until unlock_all has been
// called as often. Does nothing if the heap was made without locks.
// @retail 0x32a0c0
void c_front_end::lock_all()
{
	GUARDED
		if (state == k_alive)
			heap->lock_all();
	END_GUARDED
}

// Frees `count` allocations. `size` is the length that they all have, or 0. False if one could not be freed; the others are
// freed anyway, unless there is an exception, see c_heap::multiple_delete.
// @retail 0x32a140
bool c_front_end::multiple_delete(long count, void **addresses, long size)
{
	GUARDED
		if (count > 0 && addresses != 0 && state == k_alive)
			return heap->multiple_delete(count, addresses, size) ? true : false;
	END_GUARDED
	return false;
}

// Makes `requested` allocations of at least `size` bytes; 0 counts as 1. *actual gets how many there are, *actual_size the
// length of each; both may be 0. False if there are fewer than requested; those that were made belong to the caller. With
// `zero` they are filled with 0, but not external allocations, which are longer than c_heap::maximum_size.
// @retail 0x32a1f0
bool c_front_end::multiple_new(long *actual, void **addresses, long requested, long size, long *actual_size, bool zero)
{
	GUARDED
		if (addresses != 0 && state == k_alive && requested > 0 && size >= 0)
			return heap->multiple_new(actual, addresses, requested, size > 0 ? size : 1, actual_size, zero) ? true : false;
	END_GUARDED
	return false;
}

// Makes an allocation of at least `size` bytes, 0 counts as 1, and returns its address, or 0 if there is no memory or the heap
// is dead. *actual_size, if it is given, gets the length. With `zero` it is filled with 0.
// @retail 0x32a2c0
void *c_front_end::new_allocation(long size, long *actual_size, bool zero)
{
	GUARDED
		if (state == k_alive && size >= 0)
			return heap->new_allocation(size > 0 ? size : 1, actual_size, zero);
	END_GUARDED
	return 0;
}

// Gives an allocation another length, 0 counts as 1, by moving it to a new one; if `address` is 0 it only makes a new one. Returns the
// address, or 0 on failure; then the old allocation stays. minimum_change says when it moves. Above 0: if it grows or shrinks by at least so
// many bytes. Below 0: always to grow, and to shrink by at least so many bytes. 0: never. What counts is the length that a new allocation
// would really have. If it does not move and is too short as it is, the call fails. *actual_size, keep_old and `zero` are those of
// c_heap::resize, which says more.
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

// Gets `size` bytes of memory that stay until the heap goes. A dead heap or a nonpositive size returns 0 before any lock is taken.
// For a request of a page or more, or if there is no memory, c_new_pages::new_permanent returns 0 without releasing its lock
// if it took one.
// @retail 0x32a460
void *c_front_end::new_permanent(long size)
{
	GUARDED
		if (state == k_alive && size > 0)
			return heap->new_permanent(size);
	END_GUARDED
	return 0;
}

// Gives back memory that is not in use: empties the stacks of all caches, and gives back the empty pages of the top cache, all
// but free_bytes_kept bytes of them, rounded down to whole pages. False if something in a stack could not go back to its page.
// @retail 0x32a510
bool c_front_end::trim(long free_bytes_kept)
{
	GUARDED
		if (state == k_alive)
			return heap->trim(free_bytes_kept) ? true : false;
	END_GUARDED
	return false;
}

// Takes back one call of lock_all; the last one gives the locks back.
// @retail 0x32a5b0
void c_front_end::unlock_all()
{
	GUARDED
		if (state == k_alive)
			heap->unlock_all(false);
	END_GUARDED
}

// Returns true if an allocation begins at the address and is not free. *size, if it is given, gets its length. The first byte of a gap
// between two chunks counts as such a beginning, see c_bucket::chunk_index_by_shift. The address 0 counts as allocated, too, but has no
// length: *size stays as it is.
// @retail 0x32a630
bool c_front_end::is_allocated(void *address, long *size)
{
	GUARDED
		if (state == k_alive)
			return address == 0 || heap->is_allocated(address, size);
	END_GUARDED
	return false;
}

// Steps through the heap: begin with *address = 0. Each call gives the next allocation, its length, and in *allocated whether
// it is allocated or free. False at the end, or if no allocation begins at *address.
// @retail 0x32a6f0
bool c_front_end::next_allocation(bool *allocated, void **address, long *size)
{
	GUARDED
		bool is_allocated;
		if (state == k_alive && heap->next_allocation(&is_allocated, address, size))
		{
			*allocated = is_allocated ? 1 : 0;
			return true;
		}
	END_GUARDED
	return false;
}

// ---- making and destroying a heap

static byte g_heap_shared_find[sizeof(c_find)];        // the shared page table: made by the first heap that wants it, destroyed with the last
static long g_heap_shared_find_users;                  // heaps that use it now
// Guards both, for making and destroying the table and for the count; what is in the table is protected by two locks of its own, and
// g_heap_table_guard, further down, says whether they must be claimed. Threads that wait do so on a semaphore that counts up to
// k_maximum_threads. The compiler makes the functions that construct the lock at the start and destroy it at exit.
// @symbol _$E1 0x379610
// @symbol _$E2 0x379c20
c_spinlock g_heap_table_lock(k_usual_spins, k_maximum_threads);

// Returns the number of entries in a list, without the last one, which begins with a 0. `size` is that of an entry, in bytes.
inline long count_entries(const byte *list, long size)
{
	long offset = 0;
	for (; *(const long *)&list[offset] != 0; offset += size)
		;
	return offset / size;
}

// Constructs a cache for each of `count` descriptions, in `caches` from number `first` on.
#define CONSTRUCT_CACHES(first, count, descriptions) \
	for (i = 0; i < count; i++) \
	{ \
		const s_cache_description *entry = &descriptions[i]; \
		new (&caches[first]) c_cache(entry->allocation_size, entry->stack_size, entry->chunk_size, entry->page_size, \
			reuse_deleted, thread_safe); \
	}

// Makes a heap. What cannot work and a lack of memory are reported, and nothing here catches that exception.
//
//   small_sizes, large_sizes     the caches, sorted by the length of their allocations: at least 1 and 3. The last but one is
//                                the top cache, the last one the external cache.
//   small_stride, large_stride   the lengths in each of the two lists are multiples of its stride, in bytes: a power of two, the
//                                second not below the first. The tables that say which cache serves a length have an entry for
//                                each stride.
//   vector_words                 the lengths, in words, of the bit vectors for which there are headers: rising, and a 0 at the end
//   hash_size, recent_size       lists in the page table, and entries of the table of recent addresses: powers of two, at least
//                                k_shortest_hash and k_shortest_recent (heap_find.cpp)
//   recent_threshold             calls of find_recent before recent lookups begin. The shared table starts at once.
//   free_bytes_kept              how many bytes the top cache keeps in empty pages
//   area_source                  where the memory comes from
//   reuse_deleted                deleted allocations can be handed out again without going back to their page
//   with_shared_find             the pages also go into the table that heaps share
//   locks_needed                 more than one thread uses the heap
// @symbol ??0c_front_end@@QAE@PBUs_cache_description@@0JJJJPBJPAUc_area_source@@_N3JJ3@Z 0x32a850
// g_heap_table_guard below is made by the first heap that comes there: this bit says that it was.
// @symbol ?$S1@?BD@???0c_front_end@@QAE@PBUs_cache_description@@0JJJJPBJPAUc_area_source@@_N3JJ3@Z@4IA 0x480fb4
c_front_end::c_front_end(const s_cache_description *small_sizes, const s_cache_description *large_sizes, long recent_size, long recent_threshold,
	long hash_size, long free_bytes_kept, const long *vector_words, c_area_source *area_source, bool reuse_deleted, bool with_shared_find,
	long small_stride, long large_stride, bool locks_needed)
{
	long mask = area_source->get_page_size() - 1;
	long small_count = count_entries((const byte *)small_sizes, sizeof(s_cache_description));
	long large_count = count_entries((const byte *)large_sizes, sizeof(s_cache_description));
	long group_count = count_entries((const byte *)vector_words, sizeof(long));
	long i;

	cache_pointers = 0;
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
		// one area for all parts, one after the other; the tables of the parts have areas of their own
		byte *memory = (byte *)source->new_area(mask, size, false);
		if (memory != 0)
		{
			thread_safe = (c_thread_safe *)memory;
			memory += sizeof(c_thread_safe);
			new (thread_safe) c_thread_safe(locks_needed);

			// the caches, first the small ones, then the large ones, and the pointers to them
			caches = (c_cache *)memory;
			memory += cache_count * sizeof(c_cache);
			CONSTRUCT_CACHES(i, small_count, small_sizes)
			CONSTRUCT_CACHES(i + small_count, large_count, large_sizes)

			cache_pointers = (c_cache **)memory;
			memory += cache_count * sizeof(c_cache *);
			for (i = 0; i < cache_count; i++)
				cache_pointers[i] = &caches[i];

			// the page tables: its own, and the one that heaps share, which is in g_heap_shared_find
			own_find = (c_find *)memory;
			memory += sizeof(c_find);
			new (own_find) c_find(hash_size, recent_size, recent_threshold, false, true, source, thread_safe);

			// Only the first heap to use the shared table constructs it.
			if (use_shared_find)
			{
				g_heap_table_lock.claim();
				if (g_heap_shared_find_users++ == 0)
				{
					// @symbol _$E5 0x379c30
					static c_thread_safe g_heap_table_guard(true);          // nothing engages it, so the locks of the table are always claimed
					shared_find = (c_find *)g_heap_shared_find;
					new (shared_find) c_find(hash_size, recent_size, 0, true, true, source, &g_heap_table_guard);
				}
				else
					shared_find = (c_find *)g_heap_shared_find;
				g_heap_table_lock.release();
			}

			// the pages, and the heap itself, which connects all parts
			new_pages = (c_new_pages *)memory;
			memory += sizeof(c_new_pages);
			new (new_pages) c_new_pages(vector_words, source, group_count, thread_safe);

			heap = (c_heap *)memory;
			new (heap) c_heap(cache_pointers, &cache_pointers[small_count], free_bytes_kept, new_pages, own_find, shared_find, source,
				small_count, large_count, small_stride, large_stride, thread_safe);
		}
		else
			report_failure("Heap constructor failed in ROCKALL_FRONT_END", true);
	}
	else
		report_failure("Cache size in constructor for ROCKALL_FRONT_END", true);
}

// Gives all memory back. A dead heap keeps its own. An exception is caught and ends the work where it is.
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
			// The area begins at thread_safe, 0x24 bytes before this address, see c_area_source::delete_area.
			source->delete_area(caches, size, false);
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
			cache_pointers = 0;
		}
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		state = k_dead;
	}
}
