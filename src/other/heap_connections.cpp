// Heap library: tells a bucket what it belongs to: its heap, the page headers, the parent cache, and the tables that give the
// page of an address. Begin with set_connections.
// @flags /O2 /GX
#include "other_lib.h"

// Starts without connections. When the heap is constructed, connect_cache brings the bucket to set_connections.
// @symbol ??0c_connections@@QAE@XZ 0x32f740
c_connections::c_connections()
{
	connected = false;
	heap = 0;
	new_pages = 0;
	parent = 0;
	own_find = 0;
	shared_find = 0;
}

// Takes a page out of the page tables: that of the heap and, if there is one, the shared one.
// @retail 0x32f760
void c_connections::delete_from_find(c_page *page)
{
	if (shared_find != 0)
		shared_find->delete_page(page);
	if (own_find != 0)
		own_find->delete_page(page);
}

// Adds the page to each available table, local first and shared second.
// @retail 0x32f790
void c_connections::insert_in_find(c_page *page)
{
	if (own_find != 0)
		own_find->insert_page(page);
	if (shared_find != 0)
		shared_find->insert_page(page);
}

// Tells the bucket what it belongs to. If it knows that already, nothing changes, and it is reported if the shared table, the
// page headers or the parent are others than before.
// @retail 0x32f7c0
void c_connections::set_connections(c_heap *new_heap, c_new_pages *pages, c_cache *new_parent, c_find *new_own_find, c_find *new_shared_find)
{
	if (!connected)
	{
		connected = true;
		heap = new_heap;
		new_pages = pages;
		parent = new_parent;
		own_find = new_own_find;
		shared_find = new_shared_find;
	}
	else if (shared_find != new_shared_find || new_pages != pages || parent != new_parent)
		report_failure("Sharing violation in UpdateConnections", true);
}

// Forgets all connections.
// @symbol ??1c_connections@@QAE@XZ 0x32f820
c_connections::~c_connections()
{
	shared_find = 0;
	own_find = 0;
	parent = 0;
	new_pages = 0;
	heap = 0;
	connected = false;
}
