// Routes: which router a packet for an address goes to. Begin with route_add, which keeps the list sorted, and route_find, which
// takes the first one that fits.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "atomic_numbers.h"

// Finds the first route that fits an address and adds a reference to it, which route_release takes back. Returns 0 if there is
// none, and always for the address 0. The last answer is remembered.
// @retail 0x3d108e
s_route *c_stack::route_find(s_ip_address destination)
{
	if (destination.value == 0)
		return 0;
	if (destination.value == cached_destination)
	{
		if (cached_route != 0)
			increment(&cached_route->references);
		return cached_route;
	}
	s_route *result = 0;
	for (s_route *route = (s_route *)routes.Flink; route != (s_route *)&routes; route = route->next)
		if ((route->mask & destination.value) == route->destination)
		{
			result = route;
			increment(&route->references);
			break;
		}
	cached_route = result;
	cached_destination = destination.value;
	return result;
}

// Adds or replaces a route: packets for `destination` go to `gateway`, or for a k_route_direct straight to the machine. The list
// is sorted: the longest mask first, then the lowest metric. Does nothing if one of the addresses or the mask is not good, or
// there is no memory.
// @retail 0x3d1114
void c_stack::route_add(s_ip_address destination, s_ip_address mask, s_ip_address gateway, word flags, word metric)
{
	// are the numbers good?
	destination.value &= mask.value;
	if (!destination.is_host() && !(flags & k_route_default))
		return;
	if (!gateway.is_host())
		return;
	dword hosts = ~_byteswap_ulong(mask.value);
	if (hosts & (hosts + 1))
		return;
	// a route for the same addresses is used again, else there is a new one. Default routes, whose mask is 0, are the same only if
	// their gateway is, too: there may be one for each router
	s_route *route;
	s_route *next;
	for (route = (s_route *)routes.Flink; route != (s_route *)&routes; route = next)
	{
		next = route->next;
		if (route->destination == destination.value && route->mask == mask.value && (mask.value != 0 || route->gateway == gateway.value))
		{
			LINK_REMOVE((LIST_ENTRY *)route);
			goto found;
		}
	}
	route = (s_route *)heap_allocate_zero(sizeof(s_route), k_route_tag);
	if (route == 0)
		return;
	route->references = 1;
found:
	cached_destination = 0;
	cached_route = 0;
	route->flags = flags;
	route->metric = metric;
	route->destination = destination.value;
	route->mask = mask.value;
	route->gateway = gateway.value;
	// put it into its place in the list
	s_route *place;
	for (place = (s_route *)routes.Flink; place != (s_route *)&routes; place = next)
	{
		next = place->next;
		if (mask.value > place->mask || (mask.value == place->mask && metric < place->metric))
			break;
	}
	route->next = place;          // in front of `place`
	route->previous = place->previous;
	place->previous->next = route;
	place->previous = route;
}

// Takes a route out of the list. Sockets that still keep it see that by its flag (k_route_removed).
// @retail 0x3d1063
void c_stack::route_remove(s_route *route)
{
	cached_destination = 0;
	cached_route = 0;
	LINK_REMOVE((LIST_ENTRY *)route);
	route->flags |= k_route_removed;
	route_release(route);
}

// Walks the routing table and removes each entry with route_remove.
// @retail 0x3d1fe7
void c_stack::route_remove_all()
{
	s_route *route = (s_route *)routes.Flink;
	if (route == 0)
		return;
	while (route != (s_route *)&routes)
	{
		s_route *next = route->next;
		route_remove(route);
		route = next;
	}
}

// Adds a route for one address because the router `source` says that `gateway` is better for it. Only the router that we use for
// the address can say so, and only for a router on our own network. The reference that route_find gives is taken back if it is
// not that router. As in the original it is not taken back otherwise, even if route_add makes no new route, so that the memory of the
// route used so far is not freed when that one is removed.
// @retail 0x3d120e
void c_stack::route_redirect(s_ip_address destination, s_ip_address source, s_ip_address gateway)
{
	if (!destination.is_host())
		return;
	if (!gateway.is_host())
		return;
	dword own = address.value;
	if ((mask & own) != (mask & gateway.value))
		return;
	s_route *route = route_find(destination);
	if (route == 0)
		return;
	if (route->gateway != source.value)
	{
		route_release(route);
		return;
	}
	route_add(destination, k_mask_one_address, gateway, k_route_redirect, 1);
}

// Gives back a reference to a route; the last one frees it.
// @retail 0x3d0a69
void c_stack::route_release(s_route *route)
{
	if (decrement(&route->references) == 0)
		heap_free(route);
}
