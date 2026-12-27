// Heap library: the heap: which cache serves which size, and everything that works on all caches together. Begin with
// new_allocation and delete_allocation. The callers are the functions in heap_front_end.cpp.
// @flags /O2 /GX
#include "other_lib.h"

// Finds the allocation at an address, in the pages of this heap or of all heaps that share a table. `size` and `allocation` may
// be 0. False if the address is in no page. Whether it is allocated is not tested.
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

// The cache with the shortest allocations that hold `size` bytes; for sizes up to maximum_size.
// @retail 0x32be80
c_cache *c_heap::get_cache(long size)
{
	if (size < large_size)
		return small_table[(size - 1) >> small_shift];
	else
		return large_table[(size - 1) >> large_shift];
}

// True if the address lies in a page of this heap, or of one that shares the table.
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

// Claims all locks of the heap; until unlock_all its thread passes them without looking. If it has them already, that is only
// counted. The lock of the shared table is not among them.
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

// Frees many allocations. True if each one was found and freed. Without a shared table an address that is not in the heap ends
// in a read through a null pointer, unlike in delete_allocation, as in the original.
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

// Allocates: up to maximum_size from the cache of the size, longer ones each as a page of its own. actual_size, if it is given,
// gets the length. Returns 0 if there is no memory.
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

// Empties the stacks of all caches, and gives back empty pages of the top cache until no more than free_bytes_kept bytes are
// left. False if a stack held something that could not go back.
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

// Gives all locks back, also if another thread claimed them. If lock_all was called several times, only the last unlock_all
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

// True if an allocation begins at the address, its page says that it is allocated, and it does not wait in a stack of its
// cache.
// @retail 0x32c300
bool c_heap::is_allocated(void *address, long *size)
{
	long actual;
	s_allocation allocation;
	if (active && find_allocation(address, &allocation, &actual) && (*allocation.vector & allocation.allocated_mask)
		&& allocation.exact && !(actual > 0 && actual <= maximum_size && allocation.cache->is_in_stacks(address)))
	{
		if (size != 0)
			*size = actual;
		return true;
	}
	return false;
}

// The next allocation, see c_front_end::next_allocation. What waits in a stack of its cache counts as free.
// @retail 0x32c380
bool c_heap::next_allocation(bool *active, void **address, long *size)
{
	// this tests the parameter, which hides the member: whether the heap is active is not looked at, as in the original
	if (active && own_find->next_allocation(active, address, top_cache, size))
	{
		if (*size > 0 && *size <= maximum_size && get_cache(*size)->is_in_stacks(*address))
			*active = false;
		return true;
	}
	return false;
}

// Gives all memory back. The heap is not `active` any more when the locks are to be claimed, so they are not, as in the
// original.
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

// Takes the caches, checks their sizes, and connects everything. small_caches and large_caches are two parts of one list of
// pointers; their lengths are multiples of small_stride and large_stride bytes. Of the large ones the last but one is the top
// cache and the last one the external cache. What does not fit, and a lack of memory, is reported.
// @symbol ??0c_heap@@QAE@PAPAUc_cache@@0JPAUc_new_pages@@PAUc_find@@2PAUc_area_source@@JJJJPAUc_thread_safe@@@Z 0x32c490
c_heap::c_heap(c_cache **small_caches, c_cache **large_caches, long free_bytes_kept, c_new_pages *pages, c_find *own,
	c_find *common, c_area_source *area_source, long small_count, long large_count, long small_stride, long large_stride, c_thread_safe *lock)
{
	if (small_count >= 1 && large_count >= 3)
	{
		c_cache *first_small = small_caches[0];
		c_cache *first_large = large_caches[0];
		c_cache *last_large = large_caches[large_count - 3];
		cache_count = small_count + large_count;
		minimum_size = first_small->allocation_size;
		large_size = first_large->allocation_size;
		maximum_size = last_large->allocation_size;
		caches = small_caches;
		external_cache = large_caches[large_count - 1];
		new_pages = pages;
		own_find = own;
		shared_find = common;
		source = area_source;
		top_cache = large_caches[large_count - 2];
		if (external_cache->page_size == top_cache->page_size && is_power_of_two(source->get_page_size())
			&& source->get_page_size() >= get_page_size() && top_cache->page_size >= get_page_size()
			&& is_power_of_two(top_cache->page_size) && small_stride > 0 && is_power_of_two(small_stride)
			&& large_stride >= small_stride && is_power_of_two(large_stride) && get_shift(small_stride, &small_shift)
			&& get_shift(large_stride, &large_shift))
		{
			long top_size = top_cache->page_size;
			// two tables: from each size, divided by the stride, to the shortest cache that holds it
			long small_entries = large_size / small_stride;
			long large_entries = top_size / large_stride;
			long i;

			free_pages_kept = free_bytes_kept / top_cache->allocation_size;
			smallest_page_mask = top_cache->allocation_size - 1;
			thread_safe = lock;
			small_table_size = small_entries * sizeof(c_cache *);
			large_table_size = large_entries * sizeof(c_cache *);

			for (i = 0; i < small_count; i++)
			{
				c_cache *cache = small_caches[i];
				c_cache *next = small_caches[i + 1];
				long size = cache->allocation_size;
				long chunk = cache->chunk_size;
				long page = cache->page_size;
				if (size % small_stride != 0)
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
			for (i = 0; i < large_count - 2; i++)
			{
				c_cache *cache = large_caches[i];
				c_cache *next = large_caches[i + 1];
				long size = cache->allocation_size;
				long chunk = cache->chunk_size;
				long page = cache->page_size;
				if (size % large_stride != 0)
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

			small_table = (c_cache **)source->new_area(source->get_page_size() - 1, small_table_size + large_table_size, false);
			if (small_table != 0)
			{
				long k = 0;
				for (i = 0; i < small_entries; i++)
				{
					if ((i + 1) * small_stride > small_caches[k]->allocation_size)
						k++;
					small_table[i] = small_caches[k];
				}
				large_table = (c_cache **)((byte *)small_table + small_table_size);
				k = 0;
				for (i = 0; i < large_entries; i++)
				{
					if ((i + 1) * large_stride > large_caches[k]->allocation_size)
						k++;
					large_table[i] = large_caches[k];
				}
				// the parent of a cache is the one whose allocations are as long as its pages; the top cache would be its own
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
				new_pages->top_cache = top_cache;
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

// Frees an allocation, of this heap first, then of the heaps that share the table. With a `size` the search begins at the cache
// of that size, and is done again from the top if that finds nothing.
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

// Frees everything at once. With keep_memory the heap keeps empty pages, up to free_pages_kept.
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

// Makes many allocations of one size. `actual` gets their number, actual_size their length. True if all were made. With `zero`
// they are filled with 0, but not if they are longer than maximum_size, as in the original.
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

// Moves an allocation into a new one if its length has to change by minimum_change bytes or more. If minimum_change is
// negative, growing always moves it, and shrinking only by that many bytes; if it is 0, nothing is ever moved. Otherwise it
// stays if it is long enough already, and if not, the function fails. keep_old leaves the old allocation alive, `zero` clears
// what was added. Returns the address, or 0; then nothing has changed.
// @retail 0x32cc40
void *c_heap::resize(void *address, long new_size, long minimum_change, long *actual_size, bool keep_old, bool zero)
{
	long size;
	if (active && find_allocation(address, 0, &size))
	{
		long used = size < new_size ? size : new_size;
		if (used > 0)
		{
			void *result;
			long actual;
			if (new_size <= maximum_size)
			{
				c_cache *cache = get_cache(new_size);
				actual = cache->allocation_size;
				long change = actual - size;
				if ((minimum_change > 0 && ABSOLUTE(change) >= minimum_change) || (minimum_change < 0 && (change > 0 || change <= minimum_change)))
					result = cache->new_allocation();
				else if (change <= 0)
				{
					if (actual_size != 0)
						*actual_size = size;
					return address;
				}
				else
					return 0;
			}
			else
			{
				long change = new_size - size;
				if ((minimum_change > 0 && ABSOLUTE(change) >= minimum_change) || (minimum_change < 0 && (change > 0 || change <= minimum_change)))
				{
					actual = new_size;
					result = external_cache->new_from_bucket(false, new_size);
				}
				else if (change <= 0)
				{
					if (actual_size != 0)
						*actual_size = size;
					return address;
				}
				else
					return 0;
			}
			if (result != 0)
			{
				memcpy(result, address, used);
				if (actual_size != 0)
					*actual_size = actual;
				if (!keep_old && !delete_allocation(address, size))
					report_failure("Deleting allocation in Resize", true);
				if (zero)
				{
					actual -= used;
					if (actual > 0)
						memset((byte *)result + used, 0, actual);
				}
			}
			return result;
		}
	}
	return 0;
}
