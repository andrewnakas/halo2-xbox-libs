// Heap library: all pages of a heap, and its permanent memory. The headers of the pages (c_page) are in blocks, areas as long
// as a page of the source, and are sorted into groups by the length of their bit vector; headers without a page wait in a list
// of their group. The memory of a page is an allocation of its parent cache, or an area from the source. Begin with create_page
// and delete_page.
// @flags /O2 /GX
#include "other_lib.h"

#define k_maximum_allocations 0xffff   // in one page; find_group says why more than 0x7fff do not work

// Gets one area for the groups and, after them, the first table of blocks. vector_words has the lengths of the bit vectors, in
// words and rising, `count` of them: each gives a group. It is reported if one of the numbers is not allowed, or if there is
// no memory; whether the groups fit in a page is not checked.
// @symbol ??0c_new_pages@@QAE@PBJPAUc_area_source@@JPAUc_thread_safe@@@Z 0x32b0e0
c_new_pages::c_new_pages(const long *vector_words, c_area_source *area_source, long count, c_thread_safe *lock)
{
	long page = area_source->get_page_size();
	long table = count * sizeof(s_group);
	long rest = page - table;
	long block_limit = rest / sizeof(void *);

	if (is_power_of_two(page) && page >= get_page_size() && count >= 1 && vector_words[count - 1] * k_allocations_in_word <= k_maximum_allocations)
	{
		byte *root = (byte *)area_source->new_area(page - 1, page, false);
		if (root != 0)
		{
			// the area begins with the groups; the rest of it is the first table of blocks
			long previous = 0;
			permanent_used = 0;
			group_count = count;
			maximum_blocks = block_limit;
			page_size = page;
			root_size = page;
			table_size = 0;
			thread_safe = lock;
			block_count = 0;
			version = 0;
			permanent_block = 0;
			groups = (s_group *)root;
			blocks = (void **)(groups + count);
			source = area_source;
			top_cache = 0;
			// a group for each length of a bit vector
			for (long i = 0; i < count; i++)
			{
				long words = vector_words[i];
				if (words > previous)
				{
					s_group *group = &groups[i];
					group->maximum_allocations = words * k_allocations_in_word;
					new (&group->top_pages) c_list;
					new (&group->lower_pages) c_list;
					new (&group->unused) c_list;
					group->vector_bytes = words * sizeof(dword);
					previous = words;
				}
				else
					report_failure("Sizes in constructor for NEW_PAGES", true);
			}
		}
		else
			report_failure("No memory in constructor for NEW_PAGES", true);
	}
	else
		report_failure("Setup of pages in constructor for NEW_PAGES", true);
}

// Gets an area from the source. If its address is not a multiple of alignment_mask + 1, it is given back and that is reported.
// Returns 0 if there is no memory.
__forceinline void *c_new_pages::new_area(long alignment_mask, long size, bool for_page)
{
	void *result = source->new_area(alignment_mask, size, for_page);
	if (result != 0)
	{
		if (ADDRESS_BITS(result, alignment_mask) == 0)
			return result;
		source->delete_area(result, size, for_page);
		report_failure("Alignment of allocation in VerifyNewArea", true);
	}
	return 0;
}

// Takes a page out of one of the lists of its group, and puts its header to the unused ones.
__forceinline void retire_page(c_new_pages::s_group *group, c_list *list, c_page *page)
{
	page->new_page_link.remove(list);
	page->~c_page();
	page->new_page_link.insert_first(&group->unused);
}

// Deletes an empty page: takes it out of the list of its bucket and the page tables, puts its header to the unused ones, and
// gives its memory back to the parent cache or to the source.
// @retail 0x32b2c0
void c_new_pages::delete_page(c_page *page)
{
	c_cache *cache = page->cache;
	void *address = page->address;
	long size = page->size;
	s_group *group = &groups[cache->size_key];

	claim();
	cache->remove_page(page);
	cache->delete_from_find(page);
	retire_page(group, cache->parent == k_no_parent ? &group->top_pages : &group->lower_pages, page);
	release();

	if (size == k_usual_page)
	{
		if (!cache->get_parent()->delete_data_page(address))
			report_failure("Deleting data page in DeletePage", true);
	}
	else
		source->delete_area(address, size, true);
}

// Returns the number of the first group whose bit vectors are long enough for that many allocations, or k_no_size_key. As in the
// original the number of allocations per page is a signed short. The constructor checks the capacity in whole words against
// k_maximum_allocations. Counts from 0x8000 through 0xffff become negative and the page hands out nothing.
// @retail 0x32b400
short c_new_pages::find_group(short allocations)
{
	for (long i = 0; i < group_count; i++)
		if (allocations <= groups[i].maximum_allocations)
			return (short)i;
	return k_no_size_key;
}

// Makes the table of blocks longer if it is full: two pages the first time, then twice as long each time. Without memory the
// old one stays; the callers look again whether it is full.
// @retail 0x32b430
void c_new_pages::grow_block_table()
{
	long new_size = (table_size > 0 ? table_size : page_size) * 2;
	if (block_count >= maximum_blocks)
	{
		void **table = (void **)source->new_area(page_size - 1, new_size, false);
		if (table != 0)
		{
			bool separate = table_size > 0;         // the first table is after the groups, in their area
			long old_size = maximum_blocks * sizeof(void *);
			void **old_table = blocks;
			maximum_blocks = new_size / sizeof(void *);
			table_size = new_size;
			blocks = table;
			memcpy(table, old_table, old_size);
			if (separate)
				source->delete_area(old_table, old_size, false);
		}
	}
}

// Makes a page for a cache, and enters it in the list of the bucket, in the page tables and in its group. `size` is k_usual_page,
// or the bytes of an external allocation. Returns 0 if there is no memory, or if a header with such a long bit vector does not fit
// into a block. The lock is not held while the memory of the page is fetched, because the parent cache may have to come here for a
// page of its own. As in the original the headers of pages take more memory than they need, because the number of bytes in the bit
// vector is taken for a number of words: in the game's heap 320 bytes instead of 128 for a page with 128 allocations of 4 bytes.
// @retail 0x32b4c0
c_page *c_new_pages::create_page(c_cache *cache, long size)
{
	short key = cache->size_key;
	c_page *page = 0;

	claim();
	s_group *group = &groups[key];
	if (group->unused.first == 0)
	{
		// No header is left: divide a new block into headers. Each begins at a cache line of the processor. The bytes of the bit
		// vector are taken for words, see s_group; one word is part of c_page.
		long extra_words = group->vector_bytes - 1;
		long extra = extra_words * sizeof(dword);
		long header = sizeof(c_page) + extra;
		long bytes = (header + (k_cache_line - 1)) & ~(k_cache_line - 1);
		long count = page_size / bytes;
		if (block_count >= maximum_blocks)
		{
			grow_block_table();
			group = &groups[key];           // the same as before: the groups never move
		}
		if (count > 0 && block_count < maximum_blocks)
		{
			byte *block = (byte *)new_area(page_size - 1, page_size, false);
			if (block != 0)
			{
				blocks[block_count++] = block;
				byte *next = block;
				for (long i = 0; i < count; i++)
				{
					c_page *unused = (c_page *)next;
					new (unused) c_page(0, cache, 0, 0, 0);         // the destructor below makes version 0 odd
					unused->~c_page();
					unused->new_page_link.insert_first(&group->unused);
					next += bytes;
				}
			}
		}
	}
	if (group->unused.first != 0)
	{
		void *address;
		c_cache *parent = cache->parent;
		page = c_page::from_new_page_link(group->unused.first);
		// Set a header aside while the lock is free and the page gets its memory.
		page->new_page_link.remove(&group->unused);
		release();

		// the memory: an allocation of the parent, or an area
		if (cache->parent != k_no_parent && size == k_usual_page)
			address = cache->parent->new_data_page();
		else
		{
			long alignment = top_cache->page_size;
			long mask = alignment - 1;
			if (size == k_usual_page)
				size = cache->page_size;
			parent = k_no_parent;
			address = new_area(mask, size, true);
		}

		// With the lock back, register the page with the cache and the lookup table or return its header.
		claim();
		if (address != 0)
		{
			new (page) c_page(address, cache, size, parent, version += 2);
			cache->insert_page(page);
			cache->insert_in_find(page);
			page->new_page_link.insert_first(cache->parent == k_no_parent ? &group->top_pages : &group->lower_pages);
		}
		else
		{
			page->new_page_link.insert_first(&group->unused);
			page = 0;
		}
	}
	release();
	return page;
}

// Takes a page out of the list of its bucket, if it has room and so is there, out of the page tables and out of a list of
// its group, and puts its header to the unused ones.
__forceinline void unlink_page(c_new_pages::s_group *group, c_list *list, c_page *page, c_cache *cache)
{
	if (page->available > 0)
		cache->remove_page(page);
	cache->delete_from_find(page);
	retire_page(group, list, page);
}

// Frees all allocations of the heap, but not the memory from new_permanent. Without keep_memory all pages are deleted. With it the pages of
// the top cache stay, and those of the other caches in which something is allocated, now with nothing in them but pages of smaller caches.
// The empty ones go back to their parents; a page of the top cache that becomes empty by this can go as well, see c_page::delete_allocation.
// The pages of external allocations always go.
// @retail 0x32b850
void c_new_pages::delete_all(bool keep_memory)
{
	claim();
	for (long i = 0; i < group_count; i++)
	{
		s_group *group = &groups[i];
		c_page *next;
		for (c_page *page = c_page::from_new_page_link(group->lower_pages.first); page != 0; page = next)
		{
			void *address = page->address;
			c_cache *cache = page->cache;
			long size = page->size;
			if (page->allocated > 0 && size == k_usual_page && keep_memory)
			{
				page->delete_all();
				next = c_page::from_new_page_link(page->new_page_link.next);
			}
			else
			{
				if (size == k_usual_page)
				{
					if (keep_memory && !cache->parent->delete_data_page(address))
						report_failure("Reset data page in DeleteAll", true);
				}
				else
					source->delete_area(address, size, true);
				// only now, because the parent may have deleted a page of its own, which can be in the same list
				next = c_page::from_new_page_link(page->new_page_link.next);
				unlink_page(group, &group->lower_pages, page, cache);
			}
		}
		if (!keep_memory)
		{
			c_page *page = c_page::from_new_page_link(group->top_pages.first);
			while (page != 0)
			{
				c_cache *cache = page->cache;
				source->delete_area(page->address, page->size, true);
				unlink_page(group, &group->top_pages, page, cache);
				page = c_page::from_new_page_link(group->top_pages.first);
			}
		}
	}
	release();
}

// Gets memory that stays until the heap goes, in steps of 32 bytes. If a block has not enough left, a new one is begun and the
// rest is lost. Returns 0 if `size` is not shorter than a page of the source, or if there is no memory. As in the original the
// lock stays claimed when this fails, so that in a heap with locks the next thread that wants a page waits forever, even if it is
// the same one; the game's heap has no locks.
// @retail 0x32ba90
void *c_new_pages::new_permanent(long size)
{
	claim();
	if (permanent_block == 0 || permanent_used + size > page_size)
	{
		if (block_count >= maximum_blocks)
			grow_block_table();
		if (size >= page_size || block_count >= maximum_blocks)
			return 0;
		void *block = new_area(page_size - 1, page_size, false);
		if (block == 0)
			return 0;
		blocks[block_count++] = block;
		permanent_block = (byte *)block;
		permanent_used = 0;
	}
	void *result = permanent_block + permanent_used;
	permanent_used = (permanent_used + size + (k_cache_line - 1)) & ~(k_cache_line - 1);
	release();
	return result;
}

// Steps from the page that `allocation` names to the first allocation of the next page, or of the first page if
// allocation->address is 0. Only the lower page lists are searched. False at the end, when allocation->address is 0.
// @retail 0x32bbb0
bool c_new_pages::next_page(s_allocation *allocation, c_find *find)
{
	claim();
	if (allocation->address == 0)
	{
		for (long i = 0; i < group_count; i++)
		{
			allocation->page = c_page::from_new_page_link(groups[i].lower_pages.first);
			if (allocation->page != 0)
			{
				allocation->address = allocation->page->address;
				break;
			}
		}
	}
	else
	{
		c_page *page = allocation->page;
		allocation->page = c_page::from_new_page_link(page->new_page_link.next);
		if (allocation->page == 0)
		{
			// that was the last page of its group: look for the next group that has pages
			bool passed = false;
			allocation->address = 0;
			for (long i = 0; i < group_count; i++)
			{
				s_group *group = &groups[i];
				if (!passed)
				{
					if (page == c_page::from_new_page_link(group->lower_pages.last))
						passed = true;
				}
				else
				{
					allocation->page = c_page::from_new_page_link(group->lower_pages.first);
					if (allocation->page != 0)
					{
						allocation->address = allocation->page->address;
						break;
					}
				}
			}
		}
		else
			allocation->address = allocation->page->address;
	}
	if (allocation->address != 0)
		allocation->page->find_allocation(allocation->address, allocation, find, false);
	release();
	return allocation->address != 0 ? true : false;
}

// Deletes all pages and gives all memory back: the blocks, the table of blocks, and the groups. The permanent memory goes with
// the blocks.
// @symbol ??1c_new_pages@@QAE@XZ 0x32bd20
c_new_pages::~c_new_pages()
{
	long i;

	delete_all(false);
	permanent_used = 0;
	permanent_block = 0;
	for (i = 0; i < block_count; i++)
	{
		void *block = blocks[i];
		source->delete_area(block, page_size, false);
	}
	block_count = 0;
	if (table_size > 0)
		source->delete_area(blocks, table_size, false);
	for (i = 0; i < group_count; i++)
	{
		s_group *group = &groups[i];
		group->top_pages.~c_list();
		group->lower_pages.~c_list();
		group->unused.~c_list();
	}
	source->delete_area(groups, root_size, false);
}
