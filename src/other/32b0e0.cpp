// Heap library: the pages of a heap: page headers, kept in groups by the size of their bit maps, and the memory behind them.
// @flags /O2 /GX
#include "other_lib.h"


c_new_pages::c_new_pages(const long *sizes, c_area_source *area_source, long count, c_thread_safe *lock)
{
	long page = area_source->get_page_size_329d60();
	long table = count * sizeof(s_group);
	long rest = page - table;
	long block_limit = rest / sizeof(void *);

	if (is_power_of_two_32ee00(page) && page >= get_page_size() && count >= 1 && sizes[count - 1] * 16 <= 0xffff)
	{
		byte *root = (byte *)area_source->new_area_329d80(page - 1, page, false);
		if (root != 0)
		{
			long previous = 0;
			special_used = 0;
			group_count = count;
			maximum_blocks = block_limit;
			page_size = page;
			root_size = page;
			table_size = 0;
			thread_safe = lock;
			block_count = 0;
			version = 0;
			special_block = 0;
			groups = (s_group *)root;
			blocks = (void **)(groups + count);
			source = area_source;
			top_cache = 0;
			for (long i = 0; i < count; i++)
			{
				long size = sizes[i];
				if (size > previous)
				{
					s_group *group = &groups[i];
					group->allocations = size * 16;
					new (&group->external) c_list;
					new (&group->internal) c_list;
					new (&group->free) c_list;
					group->vector_size = size * 4;
					previous = size;
				}
				else
					report_failure_32ae60("Sizes in constructor for NEW_PAGES", true);
			}
		}
		else
			report_failure_32ae60("No memory in constructor for NEW_PAGES", true);
	}
	else
		report_failure_32ae60("Setup of pages in constructor for NEW_PAGES", true);
}

// an area with the alignment checked
__forceinline void *c_new_pages::new_area(long mask, long size, bool commit)
{
	void *result = source->new_area_329d80(mask, size, commit);
	if (result != 0)
	{
		if (((long)result & mask) == 0)
			return result;
		source->delete_area_329d30(result, size, commit);
		report_failure_32ae60("Alignment of allocation in VerifyNewArea", true);
	}
	return 0;
}

void c_new_pages::delete_page_32b2c0(c_page *page)
{
	c_cache *cache = page->cache;
	void *address = page->address;
	long size = page->size;
	s_group *group = &groups[cache->size_key];

	claim();
	cache->remove_page_32f9f0(page);
	cache->delete_from_find_32f760(page);
	page->new_page_link.remove_32ee80(cache->parent == k_no_parent ? &group->external : &group->internal);
	page->~c_page();
	page->new_page_link.insert_32eed0(&group->free);
	release();

	if (size == -1)
	{
		if (!cache->get_parent()->delete_data_page_32eaa0(address))
			report_failure_32ae60("Deleting data page in DeletePage", true);
	}
	else
		source->delete_area_329d30(address, size, true);
}

short c_new_pages::find_group_32b400(short allocations)
{
	for (long i = 0; i < group_count; i++)
		if (allocations <= groups[i].allocations)
			return (short)i;
	return -1;
}

void c_new_pages::resize_blocks_32b430()
{
	long new_size = (table_size > 0 ? table_size : page_size) * 2;
	if (block_count >= maximum_blocks)
	{
		void **table = (void **)source->new_area_329d80(page_size - 1, new_size, false);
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
				source->delete_area_329d30(old_table, old_size, false);
		}
	}
}

c_page *c_new_pages::create_page_32b4c0(c_cache *cache, long size)
{
	short key = cache->size_key;
	c_page *page = 0;

	claim();
	s_group *group = &groups[key];
	if (group->free.first == 0)
	{
		// no header left: cut a block into headers
		long extra_words = group->vector_size - 1;
		long extra = extra_words * sizeof(dword);
		long header = sizeof(c_page) + extra;
		long bytes = (header + 0x1f) & ~0x1f;
		long count = page_size / bytes;
		if (block_count >= maximum_blocks)
		{
			resize_blocks_32b430();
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
					unused->new_page_link.insert_32eed0(&group->free);
					next += bytes;
				}
			}
		}
	}
	if (group->free.first != 0)
	{
		void *address;
		c_cache *parent = cache->parent;
		c_page *fresh = (c_page *)((byte *)group->free.first - 8);
		page = fresh;
		fresh->new_page_link.remove_32ee80(&group->free);
		release();
		if (cache->parent != k_no_parent && size == -1)
			address = cache->parent->create_data_page_32e160();
		else
		{
			long alignment = top_cache->page_size;
			long mask = alignment - 1;
			if (size == -1)
				size = cache->page_size;
			parent = k_no_parent;
			address = new_area(mask, size, true);
		}
		claim();
		if (address != 0)
		{
			new (page) c_page(address, cache, size, parent, version += 2);
			cache->insert_page_32fa40(fresh);
			cache->insert_in_find_32f790(fresh);
			fresh->new_page_link.insert_32eed0(cache->parent == k_no_parent ? &group->external : &group->internal);
		}
		else
		{
			fresh->new_page_link.insert_32eed0(&group->free);
			page = 0;
		}
	}
	release();
	return page;
}

void c_new_pages::delete_all_32b850(bool recycle)
{
	claim();
	for (long i = 0; i < group_count; i++)
	{
		s_group *group = &groups[i];
		c_page *next;
		for (c_page *page = c_page::from_new_page_link(group->internal.first); page != 0; page = next)
		{
			void *address = page->address;
			c_cache *cache = page->cache;
			long size = page->size;
			if (page->allocated > 0 && size == -1 && recycle)
			{
				page->delete_all_32f210();
				next = c_page::from_new_page_link(page->new_page_link.first);
			}
			else
			{
				if (size == -1)
				{
					if (recycle && !cache->parent->delete_data_page_32eaa0(address))
						report_failure_32ae60("Reset data page in DeleteAll", true);
				}
				else
					source->delete_area_329d30(address, size, true);
				next = c_page::from_new_page_link(page->new_page_link.first);
				if (page->available > 0)
					cache->remove_page_32f9f0(page);
				cache->delete_from_find_32f760(page);
				page->new_page_link.remove_32ee80(&group->internal);
				page->~c_page();
				page->new_page_link.insert_32eed0(&group->free);
			}
		}
		if (!recycle)
		{
			c_page *page = c_page::from_new_page_link(group->external.first);
			while (page != 0)
			{
				c_cache *cache = page->cache;
				source->delete_area_329d30(page->address, page->size, true);
				if (page->available > 0)
					cache->remove_page_32f9f0(page);
				cache->delete_from_find_32f760(page);
				page->new_page_link.remove_32ee80(&group->external);
				page->~c_page();
				page->new_page_link.insert_32eed0(&group->free);
				page = c_page::from_new_page_link(group->external.first);
			}
		}
	}
	release();
}

// memory that stays until the heap goes
void *c_new_pages::new_special_32ba90(long size)
{
	claim();
	if (special_block == 0 || special_used + size > page_size)
	{
		if (block_count >= maximum_blocks)
			resize_blocks_32b430();
		if (size >= page_size || block_count >= maximum_blocks)
			return 0;
		void *block = new_area(page_size - 1, page_size, false);
		if (block == 0)
			return 0;
		blocks[block_count++] = block;
		special_block = (byte *)block;
		special_used = 0;
	}
	void *result = special_block + special_used;
	special_used = (special_used + size + 0x1f) & ~0x1f;
	release();
	return result;
}

// steps to the next page
bool c_new_pages::walk_32bbb0(s_allocation *allocation, c_find *find)
{
	claim();
	if (allocation->address == 0)
	{
		for (long i = 0; i < group_count; i++)
		{
			allocation->page = c_page::from_new_page_link(groups[i].internal.first);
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
					if (page == c_page::from_new_page_link(group->internal.last))
						passed = true;
				}
				else
				{
					allocation->page = c_page::from_new_page_link(group->internal.first);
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
		allocation->page->find_page_32f2c0(allocation->address, allocation, find, false);
	release();
	return allocation->address != 0 ? true : false;
}

c_new_pages::~c_new_pages()
{
	long i;

	delete_all_32b850(false);
	special_used = 0;
	special_block = 0;
	for (i = 0; i < block_count; i++)
	{
		void *block = blocks[i];
		source->delete_area_329d30(block, page_size, false);
	}
	block_count = 0;
	if (table_size > 0)
		source->delete_area_329d30(blocks, table_size, false);
	for (i = 0; i < group_count; i++)
	{
		s_group *group = &groups[i];
		group->external.~c_list();
		group->internal.~c_list();
		group->free.~c_list();
	}
	source->delete_area_329d30(groups, root_size, false);
}
