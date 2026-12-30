// Heap library: the caches. A cache is a bucket with two stacks in front of it, `ready` with allocations that can be handed out
// and `deleted` with those that still have to go back to their pages. With the stacks most calls need no page at all. The first
// allocation makes them; if stack_size is 0 or 1 there are none, and each call goes to the bucket. In the game's heap it is 0 for all
// caches. Begin with new_allocation and delete_allocation.
// @flags /O2 /GX /arch:SSE
#include "other_lib.h"

#define k_stack_size_limit 0x1ffff     // a stack must be made for fewer allocations than this

// Sets up a cache whose stacks are not made yet. `size` says how many allocations each of them will have room for; the other
// lengths are in bytes, as in c_bucket. A size below 0 or from k_stack_size_limit on is reported. create_stacks says what becomes
// of one from 0x8000 on.
// @symbol ??0c_cache@@QAE@JJJJ_NPAUc_thread_safe@@@Z 0x32e020
c_cache::c_cache(long allocation, long size, long chunk, long page, bool reuse, c_thread_safe *lock) : c_bucket(allocation, chunk, page)
{
	if (size >= 0 && size < k_stack_size_limit)
	{
		stacks_active = false;
		reuse_deleted = reuse;
		thread_safe = lock;
		stack_size = (short)size;
		batch = 1;
		children = 0;
		deleted = 0;
		ready = 0;
		deleted_count = 0;
		ready_count = 0;
	}
	else
		report_failure("Cache size in constructor for CACHE", true);
}

// Gets the memory of the two stacks. Without it the cache works as if it had none, and the next allocation tries again. But in a
// heap with locks c_new_pages::new_permanent keeps its lock when it fails, so the next request to it waits forever, which can be
// one for this same allocation. As in the original stack_size is a short, although the constructor takes sizes up to 0x1fffe:
// one from 0x8000 on loses its upper bits, so that the stacks get fewer places than were asked for, or are never made; the
// caches of the game's heap have no stacks.
// @retail 0x32e0f0
void c_cache::create_stacks()
{
	if (deleted == 0)
	{
		long size = stack_size * sizeof(s_deleted);
		deleted = (s_deleted *)new_pages->new_permanent(size);
	}
	if (ready == 0)
	{
		long size = stack_size * sizeof(void *);
		ready = (void **)new_pages->new_permanent(size);
	}
	if (ready != 0 && deleted != 0)
	{
		stacks_active = true;
		batch = 1;
		deleted_count = 0;
		ready_count = 0;
	}
}

// Makes an allocation in the pages of a cache, past its stacks and under its lock. The parameters and the result are those of
// c_bucket::new_from_page.
__forceinline void *new_past_stacks(c_cache *cache, bool split, long size)
{
	cache->claim();
	void *result = cache->new_from_page(split, size);
	cache->release();
	return result;
}

// Makes an allocation that a smaller cache uses as one of its pages. Returns 0 if there is no memory.
// @retail 0x32e160
void *c_cache::new_data_page()
{
	return new_past_stacks(this, true, k_usual_page);
}

// Takes an allocation back. Without stacks it goes to its page, and the result is false if the page does not take it. With
// stacks it only waits in one of them, and the result is true even if the page will not take it later. With reuse_deleted, an
// allocation that is not above the first page with room goes on the ready stack, if that is not full, and so does any if no page
// has room: low addresses are used first, so that the higher pages become empty. All others go on the deleted stack. When that is
// full they all go back to their pages, and the result is false if one of them could not. `version` is that of the page when it
// was found.
// @retail 0x32e1f0
bool c_cache::delete_allocation(void *address, c_page *page, long version)
{
	bool result;
	claim();
	if (stacks_active)
	{
		if (reuse_deleted && (byte *)address < first_page_last_byte && ready_count < stack_size)
		{
			ready[ready_count++] = address;
			result = true;
		}
		else
		{
			s_deleted *entry = &deleted[deleted_count++];
			entry->address = address;
			entry->page = page;
			entry->version = version;
			if (deleted_count >= stack_size)
			{
				long actual;
				result = multiple_delete(deleted, &actual, deleted_count);
				deleted_count = 0;
			}
			else
				result = true;
		}
	}
	else
		result = delete_from_page(address, page, version);
	release();
	return result;
}

// Empties the stacks without giving anything back to the pages. c_new_pages::delete_all comes next and deletes or empties
// these.
// @retail 0x32e300
void c_cache::forget_all()
{
	stacks_active = false;
	batch = 1;
	deleted_count = 0;
	ready_count = 0;
}

// Returns the page that a smaller cache has made of the allocation in which the address lies, or 0. `find` is the page table.
// @retail 0x32e320
c_page *c_cache::find_child_page(void *address, c_find *find)
{
	return find->find_page((void *)((size_t)address & ~(allocation_size - 1)), this);
}

// Returns the page in which the address lies, or 0. It looks for a page that begins at the address, rounded down to the page
// size of this cache, and that has the same parent. So it can be a page of another cache with pages of this size, and in the
// top cache also one of the external cache, see c_find::contains.
// @retail 0x32e340
c_page *c_cache::find_page(void *address, c_find *find)
{
	long mask = ~(page_size - 1);
	return find->find_page((void *)((size_t)address & mask), parent);
}

// Makes up to `requested` allocations. *actual gets how many there are. False if there is not even one. They all come from the
// ready stack if it has enough; if it has not, reuse_deleted lets the deleted ones move there first. Otherwise they all come
// from the pages, and if the ready stack is at most half full it gets another batch. A cache that has not made its stacks yet makes them
// here and leaves them empty.
// @retail 0x32e360
bool c_cache::multiple_new(long *actual, void **addresses, long requested)
{
	bool result;
	claim();
	if (stacks_active)
	{
		if (requested > ready_count && reuse_deleted)
		{
			while (deleted_count > 0 && ready_count < stack_size)
				ready[ready_count++] = deleted[--deleted_count].address;
		}
		if (requested <= ready_count)
		{
			for (long i = 0; i < requested; i++)
				addresses[i] = ready[--ready_count];
			*actual = requested;
			result = true;
		}
		else
		{
			result = multiple_new_from_pages(actual, addresses, requested);
			if (ready_count <= stack_size / 2)
			{
				long count;
				long room = stack_size - ready_count;
				grow_batch();
				multiple_new_from_pages(&count, &ready[ready_count], batch < room ? batch : room);
				ready_count += count;
			}
		}
	}
	else
	{
		if (stack_size > 1)
			create_stacks();
		result = multiple_new_from_pages(actual, addresses, requested);
	}
	release();
	return result;
}

// Makes an allocation and returns its address, or 0 if there is no memory. It comes from the ready stack, or with reuse_deleted
// from the deleted ones. If there is none, the pages are asked for a whole batch, which may come in part only; each batch is
// twice as large as the one before, up to stack_size. A cache without stacks, as in the game's heap, asks the pages for just
// one.
// @retail 0x32e500
void *c_cache::new_allocation()
{
	void *result;
	claim();
	if (stacks_active)
	{
		if (ready_count > 0)
			result = ready[--ready_count];
		else if (deleted_count > 0 && reuse_deleted)
			result = deleted[--deleted_count].address;
		else
		{
			grow_batch();
			if (multiple_new_from_pages(&ready_count, ready, batch))
				result = ready[--ready_count];
			else
				result = 0;
		}
	}
	else
	{
		if (stack_size > 1)
			create_stacks();
		result = new_from_page(false, k_usual_page);
	}
	release();
	prefetch(result, k_cache_line);         // the caller is going to use it
	return result;
}

// Makes an allocation past the stacks. The parameters and the result are those of c_bucket::new_from_page.
// @retail 0x32e630
void *c_cache::new_from_bucket(bool split, long size)
{
	return new_past_stacks(this, split, size);
}

// Deletes empty pages until no more than maximum_pages have room, or no empty ones are left: c_bucket::delete_empty_pages with
// the lock claimed.
// @retail 0x32e6d0
void c_cache::release_empty_pages(long maximum_pages)
{
	claim();
	delete_empty_pages(maximum_pages);
	release();
}

// Returns true if the allocation waits in one of the stacks: it is free, although its page says that it is not.
// @retail 0x32e760
bool c_cache::is_in_stacks(void *address)
{
	bool found = false;
	if (stacks_active)
	{
		claim();
		if (stacks_active)
		{
			long i;
			for (i = ready_count - 1; i >= 0; i--)
				if (address == ready[i])
				{
					found = true;
					break;
				}
			if (!found)
				for (i = deleted_count - 1; i >= 0; i--)
					if (address == deleted[i].address)
					{
						found = true;
						break;
					}
		}
		release();
	}
	return found;
}

// Gives everything in the stacks back to the pages. The stacks are not used again until the next allocation. False if something
// could not go back.
// @retail 0x32e840
bool c_cache::return_stacks()
{
	bool result = true;

	claim();
	stacks_active = false;
	batch = 1;
	if (deleted_count > 0)
	{
		long actual;
		result = multiple_delete(deleted, &actual, deleted_count) ? true : false;
		deleted_count = 0;
	}
	if (ready_count > 0)
	{
		// the ready stack has only addresses: look up their pages, and put them into the stack of the deleted ones
		own_find->claim_shared();
		for (ready_count--; ready_count >= 0; ready_count--)
		{
			void *address = ready[ready_count];
			c_page *page = parent->find_child_page(address, own_find);
			if (page != 0)
			{
				s_deleted *entry = &deleted[deleted_count++];
				entry->address = address;
				entry->page = page;
				entry->version = page->version;
			}
			else
				result = false;
		}
		own_find->release_shared();
	}
	if (deleted_count > 0)
	{
		long actual;
		result = multiple_delete(deleted, &actual, deleted_count) && result;
		deleted_count = 0;
	}
	release();
	return result;
}

// Tells the cache what it belongs to, and counts it with its parent, if it has one.
// @retail 0x32ea10
void c_cache::connect_cache(c_heap *new_heap, c_new_pages *pages, c_cache *new_parent, c_find *new_own_find, c_find *new_shared_find)
{
	if (new_parent != k_no_parent)
		new_parent->children++;
	connect_bucket(new_heap, pages, new_parent, new_own_find, new_shared_find);
}

// Reports it if the stacks are still in use. forget_all or return_stacks must have come before.
// @symbol ??1c_cache@@QAE@XZ 0x32ea30
c_cache::~c_cache()
{
	if (stacks_active)
		report_failure("Cache active in destructor for CACHE", true);
}

// Takes back an allocation that was a page of a smaller cache. False if its page does not take it, see c_page::delete_allocation.
// If its page is not in the page table that is reported.
// @retail 0x32eaa0
bool c_cache::delete_data_page(void *address)
{
	bool result;
	s_allocation allocation;

	claim();
	own_find->claim_shared();
	c_page *page = find_page(address, own_find);
	if (page != 0)
		page = page->find_allocation(address, &allocation, own_find, false);
	own_find->release_shared();
	if (page != 0)
		result = page->delete_allocation(&allocation);
	else
		report_failure("No data page in DeleteDataPage", true);
	release();
	return result;
}
