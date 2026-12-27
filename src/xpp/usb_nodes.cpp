// The tree of hubs, devices and interfaces, and the way of their requests to the host controller. Begin with c_node::send_request:
// all requests of the drivers pass it. c_node::device_connected is where a new device enters, and set_slot works out for the drivers
// at which port of the console it sits. usb_allocate_at_start gives the memory for everything that is made once.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define TRANSFER_ERRORS \
	case k_usb_condition: case k_usb_condition | 1: case k_usb_condition | 2: case k_usb_condition | 3: case k_usb_halted: \
	case k_usb_condition | 5: case k_usb_condition | 6: case k_usb_condition | 7: case k_usb_condition | 8: case k_usb_condition | 9: \
	case k_usb_condition | 10: case k_usb_condition | 11: case k_usb_condition | 12: case k_usb_condition | 13: case k_usb_condition | 14

__forceinline long is_built_in_hub(c_node *node) { return node->type == k_node_hub && (node->port & k_node_port) == 1; }

// The end of the first page of memory, where the start-up code lies.
#define k_start_page_end 0x80001000

extern dword g_start_page_left;         // what is left of the page the initialisation may use

// A new node is free and stands in no tree.
c_node::c_node()
{
	type = k_node_free;
	parent = k_node_none;
	child = k_node_none;
	sibling = k_node_none;
}

// Takes a node from the free list. It does not notice an empty list: sum_needs has to count enough of them.
// @retail 0x40aff0
c_node *c_nodes::take_node()
{
	byte index = free;
	free = nodes[index].parent;
	nodes[index].parent = k_node_none;
	nodes[index].child = k_node_none;
	nodes[index].sibling = k_node_none;
	nodes[index].extension = 0;
	nodes[index].type_index = k_type_index_none;
	return &nodes[index];
}

// Calls the callback of a request, if it has one.
// @retail 0x40b040
void __stdcall usb_finish_request(s_request *request)
{
	if (request->done != 0)
		request->done(request, request->context);
}

// How much of a frame a packet takes, in bit times; low speed devices need eight times as much. Only isochronous and interrupt
// packets count, the others give 0: they get what is left of a frame.
// @retail 0x40b054
word __stdcall usb_bus_time(word size, byte kind, byte low_speed)
{
	dword overheads[4] = { 0, 9, 0, 13 };
	dword overhead = overheads[kind];
	dword time = (size + overhead) * 56 / 6;
	if (overhead == 0)
		time = 0;
	if (low_speed)
		time *= 8;
	return time;
}

// The driver for a device class or an interface class; 0 if there is none. The low byte of `kind` is DRIVER_OF_..., the next one the
// class.
// @retail 0x40b09d
s_driver *__stdcall usb_find_driver(dword kind)
{
	for (s_driver **driver = g_drivers_begin; driver < g_drivers_end; driver++)
		if (*driver != 0 && HIBYTE(kind) == (*driver)->class_code && LOBYTE(kind) == (*driver)->kind)
			return *driver;
	return 0;
}

// Cancels a request, see ohci_cancel_request.
// @retail 0x40b117
void c_node::cancel_request(s_request *request)
{
	ohci_cancel_request(HOST(controller), request);
}

// The driver's own pointer.
// @retail 0x40b12a
void *c_node::get_extension()
{
	return extension;
}

// Sets the driver's own pointer and returns the old one.
// @retail 0x40b12e
void *c_node::set_extension(void *in_extension)
{
	void *old = extension;
	extension = in_extension;
	return old;
}

// The number of the interface; nodes of interfaces keep it in the field `child`.
// @retail 0x40b13b
byte c_node::interface_number()
{
	return child;
}

// Sets which public type of the driver this device belongs to.
// @retail 0x40b13f
void c_node::set_type_index(byte value)
{
	type_index = value;
}

// The Win32 error code for the status of a request: 0 if all is well, ERROR_IO_PENDING if it is not over yet.
// @retail 0x40b149
long __stdcall usb_win32_error(long status)
{
	switch (status)
	{
	TRANSFER_ERRORS:
	case k_usb_condition | 0x10:
	case k_usb_wrong_length:
		return ERROR_IO_DEVICE;
	case k_usb_no_bandwidth:
		return ERROR_NO_SYSTEM_RESOURCES;
	case k_usb_no_memory:
		return ERROR_OUTOFMEMORY;
	case k_usb_cancelled:
		return ERROR_CANCELLED;
	default:
		return ERROR_GEN_FAILURE;
	case k_usb_pending:
		return ERROR_IO_PENDING;
	case 0:
		return 0;
	}
}

// The kernel's status code for the status of a request: 0 if all is well, STATUS_PENDING if it is not over yet.
// @retail 0x40b1b7
long __stdcall usb_nt_status(long status)
{
	switch (status)
	{
	TRANSFER_ERRORS:
	case k_usb_condition | 0x10:
	case k_usb_wrong_length:
		return STATUS_IO_DEVICE_ERROR;
	case k_usb_no_bandwidth:
	case k_usb_no_memory:
		return STATUS_INSUFFICIENT_RESOURCES;
	case k_usb_cancelled:
		return STATUS_CANCELLED;
	default:
		return STATUS_UNSUCCESSFUL;
	case k_usb_pending:
		return STATUS_PENDING;
	case 0:
		return 0;
	}
}

// The descriptor of the interface that is being attached; only for its driver, and only until the driver calls attach_done.
// @retail 0x40b223
void *c_node::get_interface_descriptor()
{
	return g_usb_nodes.interface_descriptor;
}

// The endpoint descriptor of the interface that is being attached, by type and direction; `skip` leaves out the first ones. 0 if there
// is none before the next interface begins. Control endpoints are not found.
// @retail 0x40b229
void *c_node::find_endpoint(byte in_type, byte in, byte skip)
{
	s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)g_usb_nodes.interface_descriptor;
	byte *end = g_usb_nodes.configuration + g_usb_nodes.header.total_length;
	s_endpoint_descriptor *result = 0;
	do
	{
		if (descriptor->length == 0)
			break;
		descriptor = (s_endpoint_descriptor *)((byte *)descriptor + descriptor->length);
		if ((byte *)descriptor >= end)
			break;
		if (descriptor->type == k_descriptor_endpoint && (descriptor->attributes & k_endpoint_type_mask) == in_type && in_type != k_endpoint_control
			&& !(descriptor->address & k_endpoint_in) == !in && skip-- == 0)
		{
			result = descriptor;
			break;
		}
	} while (descriptor->type != k_descriptor_interface);
	return result;
}

// Where the device sits, see k_slot_second_socket.
// @retail 0x40b29f
dword c_node::get_slot()
{
	return slot;
}

// Opens the control endpoint. The interfaces of one device share it: if another one has it open already, the request is finished at
// once. If it cannot be opened, the node stays without one.
// @retail 0x40b2a3
long c_node::open_control_endpoint(s_request *request)
{
	c_node *device = 0;
	if (type == k_node_interface)
	{
		device = get_parent();
		if (device->endpoint != 0)
		{
			endpoint = device->endpoint;
			request->status = 0;
			usb_finish_request(request);
			return 0;
		}
	}
	request->open.address = address;
	request->open.number = 0;
	request->open.type = k_endpoint_control;
	request->open.packet_size = packet_size;
	request->open.low_speed = port >> 7;
	request->open.toggle = 0;
	request->function = k_usb_open;
	long result = ohci_dispatch_request(HOST(controller), request);
	if (SUCCEEDED(result))
	{
		endpoint = request->endpoint;
		if (device != 0)
			device->endpoint = request->endpoint;
	}
	request->endpoint = 0;
	return result;
}

// Closes the control endpoint, unless another interface of the device still uses it.
// @retail 0x40b329
long c_node::close_control_endpoint(s_request *request)
{
	void *old = endpoint;
	endpoint = 0;
	if (type == k_node_interface)
	{
		for (c_node *node = get_parent()->get_child(); node != 0; node = node->get_sibling())
		{
			if (node->endpoint == old)
			{
				request->status = 0;
				usb_finish_request(request);
				return 0;
			}
		}
		get_parent()->endpoint = 0;
	}
	request->function = k_usb_close;
	request->endpoint = old;
	request->close.next = 0;
	return ohci_dispatch_request(HOST(controller), request);
}

// The node behind a port; 0 if there is none.
// @retail 0x40b395
c_node *c_node::find_child(byte in_port)
{
	c_node *node = get_child();
	while (node != 0 && (node->port & ~k_node_low_speed) != (in_port & ~k_node_low_speed))
		node = node->get_sibling();
	return node;
}

// Puts a node at the end of the children.
// @retail 0x40b3c6
void c_node::add_child(c_node *node)
{
	byte index = node - g_usb_nodes.nodes;
	node->sibling = k_node_none;
	node->parent = this - g_usb_nodes.nodes;
	c_node *last = get_child();
	if (last == 0)
		child = index;
	else
	{
		while (last->sibling != k_node_none)
			last = last->get_sibling();
		last->sibling = index;
	}
}

// Takes a node out of the tree; false if it was the only child.
// @retail 0x40b40e
byte c_node::remove_child(c_node *node)
{
	c_node *before = get_child();
	byte more = 1;
	if (before == node)
	{
		child = node->sibling;
		if (child == k_node_none)
			more = 0;
	}
	else
	{
		while (before != 0)
		{
			if (before->get_sibling() == node)
				break;
			before = before->get_sibling();
		}
		if (before != 0)
			before->sibling = node->sibling;
	}
	node->sibling = k_node_none;
	node->parent = k_node_none;
	return more;
}

// Works out the slot from the ports on the way: 0..3 for the port of the console (ports 3, 4, 1, 2 of the root in this order),
// k_slot_second_socket more for what sits in the third port of the hub there. k_slot_none = not a place for devices: port 5 or higher of the
// console or of that hub, or a hub too deep down. path[0] is the root, path[depth] the device.
// @retail 0x40b46a
void c_node::find_slot(c_node **path, dword depth)
{
	slot = (path[1]->port & k_node_port) - 1;
	if ((long)slot >= 4)
	{
		slot = k_slot_none;
		return;
	}
	slot ^= 2;
	if (path[depth]->type == k_node_hub)
	{
		if (depth != 1 && !(g_more_hubs && depth == 2))
			slot = k_slot_none;
	}
	else if (depth > 1)
	{
		dword number = (path[2]->port & k_node_port) - 1;
		if (number > 3)
			slot = k_slot_none;
		else if (number == 2)
			slot += k_slot_second_socket;
	}
}

// Fills in address and speed and hands a request to the host controller. Returns its status. If the request may come later and has no
// callback, this waits until it is over. A callback is called in any case, also after a failure, and perhaps before this returns.
// @retail 0x40b4df
long c_node::send_request(s_request *request)
{
	KEVENT event;
	byte wait = 0;
	long result;

	if ((request->function & k_usb_may_come_later) && request->done == 0)
	{
		wait = 1;
		INIT_EVENT(&event, NotificationEvent, 0);
		request->done = input_set_event_when_done;
		request->context = &event;
	}
	switch (request->function)
	{
	case k_usb_close_control:
		result = close_control_endpoint(request);
		break;
	case k_usb_open_control:
		result = open_control_endpoint(request);
		break;
	case k_usb_close:
		request->open.toggle = &toggle;
		goto send;
	case k_usb_control:
		if (request->endpoint == 0)
			request->endpoint = endpoint;
		if (request->setup.request == k_set_configuration)
			toggle = 0;           // all endpoints begin again with DATA0
		goto send;
	case k_usb_open_isochronous:
		request->open.address = address;
		goto send;
	case k_usb_open:
		request->open.address = address;
		request->open.toggle = &toggle;
		request->open.low_speed = port >> 7;
	default:
send:
		result = ohci_dispatch_request(HOST(controller), request);
		break;
	}
	if (wait)
	{
		if (IS_PENDING(result))
		{
			KeWaitForSingleObject(&event, Executive, KernelMode, 0, 0);
			result = request->status;
		}
		request->done = 0;
		request->context = 0;
	}
	return result;
}

// Works out the slot on hardware with a built-in hub in the first port: as find_slot, but without that hub, so that its ports count as
// the console's. The hub itself gets slot 0; what sits at the other ports of the root gets k_slot_none.
// @retail 0x40b5c9
void c_node::find_slot_behind_hub(c_node **path, dword depth)
{
	if (!is_built_in_hub(path[1]))
		slot = k_slot_none;
	else if (depth == 1)
		slot = 0;
	else
	{
		path[1] = path[0];
		find_slot(path + 1, depth - 1);
	}
}

// Finds the way from the root to this node, and from that its slot.
// @retail 0x40b60b
void c_node::set_slot()
{
	c_node *path[6];
	dword i = 5;
	path[i] = this;
	do
	{
		i--;
		path[i] = path[i + 1]->get_parent();
	} while (path[i]->type != k_node_root);

	dword depth = 5 - i;
	c_node **start = &path[i];
	if (XboxHardwareInfo.Flags & k_hardware_built_in_hub)
		find_slot_behind_hub(start, depth);
	else
		find_slot(start, depth);
}

// Memory that is never freed: from the rest of the page of the start-up code, or from the pool if that is too small; then 0 if there is
// none. It is not cleared.
// @retail 0x40c1e9
void *__stdcall usb_allocate_at_start(dword size, dword tag)
{
	dword needed = (size + 3) & ~3;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	void *result;
	if (g_start_page_left >= needed)
	{
		result = (void *)(k_start_page_end - g_start_page_left);
		g_start_page_left -= needed;
		KfLowerIrql(irql);
		memset(result, 0xcc, needed);
	}
	else
	{
		KfLowerIrql(irql);
		result = ExAllocatePoolWithTag(size, tag);
	}
	return result;
}

// Puts a node back into the free list.
// @retail 0x40c263
void c_nodes::free_node(c_node *node)
{
	byte index = node - nodes;
	nodes[index].type = k_node_free;
	nodes[index].parent = free;
	free = index;
}

// A device was connected to a port: enumerates it, or puts it into the queue if another one is being enumerated. `retries_left` is how
// often it may be tried again after a failure. A new device gets USB_SETTLE_TIME first.
// @retail 0x40c295
void c_node::device_connected(byte in_port, byte retries_left)
{
	c_node *node = g_usb_nodes.take_node();
	if (node != 0)
	{
		node->type = k_node_waiting;
		node->port = in_port;
		node->next = 0;
		node->controller = controller;
		add_child(node);
		if (g_usb_nodes.busy)
		{
			node->address = retries_left;     // it has no address yet; usb_enumerate_next reads this
			KeQuerySystemTime(&node->time);
			node->time.QuadPart += USB_SETTLE_TIME;
			node->next = 0;
			if (g_usb_nodes.waiting == 0)
				g_usb_nodes.waiting = node;
			else
			{
				c_node *last = g_usb_nodes.waiting;
				while (last->next != 0)
					last = last->next;
				last->next = node;
			}
		}
		else
		{
			node->type = k_node_current;
			g_usb_nodes.tries = retries_left;
			g_usb_nodes.busy = 1;
			g_usb_nodes.removed = 0;
			g_usb_nodes.current = node;
			g_usb_nodes.state = k_stage_settle;
			node->address = 0;
			g_usb_nodes.timer_state = k_enumeration_timer_settle;
			start_timer(&g_usb_nodes.timer, -USB_SETTLE_TIME, &g_usb_nodes.dpc);
		}
	}
}
