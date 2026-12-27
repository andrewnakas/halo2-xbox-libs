// Heap library: linked lists. A c_list is the head of a list or a link in it. In the head `first` and `last` are the two ends;
// in a link `first` is the next one and `last` the one before, 0 at the ends.
// @flags /O2 /GX
#include "other_lib.h"

// An empty list, or a link in none.
// @symbol ??0c_list@@QAE@XZ 0x32ee70
c_list::c_list()
{
	first = 0;
	last = 0;
}

// Takes this link out of a list.
// @retail 0x32ee80
void c_list::remove(c_list *list)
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

// Puts this link at the beginning of a list.
// @retail 0x32eed0
void c_list::insert_first(c_list *list)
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

// Puts `link` in front of this one, or into the list if that is empty.
// @retail 0x32ef00
void c_list::insert_before(c_list *list, c_list *link)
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

// Puts `link` behind this one, or into the list if that is empty.
// @retail 0x32ef50
void c_list::insert_after(c_list *list, c_list *link)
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

// Forgets both neighbours. Does not take a link out of its list.
// @symbol ??1c_list@@QAE@XZ 0x32efa0
c_list::~c_list()
{
	first = 0;
	last = 0;
}
