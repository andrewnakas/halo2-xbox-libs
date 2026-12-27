// Start of the USB stack: what the drivers need, the controllers, the memory for the nodes. Begin with usb_start, which calls the
// rest in order. The drivers answer it through c_needs::add_need.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern byte g_controller_count;          // number of host controllers

// Raises the largest number so far if the value is larger.
__forceinline void raise(byte *most, byte value)
{
	if (value > *most)
		*most = value;
}

#define k_needs_kept 4                    // so many of each kind; also the most devices in one of the lists

// What all hubs together need, for 14 of them or for 6, see usb_hub_start. How the numbers come about is not known: 13 and 5 are one
// less than the hubs.
#define k_nodes_with_more_hubs 0x30
#define k_nodes_with_few_hubs 0x10
#define k_endpoints_with_more_hubs 13
#define k_endpoints_with_few_hubs 5
#define k_control_descriptors_least 13
#define k_descriptors_per_interrupt_endpoint 3

// Puts `count` times the value of `need` between the four largest values of a field that are kept so far, sorted downwards. What
// falls out behind the fourth goes to the fifth place and is not used.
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

__forceinline void *operator new[](unsigned int size, dword tag) { return usb_allocate_at_start(size, tag); }

extern "C" void __stdcall usb_enumeration_timer(KDPC *, void *, void *, void *);

// Begins the count of what all device types together need; nothing is counted yet.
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

// Starts everything: the drivers say what they need, then the memory, the nodes and the host controller are set up.
// @retail 0x408c57
void __stdcall usb_start(dword count, s_preallocation *types)
{
	c_needs needs(count, types);
	for (s_driver **driver = g_drivers_begin; driver < g_drivers_end; driver++)
		if (*driver != 0)
			(*driver)->start(&needs);
	needs.sum_needs();
	ohci_allocate_memory(&needs.pool);
	g_usb_nodes.allocate(needs.node_count, needs.most_interfaces);
	g_controller_count = 0;
	ohci_find_controllers();
}

// Makes a controller with its root node and starts the hardware. Without memory it does nothing: there is no USB then.
// @retail 0x408cd0
void __stdcall usb_add_controller(s_resources *resources, dword size)
{
	dword total = size + sizeof(s_controller);
	s_controller *controller = (s_controller *)usb_allocate_at_start(total, 'DBSU');
	if (controller != 0)
	{
		memset(controller, 0, total);
		g_controller_count++;
		controller->index = g_controller_count;
		controller->root = g_usb_nodes.take_node();
		controller->root->type = k_node_root;
		controller->root->child = k_node_none;
		controller->root->parent = k_node_none;
		controller->root->sibling = k_node_none;
		controller->root->controller = controller;
		ohci_start(HOST(controller), (byte)controller->index, resources);
	}
}

// How many devices of a public type the title asked for; 0 if it did not name the type or gave no list.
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

// True if the title gave no list of device types; the drivers then take their full numbers.
// @retail 0x408d84
long c_needs::no_preallocation()
{
	return types == 0;
}

// Notes what a driver needs. A driver may call it several times; the four largest values of each kind are kept. If more than four
// devices may sit in both sockets, what is beyond four is added to both lists: right for eight, too few for five to seven.
// @retail 0x408d90
void c_needs::add_need(s_need *need)
{
	dword i, left;
	dword count = need->count;
	s_need *list;
	switch (need->type)
	{
	case k_need_two_sockets:
		list = two_sockets;
		raise(&one_socket[0].interfaces, need->interfaces);
		if (need->count > k_needs_kept)
		{
			need->count -= k_needs_kept;
			need->type = k_need_one_socket;
			add_need(need);
			need->count += k_needs_kept;
			count -= k_needs_kept;
			need->type = k_need_two_sockets;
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

// Adds up the needs of all drivers, and those of the hubs, to the numbers of nodes, endpoints and descriptors.
// @retail 0x408f92
void c_needs::sum_needs()
{
	dword control_endpoints = 0;
	dword bulk_endpoints = 0;
	dword interrupt_endpoints = 0;

	node_count = k_nodes_with_few_hubs;
	if (g_more_hubs)
		node_count = k_nodes_with_more_hubs;
	// The three lists as one array: for the compiler, which otherwise takes the numbers in another order.
	s_need *needs = at_port;
	node_count += (needs[0].interfaces + needs[k_needs_per_list].interfaces + needs[2 * k_needs_per_list].interfaces) * 4 + 3;
	raise(&most_interfaces, at_port[0].interfaces);
	raise(&most_interfaces, two_sockets[0].interfaces);
	raise(&most_interfaces, one_socket[0].interfaces);
	node_count += most_interfaces;
	for (dword i = 0; i < k_needs_kept; i++)
	{
		interrupt_endpoints += at_port[i].interrupt_endpoints + two_sockets[i].interrupt_endpoints + one_socket[i].interrupt_endpoints;
		control_endpoints += at_port[i].control_endpoints + two_sockets[i].control_endpoints + one_socket[i].control_endpoints;
		bulk_endpoints += at_port[i].bulk_endpoints + two_sockets[i].bulk_endpoints + one_socket[i].bulk_endpoints;
		pool.isochronous_endpoints += at_port[i].isochronous_endpoints;
		pool.isochronous_endpoints += two_sockets[i].isochronous_endpoints;
		pool.isochronous_endpoints += one_socket[i].isochronous_endpoints;
	}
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
	dword endpoints = control_endpoints + bulk_endpoints;
	pool.descriptors = endpoints + interrupt_endpoints * k_descriptors_per_interrupt_endpoint + pool.bulk_descriptors + pool.control_descriptors;
	pool.endpoints = endpoints + interrupt_endpoints;
}

// Allocates the nodes and puts them all into the free list.
// @retail 0x4090db
void c_nodes::allocate(dword node_count, dword max_interfaces)
{
	busy = 0;
	free = 0;
	count = (byte)node_count;
	waiting = 0;
	current = 0;
	nodes = new('DBSU') c_node[count];
	most_interfaces = (byte)max_interfaces;
	for (signed char i = 0; i < count - 1; i++)
		nodes[i].parent = i + 1;
	KeInitializeDpc(&dpc, usb_enumeration_timer, 0);
	KeInitializeTimerEx(&timer, NotificationTimer);
}
