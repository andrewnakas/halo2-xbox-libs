// Heap library: the heap itself. It chooses the cache for each size, and does everything that works on all caches together.
// Begin with new_allocation and delete_allocation. The callers are the functions in heap_front_end.cpp. Before the constructor
// has set `active`, and again when the heap goes, the calls fail or do nothing; only next_allocation and new_permanent do not
// look at it, nor does get_cache, which the constructor itself needs.
// @flags /O2 /GX
#include "other_lib.h"

// Finds the allocation at an address: in the pages of this heap, then in those of all heaps that share a table with it. *size
// gets its length and `allocation` everything else; both may be 0. False if the address is in no page; for external allocations
// see c_find::contains. Whether the allocation is free is not tested.
// @retail 0x32be10
bool c_heap::find_allocation(void *address, s_allocation *allocation, long *size)
{
	if (active)
	{
		long unused;
		if (size == 0)
			size = &unused;
		if (own_find->find_allocation(address, allocation, top_cache, size))
			return true;
		else if (shared_find != 0 && shared_find->find_allocation(address, allocation, top_cache, size))
			return true;
		else
			return false;
	}
	else
		return false;
}

// Returns the cache with the shortest allocations that hold `size` bytes. `size` must be above 0 and not above the page size of
// the top cache; only the constructor asks for more than maximum_size.
// @retail 0x32be80
c_cache *c_heap::get_cache(long size)
{
	if (size < large_size)
		return small_table[(size - 1) >> small_shift];
	else
		return large_table[(size - 1) >> large_shift];
}

// Returns true if the address lies in a page of this heap, or of one that shares a table with it, allocated or free. With external
// allocations that is not exact, see c_find::contains.
// @retail 0x32beb0
bool c_heap::contains(void *address)
{
	if (active)
	{
		if (own_find->contains(address, top_cache))
			return true;
		else if (shared_find != 0)
			return shared_find->contains(address, top_cache);
	}
	return false;
}

// Claims all locks of the heap for this thread, which from then on passes them without looking. If it has them already, that is
// only counted. The lock of the shared table is not among them. As in the original ~c_heap calls this in vain: it has set
// `active` to false before, so that a thread that still works in a heap with locks is not kept out while the heap goes.
// @retail 0x32bf00
void c_heap::lock_all()
{
	if (active && thread_safe->claim_global())
	{
		for (long i = 0; i < cache_count; i++)
			caches[i]->claim();
		own_find->claim_exclusive();
		new_pages->claim();
		thread_safe->engage_global();
	}
}

// Frees `count` allocations. True if all caches have taken theirs, see c_cache::delete_allocation. `size` is the length that they
// all have, or 0. If it is given and not above maximum_size, the search begins at the parent of the cache for that length, and is
// done again from the top if that fails. As in the original a single address that cannot be freed costs the whole heap if it has
// no shared table: this looks in the shared table all the same, through a null pointer, and the front end catches the exception
// and marks the heap as dead. delete_allocation tests for that, and it is the one that the game calls.
// @retail 0x32c020
bool c_heap::multiple_delete(long count, void **addresses, long size)
{
	if (active)
	{
		bool result = true;
		long i;
		if (size > 0 && size <= maximum_size)
		{
			c_cache *parent = get_cache(size)->parent;
			for (i = 0; i < count; i++)
			{
				void *address = addresses[i];
				if (!own_find->delete_allocation(address, parent)
					&& !own_find->delete_allocation(address, top_cache)
					&& !shared_find->delete_allocation(address, top_cache))
					result = false;
			}
		}
		else
		{
			for (i = 0; i < count; i++)
			{
				void *address = addresses[i];
				if (!own_find->delete_allocation(address, top_cache)
					&& !shared_find->delete_allocation(address, top_cache))
					result = false;
			}
		}
		return result;
	}
	return false;
}

// Makes an allocation of at least `size` bytes and returns its address, or 0 if there is no memory. Up to maximum_size it comes
// from the cache for that length; a longer one is an external allocation. *actual_size, if it is given, gets the length. With
// `zero` it is filled with 0.
// @retail 0x32c110
void *c_heap::new_allocation(long size, long *actual_size, bool zero)
{
	void *result = 0;
	if (active)
	{
		if (size > 0)
		{
			if (size <= maximum_size)
			{
				c_cache *cache = get_cache(size);
				result = cache->new_allocation();
				size = cache->allocation_size;
			}
			else
				result = external_cache->new_from_bucket(false, size);
		}
		else
			result = 0;
		if (result != 0)
		{
			if (actual_size != 0)
				*actual_size = size;
			if (zero)
				memset(result, 0, size);
		}
	}
	return result;
}

// Empties the stacks of all caches into their pages, and gives back the empty pages of the top cache, all but free_bytes_kept
// bytes of them, rounded down to whole pages. False if a stack held something that could not go back.
// @retail 0x32c180
bool c_heap::trim(long free_bytes_kept)
{
	bool result = true;
	if (active)
	{
		for (long i = 0; i < cache_count; i++)
			if (!caches[i]->return_stacks())
				result = false;
		top_cache->release_empty_pages(free_bytes_kept / top_cache->allocation_size);
	}
	return result;
}

// Gives all locks back, also if another thread has claimed them. After several calls of lock_all only the last call of this
// does so. With keep_caches the locks of the caches stay claimed.
// @retail 0x32c1e0
void c_heap::unlock_all(bool keep_caches)
{
	if (active && thread_safe->release_global(true))
	{
		new_pages->release();
		own_find->release_exclusive();
		if (!keep_caches)
			for (long i = 0; i < cache_count; i++)
				caches[i]->release();
	}
}

// Returns true if an allocation begins at the address and is not free: its page says so, and it does not wait in a stack of its
// cache. *size, if it is given, gets its length. The first byte of a gap between two chunks counts as the beginning of the allocation
// after the gap: see c_bucket::chunk_index_by_shift.
// @retail 0x32c300
bool c_heap::is_allocated(void *address, long *size)
{
	long length;
	s_allocation allocation;
	if (active && find_allocation(address, &allocation, &length) && allocation.is_allocated()
		&& allocation.exact && !(length > 0 && length <= maximum_size && allocation.cache->is_in_stacks(address)))
	{
		if (size != 0)
			*size = length;
		return true;
	}
	return false;
}

// Steps from the allocation at *address to the next one of the heap, or to the first one if *address is 0. *allocated is false
// for a free one, and for one that waits in a stack of its cache; *size gets the length. False at the end, or if no allocation
// begins at *address.
// @retail 0x32c380
bool c_heap::next_allocation(bool *allocated, void **address, long *size)
{
	// As in the original this tests the pointer `allocated`, which the front end always gives, where the other functions test
	// `active`; nothing comes of it, because the front end only calls while the heap is alive.
	if (allocated && own_find->next_allocation(allocated, address, top_cache, size))
	{
		if (*size > 0 && *size <= maximum_size && get_cache(*size)->is_in_stacks(*address))
			*allocated = false;
		return true;
	}
	return false;
}

// Deletes all pages and gives the tables of sizes back. `active` is false before lock_all and unlock_all are called, so they do
// nothing, see lock_all.
// @symbol ??1c_heap@@QAE@XZ 0x32c3e0
c_heap::~c_heap()
{
	active = false;
	lock_all();
	for (long i = 0; i < cache_count; i++)
		caches[i]->forget_all();
	new_pages->delete_all(false);
	unlock_all(true);
	if (small_table != 0)
		source->delete_area(small_table, small_table_size + large_table_size, false);
}

// Checks whether the lengths of a cache fit together, to those of its neighbor and to the top cache, and reports what does not. `next` is the
// cache with the next longer allocations, `stride` the step of its table of sizes, top_size the page size of the top cache; all are in bytes.
__forceinline void check_cache(c_cache *cache, c_cache *next, long stride, long top_size)
{
	long size = cache->allocation_size;
	long chunk = cache->chunk_size;
	long page = cache->page_size;
	if (size % stride != 0)
		report_failure("Cache size not multiple of stride", true);
	if (size >= next->allocation_size)
		report_failure("Cache sizes not in ascending order", true);
	if (size > chunk || chunk > page)
		report_failure("Chunk size not suitable for cache", true);
	if (size >= page)
		report_failure("Cache size larger than parent size", true);
	if (page > top_size)
		report_failure("Parent size exceeds 'TopCache' size", true);
}

// Fills a table of sizes: each entry stands for `stride` bytes more than the one before and gets the shortest cache that holds so many.
#define FILL_SIZE_TABLE(table, entries, list, stride) \
	cache_index = 0; \
	for (i = 0; i < entries; i++) \
	{ \
		if ((i + 1) * stride > list[cache_index]->allocation_size) \
			cache_index++; \
		table[i] = list[cache_index]; \
	}

// Sets the heap up: checks the caches, fills the tables that say which cache serves which size, and tells each cache its
// parent. small_caches and large_caches are two parts of one list of pointers, sorted by the length of their allocations. In
// the first part the lengths must be multiples of small_stride bytes, in the second one of large_stride bytes. The last but one
// is the top cache and the last one the external cache. free_bytes_kept says how much empty memory the top cache keeps. It is
// reported if something does not fit, or if there is no memory.
// @symbol ??0c_heap@@QAE@PAPAUc_cache@@0JPAUc_new_pages@@PAUc_find@@2PAUc_area_source@@JJJJPAUc_thread_safe@@@Z 0x32c490
c_heap::c_heap(c_cache **small_caches, c_cache **large_caches, long free_bytes_kept, c_new_pages *pages, c_find *new_own_find,
	c_find *new_shared_find, c_area_source *area_source, long small_count, long large_count, long small_stride, long large_stride, c_thread_safe *lock)
{
	if (small_count >= 1 && large_count >= 3)
	{
		c_cache *first_small = small_caches[0];
		c_cache *first_large = large_caches[0];
		c_cache *longest = large_caches[large_count - 3];
		cache_count = small_count + large_count;
		minimum_size = first_small->allocation_size;            // nothing reads it
		large_size = first_large->allocation_size;
		maximum_size = longest->allocation_size;
		caches = small_caches;
		external_cache = large_caches[large_count - 1];
		new_pages = pages;
		own_find = new_own_find;
		shared_find = new_shared_find;
		source = area_source;
		top_cache = large_caches[large_count - 2];
		if (external_cache->page_size == top_cache->page_size && is_power_of_two(source->get_page_size())
			&& source->get_page_size() >= get_page_size() && top_cache->page_size >= get_page_size()
			&& is_power_of_two(top_cache->page_size) && small_stride > 0 && is_power_of_two(small_stride)
			&& large_stride >= small_stride && is_power_of_two(large_stride) && get_shift(small_stride, &small_shift)
			&& get_shift(large_stride, &large_shift))
		{
			long top_size = top_cache->page_size;
			long small_entries = large_size / small_stride;
			long large_entries = top_size / large_stride;
			long i;

			free_pages_kept = free_bytes_kept / top_cache->allocation_size;
			smallest_page_mask = top_cache->allocation_size - 1;
			thread_safe = lock;
			small_table_size = small_entries * sizeof(c_cache *);
			large_table_size = large_entries * sizeof(c_cache *);

			// the checks; the last two caches have pages of a single allocation, and no stacks
			for (i = 0; i < small_count; i++)
			{
				c_cache *cache = small_caches[i];
				c_cache *next = small_caches[i + 1];
				check_cache(cache, next, small_stride, top_size);
			}
			for (i = 0; i < large_count - 2; i++)
			{
				c_cache *cache = large_caches[i];
				c_cache *next = large_caches[i + 1];
				check_cache(cache, next, large_stride, top_size);
			}
			for (i = large_count - 2; i < large_count; i++)
			{
				c_cache *cache = large_caches[i];
				long size = cache->allocation_size;
				if (size % large_stride != 0)
					report_failure("Top cache size not multiple of minimum", true);
				if (size != cache->chunk_size)
					report_failure("Chunk size not suitable for top cache", true);
				if (size != cache->page_size)
					report_failure("Page size not suitable for top cache", true);
				if (cache->stack_size != 0)
					report_failure("Cache size not zero for top cache", true);
			}

			// Two tables of sizes, one after the other: an entry for each stride names the shortest cache that holds that many bytes.
			small_table = (c_cache **)source->new_area(source->get_page_size() - 1, small_table_size + large_table_size, false);
			if (small_table != 0)
			{
				long cache_index;
				FILL_SIZE_TABLE(small_table, small_entries, small_caches, small_stride)
				large_table = (c_cache **)((byte *)small_table + small_table_size);
				FILL_SIZE_TABLE(large_table, large_entries, large_caches, large_stride)
				// The parent of a cache is the one whose allocations are as long as its pages. The top cache would be its own: it has none.
				for (i = 0; i < cache_count - 1; i++)
				{
					c_cache *cache = caches[i];
					long page = cache->page_size;
					c_cache *parent = get_cache(page);
					bool top = cache == parent;
					if (is_power_of_two(page) && page >= k_cache_line && page == parent->allocation_size)
					{
						if ((dword)page < smallest_page_mask)
							smallest_page_mask = page - 1;
						cache->connect_cache(this, pages, top ? k_no_parent : parent, own_find, shared_find);
					}
					else
						report_failure("Parent bucket is invalid", true);
				}
				external_cache->connect_cache(this, pages, top_cache, own_find, shared_find);
				new_pages->top_cache = top_cache;   // The page sizes now give the masks for both lookup tables.
				own_find->set_masks(top_cache->allocation_size - 1, smallest_page_mask);
				if (shared_find != 0)
					shared_find->set_masks(top_cache->allocation_size - 1, smallest_page_mask);
				active = true;
			}
			else
				report_failure("Mapping table in constructor for HEAP", true);
		}
		else
			report_failure("The allocation sizes in constructor for HEAP", true);
	}
	else
		report_failure("A heap size in constructor for HEAP", true);
}

// Frees an allocation: of this heap, or else of one that shares a table with it. False if no cache takes it. `size` is its
// length, or 0. If it is given and not above maximum_size, the search begins at the cache for that length, and is done again
// from the top if that fails.
// @retail 0x32ca20
bool c_heap::delete_allocation(void *address, long size)
{
	if (active)
	{
		if (size > 0 && size <= maximum_size && own_find->delete_allocation(address, get_cache(size)))
			return true;
		if (own_find->delete_allocation(address, top_cache))
			return true;
		if (shared_find != 0)
		{
			if (size > 0 && size <= maximum_size && shared_find->delete_allocation(address, get_cache(size)))
				return true;
			return shared_find->delete_allocation(address, top_cache);
		}
	}
	return false;
}

// Frees everything at once but what new_permanent has given. With keep_memory the heap keeps pages, see
// c_new_pages::delete_all, but of the empty ones of the top cache no more than free_pages_kept.
// @retail 0x32cab0
void c_heap::delete_all(bool keep_memory)
{
	if (active)
	{
		lock_all();
		own_find->reset_recent();
		for (long i = 0; i < cache_count; i++)
			caches[i]->forget_all();
		new_pages->delete_all(keep_memory);
		unlock_all(false);
		if (keep_memory)
			top_cache->release_empty_pages(free_pages_kept);
	}
}

// Makes `requested` allocations of at least `size` bytes. True if all could be made. *actual gets how many there are,
// *actual_size the length of each; both may be 0. With `zero` they are filled with 0. As in the original `zero` is forgotten for
// allocations longer than maximum_size, so that these keep what was in the memory before; new_allocation does not forget it.
// @retail 0x32cb20
bool c_heap::multiple_new(long *actual, void **addresses, long requested, long size, long *actual_size, bool zero)
{
	if (active)
	{
		long unused;
		if (actual == 0)
			actual = &unused;
		*actual = 0;
		if (size > 0)
		{
			if (size <= maximum_size)
			{
				c_cache *cache = get_cache(size);
				size = cache->allocation_size;
				cache->multiple_new(actual, addresses, requested);
				if (actual_size != 0)
					*actual_size = size;
				if (zero)
					for (long i = *actual - 1; i >= 0; i--)
						memset(addresses[i], 0, size);
				return *actual == requested ? true : false;
			}
			else
			{
				for (; *actual < requested; ++*actual)
				{
					addresses[*actual] = new_allocation(size, 0, false);
					if (addresses[*actual] == 0)
						break;
				}
				if (actual_size != 0)
					*actual_size = size;
				return *actual == requested ? true : false;
			}
		}
	}
	return false;
}

#define ABSOLUTE(x) ((x) < 0 ? -(x) : (x))

// Says whether `resize` has to move an allocation that would get `change` bytes longer, or shorter if that is below 0. minimum_change: see
// there.
__forceinline bool must_move(long change, long minimum_change)
{
	return (minimum_change > 0 && ABSOLUTE(change) >= minimum_change) || (minimum_change < 0 && (change > 0 || change <= minimum_change));
}

// Returns what `resize` returns if the allocation does not move: its address if it is long enough as it is, that is if `change`, the bytes
// it would have to grow, is not above 0, else 0. *actual_size, if it is given, gets its length, `size`; with the result 0 it stays as it is.
__forceinline void *stay(void *address, long size, long change, long *actual_size)
{
	if (change <= 0)
	{
		if (actual_size != 0)
			*actual_size = size;
		return address;
	}
	return 0;
}

// Gives an allocation another length by moving what is in it to a new one. Returns the address, which is the old one if it has
// not moved, or 0 on failure; then the old allocation is as it was.
//
// `change` is the difference in bytes between the new allocation, as long as its cache makes it, and the old one. If minimum_change
// is above 0, the allocation moves if it grows or shrinks by at least that many bytes; if it is below 0, always to grow, and to
// shrink by at least that many bytes; if it is 0, never. If it does not move but is long enough, it stays; if it is too short, the
// call fails.
//
// *actual_size, if it is given, gets the length. With keep_old the old allocation is not freed. With `zero` everything after the
// bytes that were moved is filled with 0.
// @retail 0x32cc40
void *c_heap::resize(void *address, long new_size, long minimum_change, long *actual_size, bool keep_old, bool zero)
{
	long size;
	if (active && find_allocation(address, 0, &size))
	{
		long moved = size < new_size ? size : new_size;         // Copy only the requested bytes that fit in the old allocation.
		if (moved > 0)
		{
			void *result;
			long length;                    // Compare capacities to decide whether to move. A zero minimum forbids a move.
			if (new_size <= maximum_size)
			{
				c_cache *cache = get_cache(new_size);
				length = cache->allocation_size;          // The cache rounds the request up to its own size.
				long change = length - size;
				if (must_move(change, minimum_change))
					result = cache->new_allocation();
				else
					return stay(address, size, change, actual_size);
			}
			else
			{
				long change = new_size - size;            // An external allocation has exactly the requested size.
				if (must_move(change, minimum_change))
				{
					length = new_size;
					result = external_cache->new_from_bucket(false, new_size);
				}
				else
					return stay(address, size, change, actual_size);
			}
			// A successful move leaves the old allocation live only with keep_old.
			if (result != 0)
			{
				memcpy(result, address, moved);
				if (actual_size != 0)
					*actual_size = length;
				if (!keep_old && !delete_allocation(address, size))
					report_failure("Deleting allocation in Resize", true);
				if (zero)
				{
					length -= moved;
					if (length > 0)
						memset((byte *)result + moved, 0, length);
				}
			}
			return result;
		}
	}
	return 0;
}
