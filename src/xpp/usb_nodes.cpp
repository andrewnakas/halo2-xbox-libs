// The tree of hubs, devices and interfaces, and the dispatch of their requests.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define TRANSFER_ERRORS \
	case 0xc0000000: case 0xc0000001: case 0xc0000002: case 0xc0000003: case 0xc0000004: \
	case 0xc0000005: case 0xc0000006: case 0xc0000007: case 0xc0000008: case 0xc0000009: \
	case 0xc000000a: case 0xc000000b: case 0xc000000c: case 0xc000000d: case 0xc000000e

__forceinline long is_built_in_hub(c_node *node) { return node->type == NODE_HUB && (node->port & 0x7f) == 1; }

extern dword start_page_left_408864;         // what is left of the page the initialisation may use

c_node::c_node()
{
	type = NODE_FREE;
	parent = 0x80;
	child = 0x80;
	sibling = 0x80;
}

// Takes a node from the free list.
c_node *c_nodes::take_node_40aff0()
{
	byte index = free;
	free = nodes[index].parent;
	nodes[index].parent = 0x80;
	nodes[index].child = 0x80;
	nodes[index].sibling = 0x80;
	nodes[index].extension = 0;
	nodes[index].type_index = 0xff;
	return &nodes[index];
}

// Calls the callback of a request.
void __stdcall finish_request_40b040(s_request *request)
{
	if (request->done != 0)
		request->done(request, request->context);
}

// How much of a frame a packet takes, in bit times; low speed devices need eight times as much.
word __stdcall bus_time_40b054(word size, byte kind, byte low_speed)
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

// The driver for a device class or an interface class.
s_driver *__stdcall find_driver_40b09d(dword kind)
{
	for (s_driver **driver = drivers_begin_4086d4; driver < drivers_end_4086ec; driver++)
		if (*driver != 0 && HIBYTE(kind) == (*driver)->class_code && LOBYTE(kind) == (*driver)->kind)
			return *driver;
	return 0;
}

void c_node::cancel_request_40b117(s_request *request)
{
	cancel_host_request_40daa1(HOST(controller), request);
}

void *c_node::get_extension_40b12a()
{
	return extension;
}

// Sets the driver's own pointer and returns the old one.
void *c_node::set_extension_40b12e(void *in_extension)
{
	void *old = extension;
	extension = in_extension;
	return old;
}

// The number of the interface; nodes of interfaces keep it in the field `child`.
byte c_node::interface_number_40b13b()
{
	return child;
}

// Sets which public type of the driver this device belongs to.
void c_node::set_type_index_40b13f(byte value)
{
	type_index = value;
}

// The Win32 error code for the status of a request.
long __stdcall win32_error_40b149(long status)
{
	switch (status)
	{
	TRANSFER_ERRORS:
	case 0xc0000010:
	case USB_WRONG_LENGTH:
		return ERROR_IO_DEVICE;
	case USB_NO_BANDWIDTH:
		return ERROR_NO_SYSTEM_RESOURCES;
	case USB_NO_MEMORY:
		return ERROR_OUTOFMEMORY;
	case 0xc000000f:
		return ERROR_CANCELLED;
	default:
		return ERROR_GEN_FAILURE;
	case USB_PENDING:
		return ERROR_IO_PENDING;
	case 0:
		return 0;
	}
}

// The kernel's status code for the status of a request.
long __stdcall nt_status_40b1b7(long status)
{
	switch (status)
	{
	TRANSFER_ERRORS:
	case 0xc0000010:
	case USB_WRONG_LENGTH:
		return STATUS_IO_DEVICE_ERROR;
	case USB_NO_BANDWIDTH:
	case USB_NO_MEMORY:
		return STATUS_INSUFFICIENT_RESOURCES;
	case 0xc000000f:
		return STATUS_CANCELLED;
	default:
		return STATUS_UNSUCCESSFUL;
	case USB_PENDING:
		return STATUS_PENDING;
	case 0:
		return 0;
	}
}

void *c_node::get_interface_descriptor_40b223()
{
	return usb_nodes_484090.interface_descriptor;
}

// The endpoint descriptor of the current interface with this type and direction; `skip` leaves out the first ones.
void *c_node::find_endpoint_40b229(byte in_type, byte in, byte skip)
{
	s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)usb_nodes_484090.interface_descriptor;
	byte *end = usb_nodes_484090.configuration + *(word *)(usb_nodes_484090.configuration + 2);
	s_endpoint_descriptor *result = 0;
	do
	{
		if (descriptor->length == 0)
			break;
		descriptor = (s_endpoint_descriptor *)((byte *)descriptor + descriptor->length);
		if ((byte *)descriptor >= end)
			break;
		if (descriptor->type == 5 && (descriptor->attributes & 3) == in_type && in_type != 0
			&& !(descriptor->address & 0x80) == !in && skip-- == 0)
		{
			result = descriptor;
			break;
		}
	} while (descriptor->type != 4);
	return result;
}

dword c_node::get_slot_40b29f()
{
	return slot;
}

// Opens the control endpoint. The interfaces of one device share it.
long c_node::open_control_endpoint_40b2a3(s_request *request)
{
	c_node *device = 0;
	if (type == NODE_INTERFACE)
	{
		device = get_parent_40b0d2();
		if (device->endpoint != 0)
		{
			endpoint = device->endpoint;
			request->status = 0;
			finish_request_40b040(request);
			return 0;
		}
	}
	request->open.address = address;
	request->open.number = 0;
	request->open.type = 0;
	request->open.packet_size = packet_size;
	request->open.low_speed = port >> 7;
	request->open.toggle = 0;
	request->function = USB_OPEN;
	long result = dispatch_request_40dc12(HOST(controller), request);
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
long c_node::close_control_endpoint_40b329(s_request *request)
{
	void *old = endpoint;
	endpoint = 0;
	if (type == NODE_INTERFACE)
	{
		for (c_node *node = get_parent_40b0d2()->get_child_40b0e9(); node != 0; node = node->get_sibling_40b100())
		{
			if (node->endpoint == old)
			{
				request->status = 0;
				finish_request_40b040(request);
				return 0;
			}
		}
		get_parent_40b0d2()->endpoint = 0;
	}
	request->function = USB_CLOSE;
	request->endpoint = old;
	request->close.next = 0;
	return dispatch_request_40dc12(HOST(controller), request);
}

// The node behind a port.
c_node *c_node::find_child_40b395(byte in_port)
{
	c_node *node = get_child_40b0e9();
	while (node != 0 && (node->port & ~0x80) != (in_port & ~0x80))
		node = node->get_sibling_40b100();
	return node;
}

// Puts a node at the end of the children.
void c_node::add_child_40b3c6(c_node *node)
{
	byte index = node - usb_nodes_484090.nodes;
	node->sibling = 0x80;
	node->parent = this - usb_nodes_484090.nodes;
	c_node *last = get_child_40b0e9();
	if (last == 0)
		child = index;
	else
	{
		while (last->sibling != 0x80)
			last = last->get_sibling_40b100();
		last->sibling = index;
	}
}

// Takes a node out of the tree; false if it was the only child.
byte c_node::remove_child_40b40e(c_node *node)
{
	c_node *before = get_child_40b0e9();
	byte more = 1;
	if (before == node)
	{
		child = node->sibling;
		if (child == 0x80)
			more = 0;
	}
	else
	{
		while (before != 0)
		{
			if (before->get_sibling_40b100() == node)
				break;
			before = before->get_sibling_40b100();
		}
		if (before != 0)
			before->sibling = node->sibling;
	}
	node->sibling = 0x80;
	node->parent = 0x80;
	return more;
}

// Works out the slot from the ports on the way: 0..3 a controller's own port, 16 more for what sits in the third port of the
// hub there, 0x20 = not a place for devices.
void c_node::find_slot_40b46a(c_node **path, dword depth)
{
	slot = (path[1]->port & 0x7f) - 1;
	if ((long)slot >= 4)
	{
		slot = 0x20;
		return;
	}
	slot ^= 2;
	if (path[depth]->type == NODE_HUB)
	{
		if (depth != 1 && !(more_hubs_4086f0 && depth == 2))
			slot = 0x20;
	}
	else if (depth > 1)
	{
		dword number = (path[2]->port & 0x7f) - 1;
		if (number > 3)
			slot = 0x20;
		else if (number == 2)
			slot += 0x10;
	}
}

// Fills in address and speed and hands a request to the host controller. Without a callback it waits for the end.
long c_node::send_request_40b4df(s_request *request)
{
	KEVENT event;
	byte wait = 0;
	long result;

	if ((request->function & 0x40) && request->done == 0)
	{
		wait = 1;
		INIT_EVENT(&event, 0, 0);
		request->done = set_event_when_done_40a4e6;
		request->context = &event;
	}
	switch (request->function)
	{
	case USB_CLOSE_CONTROL:
		result = close_control_endpoint_40b329(request);
		break;
	case USB_OPEN_CONTROL:
		result = open_control_endpoint_40b2a3(request);
		break;
	case USB_CLOSE:
		request->open.toggle = &toggle;
		goto send;
	case USB_CONTROL:
		if (request->endpoint == 0)
			request->endpoint = endpoint;
		if (request->setup.request == 9)
			toggle = 0;
		goto send;
	case USB_OPEN_ISOCHRONOUS:
		request->open.address = address;
		goto send;
	case USB_OPEN:
		request->open.address = address;
		request->open.toggle = &toggle;
		request->open.low_speed = port >> 7;
	default:
send:
		result = dispatch_request_40dc12(HOST(controller), request);
		break;
	}
	if (wait)
	{
		if ((result & 0xc0000000) == 0x40000000)
		{
			KeWaitForSingleObject(&event, (KWAIT_REASON)0, 0, 0, 0);
			result = request->status;
		}
		request->done = 0;
		request->context = 0;
	}
	return result;
}

// The same on hardware with a built-in hub, which is left out of the way.
void c_node::find_slot_behind_hub_40b5c9(c_node **path, dword depth)
{
	if (!is_built_in_hub(path[1]))
		slot = 0x20;
	else if (depth == 1)
		slot = 0;
	else
	{
		path[1] = path[0];
		find_slot_40b46a(path + 1, depth - 1);
	}
}

// Finds the way from the root to this node, and from that its slot.
void c_node::set_slot_40b60b()
{
	c_node *path[6];
	dword i = 5;
	c_node *node = this;
	path[i] = this;
	do
	{
		i--;
		path[i] = path[i + 1]->get_parent_40b0d2();
	} while (path[i]->type != NODE_ROOT);

	dword depth = 5 - i;
	c_node **start = &path[i];
	if (XboxHardwareInfo.Flags & 1)
		find_slot_behind_hub_40b5c9(start, depth);
	else
		find_slot_40b46a(start, depth);
}

// Memory that is never freed: first the rest of the page of the start-up code, then the pool.
void *__stdcall allocate_at_start_40c1e9(dword size, dword tag)
{
	dword needed = (size + 3) & ~3;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	void *result;
	if (start_page_left_408864 >= needed)
	{
		result = (void *)(0x80001000 - start_page_left_408864);
		start_page_left_408864 -= needed;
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
void c_nodes::free_node_40c263(c_node *node)
{
	byte index = node - nodes;
	nodes[index].type = NODE_FREE;
	nodes[index].parent = free;
	free = index;
}

// A device was connected to a port: enumerates it, or puts it into the queue. A new device gets 100 ms to settle.
void c_node::device_connected_40c295(byte in_port, byte value)
{
	c_node *node = usb_nodes_484090.take_node_40aff0();
	if (node != 0)
	{
		node->type = NODE_WAITING;
		node->port = in_port;
		node->next = 0;
		node->controller = controller;
		add_child_40b3c6(node);
		if (usb_nodes_484090.busy)
		{
			node->address = value;
			KeQuerySystemTime(&node->time);
			node->time.QuadPart += 1000000;
			node->next = 0;
			if (usb_nodes_484090.waiting == 0)
				usb_nodes_484090.waiting = node;
			else
			{
				c_node *last = usb_nodes_484090.waiting;
				while (last->next != 0)
					last = last->next;
				last->next = node;
			}
		}
		else
		{
			node->type = NODE_CURRENT;
			usb_nodes_484090.tries = value;
			usb_nodes_484090.busy = 1;
			usb_nodes_484090.removed = 0;
			usb_nodes_484090.current = node;
			usb_nodes_484090.state = 0x80;
			node->address = 0;
			usb_nodes_484090.timer_state = 0;
			start_timer(&usb_nodes_484090.timer, -1000000, &usb_nodes_484090.dpc);
		}
	}
}
