// Heap library: what a bucket is connected to.
// @flags /O2 /GX
#include "other_lib.h"

c_connections::c_connections()
{
	active = false;
	heap = 0;
	new_pages = 0;
	parent = 0;
	private_find = 0;
	public_find = 0;
}

void c_connections::delete_from_find_32f760(c_page *page)
{
	if (public_find != 0)
		public_find->delete_page_32cff0(page);
	if (private_find != 0)
		private_find->delete_page_32cff0(page);
}

void c_connections::insert_in_find_32f790(c_page *page)
{
	if (private_find != 0)
		private_find->insert_page_32deb0(page);
	if (public_find != 0)
		public_find->insert_page_32deb0(page);
}

void c_connections::connect_32f7c0(c_heap *new_heap, c_new_pages *pages, c_cache *new_parent, c_find *new_private, c_find *new_public)
{
	if (!active)
	{
		heap = new_heap;
		new_pages = pages;
		parent = new_parent;
		private_find = new_private;
		public_find = new_public;
		active = true;
	}
	else if (public_find != new_public || new_pages != pages || parent != new_parent)
		report_failure_32ae60("Sharing violation in UpdateConnections", true);
}

c_connections::~c_connections()
{
	public_find = 0;
	private_find = 0;
	parent = 0;
	new_pages = 0;
	heap = 0;
	active = false;
}
