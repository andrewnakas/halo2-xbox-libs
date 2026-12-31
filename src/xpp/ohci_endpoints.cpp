// Host controller: the lists of endpoints that the controller walks through, and the bandwidth of those endpoints that have a
// fixed share of the frames. Begin with ohci_link_periodic_endpoint. There are two kinds of lists:
//   control and bulk         one plain list each, for what is left of a frame: ohci_link_endpoint, ohci_unlink_endpoint
//   interrupt, isochronous   a tree of lists: ohci_link_periodic_endpoint, ohci_unlink_periodic_endpoint
// The tree: each place in it has a list of endpoints, and the branches of place n are the places 2n and 2n + 1. An endpoint that
// is polled every n frames (1, 2, 4 .. 32) is in one of the places n to 2n - 1, and the lists of these places are used in
// every n-th frame: that of place 1 in all frames, those of 2 and 3 by turns, and so on down to the leaves, 32 to 63, each of
// which has one of 32 frames. In each frame the controller begins with the list of a leaf and goes on up to place 1; so each list
// ends with a link to the next list above it that has an endpoint. Place 0 is for isochronous endpoints: it comes after place 1,
// in each frame.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Bandwidth used at a place and in the fuller one of its two branches, in bit times.
#define LOAD(place) ((place).below + (place).own)

// The rows of the tree below a place, each from `first` to `last`: FIRST_ROW_BELOW gives the nearest one, NEXT_ROW the one below that.
#define FIRST_ROW_BELOW(place, first, last) \
	if ((place) == 0) \
	{ \
		last = 1; \
		first = 1; \
	} \
	else \
	{ \
		first = last = place; \
		first <<= 1; \
		last = last * 2 + 1; \
	}
#define NEXT_ROW(first, last) \
	first <<= 1; \
	last = last * 2 + 1;

// Returns the nearest place above this one whose list has an endpoint, or place 0 if none has.
__forceinline byte place_above(s_host *host, byte index)
{
	while (1)
	{
		index >>= 1;
		if (host->intervals[index].first != 0)
			break;
		if (index == 0)
			break;
	}
	return index;
}

// Finds the list for a control or a bulk endpoint: `list` gets the place of our link to its first endpoint, `head` the register
// that has the same for the controller.
#define SELECT_LIST(host, endpoint, list, head) \
	if ((endpoint)->type == k_endpoint_control) \
	{ \
		list = &(host)->control_list; \
		head = &(host)->registers->control_head; \
	} \
	else \
	{ \
		list = &(host)->bulk_list; \
		head = &(host)->registers->bulk_head; \
	}

// Puts a control or bulk endpoint at the head of its list.
// @retail 0x40ec0d
void __fastcall ohci_link_endpoint(s_host *host, s_endpoint *endpoint)
{
	s_endpoint **list;
	volatile dword *head;
	SELECT_LIST(host, endpoint, list, head)
	endpoint->next = *list;
	*list = endpoint;
	if (endpoint->next == 0)
		endpoint->next_address = 0;
	else
		endpoint->next_address = endpoint->next->address;
	*head = endpoint->address;
}

// Takes a control or bulk endpoint out of its list. It must be there: if the search does not find it, a null pointer is used.
// @retail 0x40ec4a
void __fastcall ohci_unlink_endpoint(s_host *host, s_endpoint *endpoint)
{
	s_endpoint **list;
	volatile dword *head;
	SELECT_LIST(host, endpoint, list, head)
	s_endpoint *entry = *list;
	s_endpoint *before = 0;
	do
	{
		if (endpoint == entry)
			break;
		before = entry;
		entry = entry->next;
	}
	while (entry != 0);
	if (before != 0)
	{
		before->next = entry->next;
		before->next_address = entry->next_address;
	}
	else
	{
		*list = entry->next;
		*head = entry->next_address;
	}
}

// Links all lists that lead to place `index` to `address`, where the controller has to go on after them. That is the new first
// endpoint of this place, or, if its list has become empty, the first one of the next list above, or 0. In each branch below, the
// nearest list with an endpoint gets the link at its end. Where there is none down to a leaf, the controller's own table of 32
// frames gets it. The place of a leaf in that table is its number, counted from the first leaf, with its five bits in reverse
// order, which spreads the frames of each place evenly.
// @retail 0x40ecb0
void __fastcall ohci_link_interval(s_host *host, dword address, byte index)
{
	if (index >= k_interval_leaves)
		host->shared->periodic[ohci_reverse_bits(k_interval_leaves_width, index - k_interval_leaves)] = address;
	else
	{
		byte below = index * 2 + 1;
		for (byte i = 0; i < 2; i++)
		{
			s_interval *interval = &host->intervals[below];
			if (interval->first == 0)
				ohci_link_interval(host, address, below);
			else
				interval->last->next_address = address;
			below = index << 1;
			if (below == 0)           // of place 0 there is only one branch, place 1
				break;
		}
	}
}

// Puts an interrupt or isochronous endpoint into the tree and counts its bandwidth. The caller has set next_address to 0. An
// interrupt endpoint goes to the place with the least load among those of its interval; the interval is rounded down to a power
// of 2, at most 32 frames. An isochronous endpoint goes to place 0. Returns 0, or k_usb_no_bandwidth if a frame would be too
// full; then nothing is changed.
// @retail 0x40ed27
long __fastcall ohci_link_periodic_endpoint(s_host *host, s_endpoint *endpoint)
{
	byte index, first, last, end, i;
	word best;
	// The place, and the load of the fullest one of its frames: its own endpoints, those above it, and the fuller branch below.
	if (endpoint->type == k_endpoint_interrupt)
	{
		s_interval *tree = host->intervals;
		byte size;
		for (size = k_interval_leaves; size > endpoint->interval; size >>= 1)
			;
		best = k_frame_bits;
		i = size;
		end = (size << 1) - 1;
		for (; i <= end; i++)
		{
			word load = tree[i].own + tree[i].above + tree[i].below;
			if (load < best)
			{
				best = load;
				index = i;
			}
		}
	}
	else
	{
		index = 0;
		best = host->intervals[0].below + host->intervals[0].own;
	}
	if (endpoint->bandwidth + best > host->frame_limits.periodic)
		return k_usb_no_bandwidth;
	// The bandwidth: added here, and to `above` of all places below, row by row of the tree, each from `first` to `last`.
	s_interval *interval = &host->intervals[index];
	endpoint->interval_index = index;
	interval->own += endpoint->bandwidth;
	FIRST_ROW_BELOW(index, first, last)
	while (last <= k_interval_count)
	{
		for (byte j = first; j <= last; j++)
			host->intervals[j].above += endpoint->bandwidth;
		NEXT_ROW(first, last)
	}
	// also to `below` of the places above, as long as this branch is the fuller one of the two
	byte at = index;
	s_interval *tree = host->intervals;
	while (at > 1)
	{
		byte beside = at ^ 1;
		if (LOAD(tree[at]) <= LOAD(tree[beside]))
			break;
		byte parent = at >> 1;
		tree[parent].below = (word)LOAD(tree[at]);
		at = parent;
	}
	if (at == 1)
		host->intervals[0].below = LOAD(host->intervals[1]);
	// The lists. The first endpoint of a place gets the link to the next list above; a further one goes in front of the others.
	if (interval->first == 0)
	{
		byte above = place_above(host, index);
		s_endpoint *next = host->intervals[above].first;
		if (next != 0)
			endpoint->next_address = next->address;
		interval->last = interval->first = endpoint;
		endpoint->next = 0;
	}
	else
	{
		endpoint->next = interval->first;
		interval->first = endpoint;
		endpoint->next_address = endpoint->next->address;
	}
	ohci_link_interval(host, endpoint->address, index);
	return 0;
}

// Takes an interrupt or isochronous endpoint out of the tree and gives its bandwidth back. It must be there: if the search does
// not find it, a null pointer is used.
// @retail 0x40ef03
void __fastcall ohci_unlink_periodic_endpoint(s_host *host, s_endpoint *endpoint)
{
	byte first, last;
	s_endpoint *before = 0;
	word bandwidth = endpoint->bandwidth;
	byte index = endpoint->interval_index;     // goes up the tree at the end
	byte place = endpoint->interval_index;     // stays
	s_interval *interval = &host->intervals[index];
	s_endpoint *entry = interval->first;
	do
	{
		if (entry == endpoint)
			break;
		before = entry;
		entry = entry->next;
	}
	while (entry != 0);
	// What led to it now leads to the next one in this list, or else to the first one of the next list above.
	dword address;
	s_endpoint *after = entry->next;
	if (after == 0)
	{
		interval->last = before;
		address = 0;
		if (index != 0)
		{
			after = host->intervals[place_above(host, index)].first;
			if (after != 0)
				address = after->address;
		}
	}
	else
		address = after->address;
	if (before == 0)
	{
		interval->first = entry->next;
		ohci_link_interval(host, address, place);
	}
	else
	{
		before->next = entry->next;
		before->next_address = address;
	}
	// The bandwidth: here, and in `above` of all places below, row by row.
	interval->own -= bandwidth;
	FIRST_ROW_BELOW(index, first, last)
	while (last <= k_interval_count)
	{
		for (byte i = first; i <= last; i++)
			host->intervals[i].above -= endpoint->bandwidth;
		NEXT_ROW(first, last)
	}
	// On the way up the other branch may be the fuller one now. If `below` of a place does not change, those further up do not either.
	s_interval *tree = host->intervals;
	while (index > 1)
	{
		byte beside = index ^ 1;
		byte parent = index >> 1;
		if (LOAD(tree[index]) <= LOAD(tree[beside]))
		{
			if (LOAD(tree[beside]) == tree[parent].below)
				break;
			index = beside;
		}
		tree[parent].below = (word)LOAD(tree[index]);
		index = parent;
	}
	if (index == 1)
		host->intervals[0].below = LOAD(host->intervals[1]);
}
