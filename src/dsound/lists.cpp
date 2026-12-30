// Three functions for doubly linked lists. The library keeps its events, packets, voices and blocks of memory in such lists; a list
// ends in its own head, so an empty one points to itself. What adds an entry is inline, in dsound_lib.h.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Links the two neighbors of an entry with each other, so that the entry is out of the list.
__forceinline void link_neighbors(s_list *entry)
{
	entry->next->prev = entry->prev;
	entry->prev->next = entry->next;
}

// Takes an entry out of its list and links it to itself, so that taking it out again does no harm. Returns the entry.
// @retail 0x379c60
s_list *__stdcall list_unlink(s_list *entry)
{
	if (entry->next != entry)
	{
		link_neighbors(entry);
		entry->next = entry->prev = entry;
	}
	return entry;
}

// Moves an entry of one list to the end of another.
// @retail 0x37e612
void __stdcall list_move_to_tail(s_list *list, s_list *entry)
{
	link_neighbors(entry);
	list_insert_tail(list, entry);
}

// Moves the first entry of a list to the end of another one. Returns the entry, or `from` itself if that list is empty.
// @retail 0x37f3ec
s_list *__stdcall list_move_first(s_list *to, s_list *from)
{
	s_list *entry = from->next;
	if (entry != from)
		list_move_to_tail(to, entry);
	return entry;
}
