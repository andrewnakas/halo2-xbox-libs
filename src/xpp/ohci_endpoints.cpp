// Host controller: the lists of endpoints that the controller walks, and the bandwidth of those that are polled. Begin with
// ohci_link_periodic_endpoint. There are two kinds:
//   control and bulk         one plain list each, worked off with what is left of a frame: ohci_link_endpoint, ohci_unlink_endpoint
//   interrupt, isochronous   a tree of lists, one for each interval of polling: ohci_link_periodic_endpoint and
//                            ohci_unlink_periodic_endpoint
// The tree: place 1 is polled in each frame, 2 and 3 in each second, 4 to 7 in each fourth, up to 32 to 63 for each of 32 frames; the
// places below n are 2n and 2n + 1. Place 0, for isochronous endpoints, comes behind place 1. The controller begins with a leaf and goes
// on towards the root, so each list ends with a link to the next list above it that has an endpoint.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Returns the interval with this number.
__forceinline s_interval *at(s_interval *intervals, byte index)
{
	return &intervals[index];
}

// bandwidth used at a place and in the fuller one of its two branches
__forceinline long load(s_interval *interval)
{
	return interval->below + interval->own;
}

// The list for a control or a bulk endpoint: ours, and the register in which the controller looks for the first one.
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

// Takes a control or bulk endpoint out of its list. It must be in it: the end of the search is not checked.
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

// Makes the lists that lead to place `index` go on at `address`, because its list has a new first endpoint. In each branch below that is
// the nearest list with an endpoint, whose last one gets the new link; where there is none down to the leaf, the controller's own table of
// 32 frames gets it. The leaves stand in that table with their bits in reverse order, which spreads the frames of an interval evenly.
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
			if (below == 0)           // below place 0 there is only place 1
				break;
		}
	}
}

// Puts an interrupt or isochronous endpoint into the tree of intervals. An interrupt endpoint goes where the least bandwidth is used
// among the places with its interval, or the next shorter one there is; an isochronous one always to place 0. k_usb_no_bandwidth if the frame
// would be too full; the tree is not changed then.
// @retail 0x40ed27
long __fastcall ohci_link_periodic_endpoint(s_host *host, s_endpoint *endpoint)
{
	byte index, last, end, i;
	word best;
	// the place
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
	if (endpoint->bandwidth + best > host->periodic_limit)
		return k_usb_no_bandwidth;
	// the bandwidth: here, `above` for all places below, and `below` upwards as long as this branch is the fuller one
	s_interval *interval = at(host->intervals, index);
	endpoint->interval_index = index;
	interval->own += endpoint->bandwidth;
	if (index == 0)
	{
		last = 1;
		i = 1;
	}
	else
	{
		i = last = index;
		i <<= 1;
		last = last * 2 + 1;
	}
	while (last <= k_interval_count)
	{
		for (byte j = i; j <= last; j++)
			at(host->intervals, j)->above += endpoint->bandwidth;
		i <<= 1;
		last = last * 2 + 1;
	}
	i = index;
	s_interval *tree = host->intervals;
	while (i > 1)
	{
		// volatile only for the compiler: retail reads the byte twice (docs/STEERED.md)
		byte beside = *(volatile byte *)&i ^ 1;
		s_interval *other = &host->intervals[beside];
		s_interval *one = &host->intervals[i];
		if (load(one) <= load(other))
			break;
		byte parent = i >> 1;
		tree[parent].below = (word)load(one);
		i = parent;
	}
	if (i == 1)
		host->intervals[0].below = load(&host->intervals[1]);
	// The lists. The first endpoint of a place gets the link to the next list above, a further one goes in front.
	if (interval->first == 0)
	{
		byte above = index;
		while (1)
		{
			above >>= 1;
			if (host->intervals[above].first != 0)
				break;
			if (above == 0)
				break;
		}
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

// Takes an endpoint out of the tree of intervals and gives its bandwidth back. It must be in it: the end of the search is not checked.
// @retail 0x40ef03
void __fastcall ohci_unlink_periodic_endpoint(s_host *host, s_endpoint *endpoint)
{
	byte first, last;
	s_endpoint *before = 0;
	word bandwidth = endpoint->bandwidth;
	byte index = endpoint->interval_index;
	byte place = endpoint->interval_index;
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
	// where the lists go on without it: at the next one here, else at the first one of the next list above
	dword address;
	s_endpoint *after = entry->next;
	if (after == 0)
	{
		interval->last = before;
		address = 0;
		if (index != 0)
		{
			last = index;
			while (1)
			{
				last >>= 1;
				if (at(host->intervals, last)->first != 0)
					break;
				if (last == 0)
					break;
			}
			after = at(host->intervals, last)->first;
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
	// the bandwidth, as in ohci_link_periodic_endpoint
	interval->own -= bandwidth;
	if (index == 0)
	{
		last = 1;
		first = 1;
	}
	else
	{
		first = last = index;
		first <<= 1;
		last = last * 2 + 1;
	}
	while (last <= k_interval_count)
	{
		for (byte i = first; i <= last; i++)
			at(host->intervals, i)->above -= endpoint->bandwidth;
		last <<= 1;
		first <<= 1;
		last++;
	}
	s_interval *tree = host->intervals;
	while (index > 1)
	{
		byte beside = index ^ 1;
		first = index >> 1;
		if ((tree[index].below + tree[index].own) <= (tree[beside].below + tree[beside].own))
		{
			if ((tree[beside].below + tree[beside].own) == tree[first].below)
				break;
			index = beside;
		}
		tree[first].below = (word)(tree[index].below + tree[index].own);
		index = first;
	}
	if (index == 1)
		host->intervals[0].below = load(&host->intervals[1]);
}
