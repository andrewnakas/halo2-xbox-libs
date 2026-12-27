// Start of the USB stack: what the drivers need, the controllers, the memory for the nodes.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern byte controller_count_484088;          // number of host controllers

__forceinline void raise(byte *most, byte value)
{
	if (value > *most)
		*most = value;
}

// keeps the four largest values of a field, sorted downwards, together with `count` new ones
#define INSERT(field) \
{ \
	i = 0; \
	left = count; \
	while (left && i < 4) \
	{ \
		if (list[i].field > need->field) \
			i++; \
		else \
		{ \
			for (dword j = 4; j > i; j--) \
				list[j].field = list[j - 1].field; \
			list[i++].field = need->field; \
			left--; \
		} \
	} \
}

__forceinline void *operator new[](unsigned int size, dword tag) { return allocate_at_start_40c1e9(size, tag); }

extern "C" void __stdcall enumeration_timer_40cf98(KDPC *, void *, void *, void *);

c_needs::c_needs(dword count, s_preallocation *in_types)
{
	type_count = count;
	types = in_types;
	node_count = 0;
	most_interfaces = 0;
	memset(normal, 0, sizeof(normal));
	memset(more, 0, sizeof(more));
	memset(other, 0, sizeof(other));
	memset(&pool, 0, sizeof(pool));
}

// Starts everything: the drivers say what they need, then the memory, the nodes and the host controller are set up.
void __stdcall start_usb_408c57(dword count, s_preallocation *types)
{
	c_needs needs(count, types);
	for (s_driver **driver = drivers_begin_4086d4; driver < drivers_end_4086ec; driver++)
		if (*driver != 0)
			(*driver)->start(&needs);
	needs.sum_needs_408f92();
	allocate_host_memory_40917e(&needs.pool);
	usb_nodes_484090.allocate_4090db(needs.node_count, needs.most_interfaces);
	controller_count_484088 = 0;
	find_controllers_40918a();
}

// Makes a controller with its root node and starts the hardware.
void __stdcall add_controller_408cd0(s_resources *resources, dword size)
{
	dword total = size + sizeof(s_controller);
	s_controller *controller = (s_controller *)allocate_at_start_40c1e9(total, 'DBSU');
	if (controller != 0)
	{
		memset(controller, 0, total);
		controller_count_484088++;
		controller->index = controller_count_484088;
		controller->root = usb_nodes_484090.take_node_40aff0();
		controller->root->type = NODE_ROOT;
		controller->root->child = 0x80;
		controller->root->parent = 0x80;
		controller->root->sibling = 0x80;
		controller->root->controller = controller;
		start_host_4091cc(HOST(controller), (byte)controller->index, resources);
	}
}

// How many devices of a public type the title asked for.
dword c_needs::preallocated_count_408d4d(void *type)
{
	if (types == 0)
		return 0;
	for (dword i = 0; i < type_count; i++)
		if (types[i].type == type)
			return types[i].count;
	return 0;
}

// True if the title gave no list of device types; the drivers then take their full numbers.
long c_needs::no_preallocation_408d84()
{
	return types == 0;
}

// Notes what a driver needs. A driver may call it several times; the four largest values of each kind are kept.
void c_needs::add_need_408d90(s_need *need)
{
	dword i, left;
	dword count = need->count;
	s_need *list;
	switch (need->type)
	{
	case 2:
		list = other;
		raise(&more[0].interfaces, need->interfaces);
		if (need->count > 4)
		{
			need->count -= 4;
			need->type = 1;
			add_need_408d90(need);
			need->count += 4;
			count -= 4;
			need->type = 2;
		}
		break;
	case 1:
		list = more;
		break;
	case 0:
		list = normal;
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
void c_needs::sum_needs_408f92()
{
	dword a = 0;
	dword b = 0;
	dword c = 0;

	node_count = 0x10;
	if (more_hubs_4086f0)
		node_count = 0x30;
	s_need *needs = normal;       // the three lists in one
	node_count += (needs[0].interfaces + needs[5].interfaces + needs[10].interfaces) * 4 + 3;
	raise(&most_interfaces, normal[0].interfaces);
	raise(&most_interfaces, other[0].interfaces);
	raise(&most_interfaces, more[0].interfaces);
	node_count += most_interfaces;
	for (dword i = 0; i < 4; i++)
	{
		c += normal[i].interrupt_endpoints + other[i].interrupt_endpoints + more[i].interrupt_endpoints;
		a += normal[i].control_endpoints + other[i].control_endpoints + more[i].control_endpoints;
		b += normal[i].bulk_endpoints + other[i].bulk_endpoints + more[i].bulk_endpoints;
		pool.isochronous_endpoints += normal[i].isochronous_endpoints;
		pool.isochronous_endpoints += other[i].isochronous_endpoints;
		pool.isochronous_endpoints += more[i].isochronous_endpoints;
	}
	if (more_hubs_4086f0)
	{
		c += 13;
		a += 13;
	}
	else
	{
		c += 5;
		a += 5;
	}
	a++;
	if (pool.control_descriptors < 13)
		pool.control_descriptors = 13;
	dword endpoints = a + b;
	pool.descriptors = endpoints + c * 3 + pool.bulk_descriptors + pool.control_descriptors;
	pool.endpoints = endpoints + c;
}

// Allocates the nodes and puts them all into the free list.
void c_nodes::allocate_4090db(dword node_count, dword field)
{
	busy = 0;
	free = 0;
	count = (byte)node_count;
	waiting = 0;
	current = 0;
	nodes = new('DBSU') c_node[count];
	most_interfaces = (byte)field;
	for (signed char i = 0; i < count - 1; i++)
		nodes[i].parent = i + 1;
	KeInitializeDpc(&dpc, enumeration_timer_40cf98, 0);
	KeInitializeTimerEx(&timer, (TIMER_TYPE)0);
}
