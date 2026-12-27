// Host controller: the lists of endpoints, and the bandwidth of those that are polled.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

__forceinline s_interval *at(s_interval *intervals, byte index)
{
	return &intervals[index];
}

__forceinline long load(s_interval *interval)
{
	return interval->below + interval->own;
}

// how many bytes of a descriptor were transferred
__forceinline long transferred(s_transfer_descriptor *descriptor)
{
	if (descriptor->buffer != 0)
	{
		long from = descriptor->buffer & 0xfff;
		long to = descriptor->end & 0xfff;
		long count;
		if (to >= from)
			count = descriptor->length - to + from;
		else
			count = descriptor->length - to + from - 0x1000;
		return count - 1;
	}
	return descriptor->length;
}

__forceinline void unlock_pages(s_isochronous_descriptor *descriptor)
{
	MmLockUnlockPhysicalPage(descriptor->buffer, 1);
	if ((descriptor->buffer ^ descriptor->end) & 0xfffff000)
		MmLockUnlockPhysicalPage(descriptor->end, 1);
}

// Puts a control or bulk endpoint at the head of its list.
// @retail 0x40ec0d
void __fastcall ohci_link_endpoint(s_host *host, s_endpoint *endpoint)
{
	s_endpoint **list;
	volatile dword *head;
	if (endpoint->type == ENDPOINT_CONTROL)
	{
		list = &host->control_list;
		head = &host->registers->control_head;
	}
	else
	{
		list = &host->bulk_list;
		head = &host->registers->bulk_head;
	}
	endpoint->next = *list;
	*list = endpoint;
	if (endpoint->next == 0)
		endpoint->next_address = 0;
	else
		endpoint->next_address = endpoint->next->address;
	*head = endpoint->address;
}

// Takes a control or bulk endpoint out of its list.
// @retail 0x40ec4a
void __fastcall ohci_unlink_endpoint(s_host *host, s_endpoint *endpoint)
{
	s_endpoint **list;
	volatile dword *head;
	if (endpoint->type == ENDPOINT_CONTROL)
	{
		list = &host->control_list;
		head = &host->registers->control_head;
	}
	else
	{
		list = &host->bulk_list;
		head = &host->registers->bulk_head;
	}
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

// Makes the lists of all longer intervals below `index` go on at `address`.
// @retail 0x40ecb0
void __fastcall ohci_link_interval(s_host *host, dword address, byte index)
{
	if (index >= 32)
		host->shared->periodic[ohci_reverse_bits(5, index - 32)] = address;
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
			if (below == 0)
				break;
		}
	}
}

// Gives an interrupt or isochronous endpoint its place in the tree of intervals, where the least bandwidth is used.
// @retail 0x40ed27
long __fastcall ohci_link_periodic_endpoint(s_host *host, s_endpoint *endpoint)
{
	byte index, last, end, i;
	word best;
	if (endpoint->type == ENDPOINT_INTERRUPT)
	{
		s_interval *tree = host->intervals;
		byte size;
		for (size = 32; size > endpoint->interval; size >>= 1)
			;
		best = 12000;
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
		return USB_NO_BANDWIDTH;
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
	while (last <= 64)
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

// Takes an endpoint out of the tree of intervals and gives its bandwidth back.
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
	while (last <= 64)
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
