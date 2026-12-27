// Heap library: the pages of a heap. Their headers stand in blocks of memory of their own, sorted into groups by the length of
// the bit vector; headers without a page wait in a list of their group. The memory behind a page is an allocation of a larger
// cache, or an area from the source. Begin with create_page and delete_page.
// @flags /O2 /GX
#include "other_lib.h"

#define k_maximum_allocations 0xffff   // in one page

// vector_sizes has `count` lengths of bit vectors, in words and rising: one group of headers for each. The groups and the first
// table of blocks share one area. What does not fit, and a lack of memory, is reported.
// @symbol ??0c_new_pages@@QAE@PBJPAUc_area_source@@JPAUc_thread_safe@@@Z 0x32b0e0
c_new_pages::c_new_pages(const long *vector_sizes, c_area_source *area_source, long count, c_thread_safe *lock)
{
	long page = area_source->get_page_size();
	long table = count * sizeof(s_group);
	long rest = page - table;
	long block_limit = rest / sizeof(void *);

	if (is_power_of_two(page) && page >= get_page_size() && count >= 1 && vector_sizes[count - 1] * k_allocations_in_word <= k_maximum_allocations)
	{
		byte *root = (byte *)area_source->new_area(page - 1, page, false);
		if (root != 0)
		{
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
			for (long i = 0; i < count; i++)
			{
				long size = vector_sizes[i];
				if (size > previous)
				{
					s_group *group = &groups[i];
					group->allocations = size * k_allocations_in_word;
					new (&group->top_pages) c_list;
					new (&group->lower_pages) c_list;
					new (&group->unused) c_list;
					group->vector_size = size * 4;         // bytes; see s_group
					previous = size;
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

// An area from the source, aligned to mask + 1 bytes. If it is not, it is given back and that is reported. Returns 0 if there
// is no memory.
__forceinline void *c_new_pages::new_area(long mask, long size, bool commit)
{
	void *result = source->new_area(mask, size, commit);
	if (result != 0)
	{
		if (((long)result & mask) == 0)
			return result;
		source->delete_area(result, size, commit);
		report_failure("Alignment of allocation in VerifyNewArea", true);
	}
	return 0;
}

// Gives a page back: out of the list of its cache and the page tables, its header to the unused ones, its memory to the larger
// cache it came from, or to the source.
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
	page->new_page_link.remove(cache->parent == k_no_parent ? &group->top_pages : &group->lower_pages);
	page->~c_page();
	page->new_page_link.insert_first(&group->unused);
	release();

	if (size == k_usual_page)
	{
		if (!cache->get_parent()->delete_data_page(address))
			report_failure("Deleting data page in DeletePage", true);
	}
	else
		source->delete_area(address, size, true);
}

// The first group whose bit vectors are long enough for so many allocations, or -1.
// @retail 0x32b400
short c_new_pages::find_group(short allocations)
{
	for (long i = 0; i < group_count; i++)
		if (allocations <= groups[i].allocations)
			return (short)i;
	return -1;
}

// Makes the table of blocks twice as long if it is full. Without memory the old one stays; the callers look again whether it is
// full.
// @retail 0x32b430
void c_new_pages::grow_block_table()
{
	long new_size = (table_size > 0 ? table_size : page_size) * 2;
	if (block_count >= maximum_blocks)
	{
		void **table = (void **)source->new_area(page_size - 1, new_size, false);
		if (table != 0)
		{
			bool separate = table_size > 0;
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

// Makes a page for a cache and enters it everywhere. `size` is k_usual_page, or the bytes of a single large allocation. The
// lock is free while the memory is fetched. Returns 0 if there is no memory.
// @retail 0x32b4c0
c_page *c_new_pages::create_page(c_cache *cache, long size)
{
	short key = cache->size_key;
	c_page *page = 0;

	claim();
	s_group *group = &groups[key];
	if (group->unused.first == 0)
	{
		// no header left: divide a block into headers
		long extra_words = group->vector_size - 1;
		long extra = extra_words * sizeof(dword);
		long header = sizeof(c_page) + extra;
		long bytes = (header + (k_cache_line - 1)) & ~(k_cache_line - 1);
		long count = page_size / bytes;
		if (block_count >= maximum_blocks)
		{
			grow_block_table();
			group = &groups[key];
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
					new (unused) c_page(0, cache, 0, 0, 0);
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
		c_page *fresh = (c_page *)((byte *)group->unused.first - 8);     // its new_page_link
		page = fresh;                                   // two names for one page only for the compiler
		fresh->new_page_link.remove(&group->unused);
		release();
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
		claim();
		if (address != 0)
		{
			new (page) c_page(address, cache, size, parent, version += 2);
			cache->insert_page(fresh);
			cache->insert_in_find(fresh);
			fresh->new_page_link.insert_first(cache->parent == k_no_parent ? &group->top_pages : &group->lower_pages);
		}
		else
		{
			fresh->new_page_link.insert_first(&group->unused);
			page = 0;
		}
	}
	release();
	return page;
}

// Deletes all pages. With keep_memory the pages of the top cache stay with the heap, and lower pages that have allocations stay
// too, emptied.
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
				next = c_page::from_new_page_link(page->new_page_link.first);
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
				next = c_page::from_new_page_link(page->new_page_link.first);
				if (page->available > 0)
					cache->remove_page(page);
				cache->delete_from_find(page);
				page->new_page_link.remove(&group->lower_pages);
				page->~c_page();
				page->new_page_link.insert_first(&group->unused);
			}
		}
		if (!keep_memory)
		{
			c_page *page = c_page::from_new_page_link(group->top_pages.first);
			while (page != 0)
			{
				c_cache *cache = page->cache;
				source->delete_area(page->address, page->size, true);
				if (page->available > 0)
					cache->remove_page(page);
				cache->delete_from_find(page);
				page->new_page_link.remove(&group->top_pages);
				page->~c_page();
				page->new_page_link.insert_first(&group->unused);
				page = c_page::from_new_page_link(group->top_pages.first);
			}
		}
	}
	release();
}

// Gets memory that stays until the heap goes, in steps of 32 bytes; the rest of a block that is too short is lost. Returns 0 if
// `size` is not shorter than a page, or without memory; then the lock stays claimed, a mistake of the original.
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

// Steps to the first allocation of the next page, or of the first page if there is no address yet. The pages of the top cache
// are left out: they are divided into pages of other caches. False at the end.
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
		allocation->page = c_page::from_new_page_link(page->new_page_link.first);
		if (allocation->page == 0)
		{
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

// Deletes all pages and gives all memory back, the permanent one too.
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
