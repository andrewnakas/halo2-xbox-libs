// Starts USB: adds up what all drivers need, allocates the memory for it and starts the host controller. Begin with usb_start,
// from which all comes: the drivers report their needs with c_needs::add_need, c_needs::sum_needs adds them up, and
// ohci_find_controllers calls usb_add_controller for the host controller of the console.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern byte g_controller_count;           // number of host controllers

// Raises `*most` to `value` if that is larger.
__forceinline void raise(byte *most, byte value)
{
	if (value > *most)
		*most = value;
}

// What the hubs need together, for up to 14 of them or for up to 6, see usb_hub_start. How the numbers were found does not show here;
// there is one endpoint of each kind less than there are hubs.
#define k_nodes_with_more_hubs 0x30
#define k_nodes_with_few_hubs 0x10
#define k_endpoints_with_more_hubs 13     // control endpoints, and as many interrupt endpoints
#define k_endpoints_with_few_hubs 5
#define k_nodes_extra 3                   // what they are for does not show either
#define k_control_descriptors_least 13
#define k_descriptors_per_interrupt_endpoint 3

// Inserts one field of `need` into the sorted list, `count` times, as long as it is among the four largest values. What is pushed
// out of the fourth place goes to the fifth, which does not count.
#define INSERT(field) \
{ \
	i = 0; \
	left = count; \
	while (left && i < k_needs_kept) \
	{ \
		if (list[i].field > need->field) \
			i++; \
		else \
		{ \
			for (dword j = k_needs_kept; j > i; j--) \
				list[j].field = list[j - 1].field; \
			list[i++].field = need->field; \
			left--; \
		} \
	} \
}

// For `new(tag) type[count]`: the memory comes from usb_allocate_at_start.
__forceinline void *operator new[](unsigned int size, dword tag) { return usb_allocate_at_start(size, tag); }

extern "C" void __stdcall usb_enumeration_timer(KDPC *, void *, void *, void *);    // usb_enumeration.cpp

// Begins with no needs at all. `in_types` is the title's list of `count` device types, or 0.
c_needs::c_needs(dword count, s_preallocation *in_types)
{
	type_count = count;
	types = in_types;
	node_count = 0;
	most_interfaces = 0;
	memset(at_port, 0, sizeof(at_port));
	memset(one_socket, 0, sizeof(one_socket));
	memset(two_sockets, 0, sizeof(two_sockets));
	memset(&pool, 0, sizeof(pool));
}

// Starts USB. `types` lists `count` device types, each with the number of devices that the title wants. Without a list (0) the
// drivers get memory for as many devices as the console can have.
// @retail 0x408c57
void __stdcall usb_start(dword count, s_preallocation *types)
{
	c_needs needs(count, types);
	for (s_driver **driver = g_drivers_begin; driver < g_drivers_end; driver++)
		if (*driver != 0)
			(*driver)->start(&needs);     // reports its needs with add_need; sum_needs knows those of the hubs
	needs.sum_needs();
	ohci_allocate_memory(&needs.pool);
	g_usb_nodes.allocate(needs.node_count, needs.most_interfaces);
	g_controller_count = 0;
	ohci_find_controllers();
}

// Makes the record of a host controller, with `size` bytes after it for its s_host, and the node of its root hub, and starts
// the hardware. If there is no memory it does nothing, and the console has no USB.
// @retail 0x408cd0
void __stdcall usb_add_controller(s_resources *resources, dword size)
{
	dword total = size + sizeof(s_controller);
	s_controller *controller = (s_controller *)usb_allocate_at_start(total, k_pool_tag_usb);
	if (controller != 0)
	{
		memset(controller, 0, total);
		g_controller_count++;
		controller->index = g_controller_count;
		controller->root = g_usb_nodes.take_node();
		controller->root->type = k_node_root;
		controller->root->child = k_node_none;     // this and the next two: take_node has done that already
		controller->root->parent = k_node_none;
		controller->root->sibling = k_node_none;
		controller->root->controller = controller;
		ohci_start(HOST(controller), (byte)controller->index, resources);
	}
}

// Returns how many devices of a type the title wants; 0 if the type is not in its list or if there is no list.
// @retail 0x408d4d
dword c_needs::preallocated_count(void *type)
{
	if (types == 0)
		return 0;
	for (dword i = 0; i < type_count; i++)
		if (types[i].type == type)
			return types[i].count;
	return 0;
}

// Returns 1 if the title gave no list of device types, else 0. Without a list the drivers prepare for as many devices as the
// console can have.
// @retail 0x408d84
long c_needs::no_preallocation()
{
	return types == 0;
}

// Adds what a driver needs for one kind of device. A driver may call this several times. The list for the place of the devices
// keeps the four largest counts for each type of endpoint and the largest number of interfaces; the pool keeps the largest count
// of each kind of descriptor. Four are enough because each list stands for four places, one at each port of the console. If more
// than four devices can sit in both sockets, four of them should count for one socket and the rest for the other. As in the
// original this goes wrong for five to seven devices: `one_socket` and `two_sockets` both get only the number above four, so that
// five devices get the room of two, six that of four and seven that of six.
// @retail 0x408d90
void c_needs::add_need(s_need *need)
{
	dword i, left;
	dword count = need->count;
	s_need *list;
	switch (need->place)
	{
	case k_need_two_sockets:
		list = two_sockets;
		raise(&one_socket[0].interfaces, need->interfaces);
		if (need->count > k_needs_kept)
		{
			need->count -= k_needs_kept;
			need->place = k_need_one_socket;
			add_need(need);
			need->count += k_needs_kept;
			count -= k_needs_kept;
			need->place = k_need_two_sockets;
		}
		break;
	case k_need_one_socket:
		list = one_socket;
		break;
	case k_need_at_port:
		list = at_port;
		break;
	}
	raise(&list[0].interfaces, need->interfaces);
	INSERT(control_endpoints)
	INSERT(bulk_endpoints)
	INSERT(interrupt_endpoints)
	INSERT(isochronous_endpoints)
	raise(&pool.control_descriptors, need->control_descriptors);
	raise(&pool.bulk_descriptors, need->bulk_descriptors);
	raise(&pool.isochronous_descriptors, need->isochronous_descriptors);
}

// Adds up the needs of all drivers and of the hubs: the numbers of nodes, endpoints and descriptors.
// @retail 0x408f92
void c_needs::sum_needs()
{
	dword control_endpoints = 0;
	dword bulk_endpoints = 0;
	dword interrupt_endpoints = 0;

	node_count = k_nodes_with_few_hubs;
	if (g_more_hubs)
		node_count = k_nodes_with_more_hubs;
	// a node for each interface in each place, and once more as many as one device can have
	node_count += at_port[0].interfaces * k_needs_kept;
	node_count += two_sockets[0].interfaces * k_needs_kept;
	node_count += one_socket[0].interfaces * k_needs_kept;
	node_count += k_nodes_extra;
	raise(&most_interfaces, at_port[0].interfaces);
	raise(&most_interfaces, two_sockets[0].interfaces);
	raise(&most_interfaces, one_socket[0].interfaces);
	node_count += most_interfaces;
	// the endpoints for the devices in all places
	for (dword i = 0; i < k_needs_kept; i++)
	{
		interrupt_endpoints += at_port[i].interrupt_endpoints + two_sockets[i].interrupt_endpoints + one_socket[i].interrupt_endpoints;
		control_endpoints += at_port[i].control_endpoints + two_sockets[i].control_endpoints + one_socket[i].control_endpoints;
		bulk_endpoints += at_port[i].bulk_endpoints + two_sockets[i].bulk_endpoints + one_socket[i].bulk_endpoints;
		pool.isochronous_endpoints += at_port[i].isochronous_endpoints;
		pool.isochronous_endpoints += two_sockets[i].isochronous_endpoints;
		pool.isochronous_endpoints += one_socket[i].isochronous_endpoints;
	}
	// those of the hubs, and a control endpoint for the enumeration
	if (g_more_hubs)
	{
		interrupt_endpoints += k_endpoints_with_more_hubs;
		control_endpoints += k_endpoints_with_more_hubs;
	}
	else
	{
		interrupt_endpoints += k_endpoints_with_few_hubs;
		control_endpoints += k_endpoints_with_few_hubs;
	}
	control_endpoints++;
	if (pool.control_descriptors < k_control_descriptors_least)
		pool.control_descriptors = k_control_descriptors_least;
	// Descriptors: one for each control and bulk endpoint, to mark the end of its queue, three for each interrupt endpoint, and those of
	// the largest requests.
	dword endpoints = control_endpoints + bulk_endpoints;
	pool.descriptors = endpoints + interrupt_endpoints * k_descriptors_per_interrupt_endpoint + pool.bulk_descriptors + pool.control_descriptors;
	pool.endpoints = endpoints + interrupt_endpoints;
}

// Allocates the nodes, links them all into the free list and sets up the timer of the enumeration. It does not check whether
// there was memory.
// @retail 0x4090db
void c_nodes::allocate(dword node_count, dword max_interfaces)
{
	busy = 0;
	first_free = 0;
	count = (byte)node_count;
	waiting = 0;
	current = 0;
	nodes = new(k_pool_tag_usb) c_node[count];
	most_interfaces = (byte)max_interfaces;
	for (signed char i = 0; i < count - 1; i++)
		nodes[i].next_free = i + 1;
	KeInitializeDpc(&dpc, usb_enumeration_timer, 0);
	KeInitializeTimerEx(&timer, NotificationTimer);
}
