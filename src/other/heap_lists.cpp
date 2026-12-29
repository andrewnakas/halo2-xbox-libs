// Heap library: doubly linked lists. A c_list is the head of a list, where `first` and `last` are the two ends, or a link in
// one, where `next` and `previous` are the neighbors. An entry of a list has a c_list inside it for each list that it can stand
// in.
// @flags /O2 /GX
#include "other_lib.h"

// Makes an empty list, or a link that stands in none.
// @symbol ??0c_list@@QAE@XZ 0x32ee70
c_list::c_list()
{
	first = 0;
	last = 0;
}

// Takes this link out of a list. The link must stand in that list, which is not checked.
// @retail 0x32ee80
void c_list::remove(c_list *list)
{
	if (next != 0)
		next->previous = previous;
	else
		list->last = previous;
	if (previous != 0)
		previous->next = next;
	else
		list->first = next;
	next = 0;
	previous = 0;
}

// Puts this link at the beginning of a list.
// @retail 0x32eed0
void c_list::insert_first(c_list *list)
{
	if ((next = list->first) == 0)
	{
		list->last = this;
		list->first = this;
		previous = 0;
	}
	else
	{
		list->first->previous = this;
		list->first = this;
		previous = 0;
	}
}

// Makes this link the only one of an empty list.
inline void c_list::insert_only(c_list *list)
{
	list->first = this;
	list->last = this;
	next = 0;
	previous = 0;
}

// Puts `link` in front of this one. If the list is empty, `link` becomes its only one and this one is not looked at.
// @retail 0x32ef00
void c_list::insert_before(c_list *list, c_list *link)
{
	if (list->first == 0)
		link->insert_only(list);
	else
	{
		if (previous != 0)
			previous->next = link;
		else
			list->first = link;
		link->previous = previous;
		link->next = this;
		previous = link;
	}
}

// Puts `link` behind this one. If the list is empty, `link` becomes its only one and this one is not looked at.
// @retail 0x32ef50
void c_list::insert_after(c_list *list, c_list *link)
{
	if (list->first == 0)
		link->insert_only(list);
	else
	{
		if (next != 0)
			next->previous = link;
		else
			list->last = link;
		link->next = next;
		link->previous = this;
		next = link;
	}
}

// Forgets both neighbors, or both ends. Does not take a link out of its list.
// @symbol ??1c_list@@QAE@XZ 0x32efa0
c_list::~c_list()
{
	first = 0;
	last = 0;
}
