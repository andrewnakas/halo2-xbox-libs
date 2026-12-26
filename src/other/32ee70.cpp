// Heap library: linked lists.
// @flags /O2 /GX
#include "other_lib.h"

c_list::c_list()
{
	first = 0;
	last = 0;
}

void c_list::remove_32ee80(c_list *list)
{
	if (first != 0)
		first->last = last;
	else
		list->last = last;
	if (last != 0)
		last->first = first;
	else
		list->first = first;
	first = 0;
	last = 0;
}

void c_list::insert_32eed0(c_list *list)
{
	if ((first = list->first) == 0)
	{
		list->last = this;
		list->first = this;
		last = 0;
	}
	else
	{
		list->first->last = this;
		list->first = this;
		last = 0;
	}
}

void c_list::insert_before_32ef00(c_list *list, c_list *link)
{
	if (list->first == 0)
	{
		list->first = link;
		list->last = link;
		link->first = 0;
		link->last = 0;
	}
	else
	{
		if (last != 0)
			last->first = link;
		else
			list->first = link;
		link->last = last;
		link->first = this;
		last = link;
	}
}

void c_list::insert_after_32ef50(c_list *list, c_list *link)
{
	if (list->first == 0)
	{
		list->first = link;
		list->last = link;
		link->first = 0;
		link->last = 0;
	}
	else
	{
		if (first != 0)
			first->last = link;
		else
			list->last = link;
		link->first = first;
		link->last = this;
		first = link;
	}
}

c_list::~c_list()
{
	first = 0;
	last = 0;
}
