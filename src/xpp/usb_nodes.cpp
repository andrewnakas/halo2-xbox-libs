// The tree of hubs, devices and interfaces, and the way of their requests to the host controller. Begin with
// c_node::send_request, through which all requests of the drivers go. A new device enters the tree with
// c_node::device_connected, and c_node::set_slot works out where on the console it sits. usb_allocate_at_start gives the memory
// for the nodes, controller and several drivers. The host's shared memory and the voice streams are allocated separately.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Cases of a switch: a request that has ended with a condition code of the controller. k_usb_canceled, number 15, is not among them, but
// 16 is, though such a code has only four bits.
#define CONTROLLER_ERRORS \
	case k_usb_condition: case k_usb_condition | 1: case k_usb_condition | 2: case k_usb_condition | 3: case k_usb_halted: \
	case k_usb_condition | 5: case k_usb_condition | 6: case k_usb_condition | 7: case k_usb_condition | k_condition_data_overrun: \
	case k_usb_condition | k_condition_data_underrun: case k_usb_condition | 10: case k_usb_condition | 11: case k_usb_condition | 12: \
	case k_usb_condition | 13: case k_usb_condition | k_condition_not_accessed: case k_usb_condition | 16

// Returns 1 for a hub in port 1 of the hub above it. Below the root hub that is the one that is built into some consoles.
__forceinline long is_built_in_hub(c_node *node) { return node->type == k_node_hub && (node->port & k_node_port) == 1; }

// Physical memory begins at address 0x80000000. The last g_start_page_left bytes of its first page are free for
// usb_allocate_at_start.
#define k_start_page_end 0x80001000
extern dword g_start_page_left;

// Time of a packet: a byte has 8 bits, and at worst USB inserts one more after every six: 8 * 7 / 6 bit times for a byte.
#define BIT_TIMES(bytes) ((bytes) * 56 / 6)
#define k_isochronous_overhead 9          // bytes that go with each packet besides its data
#define k_interrupt_overhead 13
#define k_low_speed_factor 8

#define k_gamepad_port_count 4            // only the first four ports of the hub in a gamepad are places for devices
#define k_second_socket_port 3            // the port of the hub in a gamepad that is its second socket
#define k_path_most 5                     // from the root hub down to a device

// Makes a free node without a place in the tree.
c_node::c_node()
{
	type = k_node_free;
	parent = k_node_none;
	child = k_node_none;
	sibling = k_node_none;
}

// Takes a node out of the free list and clears its links. It does not notice an empty list and never returns 0, though its
// callers test for that; c_needs::sum_needs has to count enough nodes.
// @retail 0x40aff0
c_node *c_nodes::take_node()
{
	byte index = first_free;
	first_free = nodes[index].next_free;
	nodes[index].parent = k_node_none;
	nodes[index].child = k_node_none;
	nodes[index].sibling = k_node_none;
	nodes[index].extension = 0;
	nodes[index].type_index = k_type_index_none;
	return &nodes[index];
}

// Calls the callback of a request, if it has one. The caller has set the status before.
// @retail 0x40b040
void __stdcall usb_finish_request(s_request *request)
{
	if (request->done != 0)
		request->done(request, request->context);
}

// Returns how much of a frame a packet of `size` bytes takes, in bit times. For a slow device that is eight times as much. For a
// control or bulk endpoint it is 0, because these only get what the others leave of a frame.
// @retail 0x40b054
word __stdcall usb_bus_time(word size, byte type, byte low_speed)
{
	dword overheads[4] = { 0, k_isochronous_overhead, 0, k_interrupt_overhead };     // by type of endpoint
	dword overhead = overheads[type];
	dword time = BIT_TIMES(size + overhead);
	if (overhead == 0)
		time = 0;
	if (low_speed)
		time *= k_low_speed_factor;
	return time;
}

// Finds the driver for a class of devices or interfaces. Returns 0 if there is none. `key` has the form of u_driver_key in
// usb_enumeration.cpp: the low byte is k_driver_of_devices or k_driver_of_interfaces, the next one the class.
// @retail 0x40b09d
s_driver *__stdcall usb_find_driver(dword key)
{
	for (s_driver **driver = g_drivers_begin; driver < g_drivers_end; driver++)
		if (*driver != 0 && HIBYTE(key) == (*driver)->class_code && LOBYTE(key) == (*driver)->kind)
			return *driver;
	return 0;
}

// Cancels a queued transfer immediately or requests cancellation after the frame if the controller already has it.
// @retail 0x40b117
void c_node::cancel_request(s_request *request)
{
	ohci_cancel_request(HOST(controller), request);
}

// Returns the driver's own record for this node.
// @retail 0x40b12a
void *c_node::get_extension()
{
	return extension;
}

// Sets the driver's own record for this node and returns the old one.
// @retail 0x40b12e
void *c_node::set_extension(void *in_extension)
{
	void *old = extension;
	extension = in_extension;
	return old;
}

// Returns the number of the interface that this node stands for. Only for a k_node_interface or a k_node_single.
// @retail 0x40b13b
byte c_node::interface_number()
{
	return own_interface;
}

// Sets which device type this device belongs to: its place in s_driver::types. The driver calls this before attach_done.
// @retail 0x40b13f
void c_node::set_type_index(byte value)
{
	type_index = value;
}

// Turns the status of a request into a Win32 error: 0 gives 0, k_usb_pending ERROR_IO_PENDING. k_usb_canceling counts as an error,
// ERROR_GEN_FAILURE, though the callback is still to come. Not for the result of a port's reset: k_usb_reset_low_speed is a success,
// but would give that error, too.
// @retail 0x40b149
long __stdcall usb_win32_error(long status)
{
	switch (status)
	{
	CONTROLLER_ERRORS:
	case k_usb_wrong_length:
		return ERROR_IO_DEVICE;
	case k_usb_no_bandwidth:
		return ERROR_NO_SYSTEM_RESOURCES;
	case k_usb_no_memory:
		return ERROR_OUTOFMEMORY;
	case k_usb_canceled:
		return ERROR_CANCELLED;
	default:
		return ERROR_GEN_FAILURE;
	case k_usb_pending:
		return ERROR_IO_PENDING;
	case 0:
		return 0;
	}
}

// Turns the status of a request into a status of the kernel: 0 gives 0, k_usb_pending STATUS_PENDING. k_usb_canceling counts as an
// error, STATUS_UNSUCCESSFUL, though the callback is still to come. Not for the result of a port's reset, as above.
// @retail 0x40b1b7
long __stdcall usb_nt_status(long status)
{
	switch (status)
	{
	CONTROLLER_ERRORS:
	case k_usb_wrong_length:
		return STATUS_IO_DEVICE_ERROR;
	case k_usb_no_bandwidth:
	case k_usb_no_memory:
		return STATUS_INSUFFICIENT_RESOURCES;
	case k_usb_canceled:
		return STATUS_CANCELLED;
	default:
		return STATUS_UNSUCCESSFUL;
	case k_usb_pending:
		return STATUS_PENDING;
	case 0:
		return 0;
	}
}

// Returns the descriptor of the interface that is being attached. Only its driver may use it, and only until it calls
// attach_done.
// @retail 0x40b223
void *c_node::get_interface_descriptor()
{
	return g_usb_nodes.interface_descriptor;
}

// Finds an endpoint descriptor of the interface that is being attached, by its type and direction (`in` is 1 for data to the
// console, else 0). `skip` tells how many that fit are passed over first. Returns 0 if there is none before the next interface
// begins. Control endpoints are never found.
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

// Returns the device's assigned slot, which distinguishes the two sockets on a gamepad.
// @retail 0x40b29f
dword c_node::get_slot()
{
	return slot;
}

// Opens the control endpoint of the device, notes it in the node and returns the status. The interfaces of a device share the
// endpoint: if one of them has opened it already, the request is finished at once. After a failure nothing is noted.
// @retail 0x40b2a3
long c_node::open_control_endpoint(s_request *request)
{
	c_node *device = 0;
	// has another interface opened it already?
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
	request->open.device_address = address;
	request->open.endpoint_address = 0;
	request->open.type = k_endpoint_control;
	request->open.packet_size = packet_size;
	request->open.low_speed = LOW_SPEED(port);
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

// Closes the control endpoint and returns the status. If another interface of the device still uses the endpoint it stays open,
// and the request is finished at once with 0.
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
	request->close.toggle = 0;            // it always begins with DATA0
	return ohci_dispatch_request(HOST(controller), request);
}

// Finds the device behind a port of this hub and returns its node, or 0 if there is none.
// @retail 0x40b395
c_node *c_node::find_child(byte in_port)
{
	c_node *node = get_child();
	while (node != 0 && (node->port & ~k_node_low_speed) != (in_port & ~k_node_low_speed))
		node = node->get_sibling();
	return node;
}

// Puts a node after the other children of this one.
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

// Takes a child out of the tree. Returns 0 if this node has no children left, else 1.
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

// Works out the slot of this node from the ports on the way to it. path[0] is the root hub, path[depth] this node. The port of
// the root hub gives the slot: 0, 1, 2 and 3 for port 3, 4, 1 and 2, and k_slot_none for port 5 and higher. A hub keeps this slot
// if it sits directly in the port or, with g_more_hubs, behind one hub; further down it gets k_slot_none. For a device behind
// hubs the port of the first one counts, too: port 3, the second socket of a gamepad, adds k_slot_second_socket, and port 5 and
// higher give k_slot_none.
// @retail 0x40b46a
void c_node::find_slot(c_node **path, dword depth)
{
	slot = (path[1]->port & k_node_port) - 1;
	if ((long)slot >= k_port_count)            // the first ports of the root hub, or of the built-in hub, are those of the console
	{
		slot = k_slot_none;
		return;
	}
	slot ^= 2;                            // ports 1 and 2 change places with 3 and 4
	if (path[depth]->type == k_node_hub)
	{
		if (depth != 1 && !(g_more_hubs && depth == 2))
			slot = k_slot_none;
	}
	else if (depth > 1)
	{
		// As in the original path[2] may also be an interface of a device that sits directly in the port, and its number then counts as
		// the port of a hub: the third interface gets a slot of the second sockets, and the fifth and later ones get none.
		dword number = (path[2]->port & k_node_port) - 1;
		if (number > k_gamepad_port_count - 1)
			slot = k_slot_none;
		else if (number == k_second_socket_port - 1)
			slot += k_slot_second_socket;
	}
}

// Sends a request to the host controller and returns its status. When an endpoint is opened this adds the address of the device, and its
// speed but for an isochronous one; a control transfer without an endpoint gets the control endpoint of the node. If the answer may come later
// and the request has no callback, this waits for it. A callback is called in any case, also after a failure, and perhaps before
// this returns; for some requests even twice, see ohci_dispatch_request.
// @retail 0x40b4df
long c_node::send_request(s_request *request)
{
	KEVENT event;
	byte wait = 0;
	long result;

	// without a callback an event says when the request is done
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
		request->close.toggle = &toggle;
		goto send;
	case k_usb_control:
		if (request->endpoint == 0)
			request->endpoint = endpoint;
		// With a new configuration all endpoints begin again with DATA0. As in the original the type of the request is not
		// compared, so that k_hid_set_report, which has the same number, clears these notes, too. Until the toggle is saved
		// again, opening the endpoint starts it at DATA0 even if the device expects DATA1.
		if (request->setup.request == k_set_configuration)
			toggle = 0;
		goto send;
	case k_usb_open_isochronous:
		request->open_isochronous.device_address = address;
		goto send;
	case k_usb_open:
		request->open.device_address = address;
		request->open.toggle = &toggle;
		request->open.low_speed = LOW_SPEED(port);
		// falls through to the next case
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

// Works out the slot on a console whose ports belong to a built-in hub in the first port of the root hub. For find_slot that hub
// is taken out of the path, so that its ports count like those of the root hub. The built-in hub itself gets slot 0, and
// everything at the other ports of the root hub k_slot_none.
// @retail 0x40b5c9
void c_node::find_slot_behind_hub(c_node **path, dword depth)
{
	// path[1] is what sits at the root hub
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

// Finds the path from the root hub to this node and works out the slot from it. There is room for four nodes between the two,
// which is not checked but enough: a hub below the second one, not counting one that is built in, gets no slot from
// find_slot, so no driver looks behind it.
// @retail 0x40b60b
void c_node::set_slot()
{
	// the path, filled from its end, because the way goes up from this node
	c_node *path[k_path_most + 1];
	dword i = k_path_most;
	path[i] = this;
	do
	{
		i--;
		path[i] = path[i + 1]->get_parent();
	} while (path[i]->type != k_node_root);

	dword depth = k_path_most - i;
	c_node **start = &path[i];
	if (XboxHardwareInfo.Flags & k_hardware_built_in_hub)
		find_slot_behind_hub(start, depth);
	else
		find_slot(start, depth);
}

// Allocates memory that is never freed: from the rest of the first page of memory, or from the kernel's pool, with this tag, if
// that rest is too small. Returns 0 if the pool has none either. The memory is not cleared; that of the first page is filled
// with 0xcc.
// @retail 0x40c1e9
void *__stdcall usb_allocate_at_start(dword size, dword tag)
{
	dword needed = (size + 3) & ~3;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	void *result;
	if (g_start_page_left >= needed)
	{
		result = FROM_SHORT_ADDRESS(void, k_start_page_end - g_start_page_left);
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
	nodes[index].next_free = first_free;
	first_free = index;
}

// Makes a node for a device that was connected to a port of this hub and starts its enumeration, or puts it into the queue if
// another device is being enumerated. Either way the device gets k_settle_time first. `retries_left` is how often it may be tried
// again after a failure.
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
			// to the end of the queue, with the time at which it will have rested
			node->waiting_retries = retries_left;
			KeQuerySystemTime(&node->time);
			node->time.QuadPart += k_settle_time;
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
			// its enumeration begins with the rest
			node->type = k_node_current;
			g_usb_nodes.retries_left = retries_left;
			g_usb_nodes.busy = 1;
			g_usb_nodes.current_removed = 0;
			g_usb_nodes.current = node;
			g_usb_nodes.stage = k_stage_settle;
			node->address = 0;
			g_usb_nodes.timer_purpose = k_enumeration_timer_settle;
			start_timer(&g_usb_nodes.timer, -k_settle_time, &g_usb_nodes.dpc);
		}
	}
}
