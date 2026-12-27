// Enumeration of new devices, one at a time: address, descriptors, interfaces, drivers; and what happens when a device is taken out.
// Begin with c_node::device_connected in usb_nodes.cpp, which starts the timer of the enumeration. From then on each step ends with a
// request or a timer that calls the next one:
//   usb_reset_port, usb_port_reset_done, usb_ask_packet_size, usb_packet_size_read, usb_close_enumeration_endpoint,
//   usb_address_closed, usb_ask_configuration, usb_configuration_read, usb_configuration_set, c_node::attach_driver, the driver,
//   c_node::attach_done, usb_enumerate_next.
// After a failure: usb_disable_port, c_node::port_disabled, c_node::give_up_or_retry. Removal begins with c_node::device_removed; a device
// that is taken out while it is being enumerated is only marked, and the next step sees that.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

union u_kind                      // of a device or an interface, to look up its driver
{
	dword value;
	struct { byte type, class_code, subclass, protocol; };
};
CHECK_SIZE(u_kind, 0x4);

#define k_first_packet_size 8             // each device can take a packet of this size
#define k_device_descriptor_size 0x12     // of the whole one
#define k_address_count 0x80

// the next control transfer with the same request: size, endpoint, direction and context stay
#define SET_NEXT_CONTROL(r, buffer_, length_, done_, setup_type_, setup_request_, value_, index_, setup_length_) \
	((r)->done = (done_), (r)->buffer = (buffer_), (r)->length = (length_), \
	(r)->setup.type = (setup_type_), (r)->setup.request = (setup_request_), (r)->setup.value = (value_), (r)->setup.index = (index_), \
	(r)->setup.length = (setup_length_))

void __stdcall usb_configuration_read(s_request *request, void *context);

#define CURRENT_INTERFACE ((s_interface_descriptor *)g_usb_nodes.interface_descriptor)

// Looks for the driver of the current interface, with `node` as its node.
__forceinline void attach_interface(c_node *node)
{
	node->child = CURRENT_INTERFACE->number;
	u_kind kind;
	kind.class_code = CURRENT_INTERFACE->class_code;
	kind.subclass = CURRENT_INTERFACE->subclass;
	kind.protocol = CURRENT_INTERFACE->protocol;
	kind.type = k_driver_of_interfaces;
	node->attach_driver(kind.value);
}

// Gives a request of the enumeration five seconds; then it is cancelled, which counts as a failure of the device.
// @retail 0x40c359
void __fastcall usb_start_enumeration_timer()
{
	g_usb_nodes.timer_state = k_enumeration_timer_request;
	start_timer(&g_usb_nodes.timer, -MILLISECONDS(5000), &g_usb_nodes.dpc);
}

// The reset of the port is over: the device gets 10 ms, then it is asked for its descriptor. If the reset has failed, the port is
// disabled. `status` is k_usb_reset_low_speed if the device is a slow one.
// @retail 0x40c37b
void __stdcall usb_port_reset_done(long status, void *context)
{
	g_usb_nodes.state = k_stage_after_reset;
	if (status < 0)
		usb_disable_port(0, context);
	else
	{
		if (status == k_usb_reset_low_speed)
			((c_node *)context)->port |= k_node_low_speed;
		g_usb_nodes.timer_state = k_enumeration_timer_reset;
		start_timer(&g_usb_nodes.timer, -MILLISECONDS(10), &g_usb_nodes.dpc);
	}
}

// The endpoint of address 0 is closed: the device gets 2 ms to take its new address.
// @retail 0x40c3cc
void __stdcall usb_address_closed(s_request *, void *)
{
	g_usb_nodes.state = k_stage_after_address;
	g_usb_nodes.timer_state = k_enumeration_timer_address;
	start_timer(&g_usb_nodes.timer, -MILLISECONDS(2), &g_usb_nodes.dpc);
}

// Takes a free device address, 1 to 127; 0 if there is none.
// @retail 0x40c3f7
byte __fastcall usb_take_address(s_controller *controller)
{
	byte index = 0;
	dword mask = 1;
	byte address;
	for (address = 1; address < k_address_count; address++)
	{
		if (!(controller->addresses[index] & mask))
		{
			controller->addresses[index] |= mask;
			break;
		}
		mask <<= 1;
		if (mask == 0)
		{
			index++;
			mask = 1;
		}
	}
	address &= k_address_count - 1;
	return address;
}

// Gives a device address back.
// @retail 0x40c428
void __fastcall usb_free_address(s_controller *controller, byte address)
{
	byte index = 0;
	address--;
	while (address > 31)
	{
		address -= 32;
		index++;
	}
	controller->addresses[index] &= ~(1 << address);
}

// One more hub is busy.
// @retail 0x40c45c
void usb_hub_active()
{
	g_usb_nodes.active_hubs++;
}

// One hub less is busy.
// @retail 0x40c463
void usb_hub_idle()
{
	g_usb_nodes.active_hubs--;
}

// A device was connected to a port of the root hub.
// @retail 0x40c46a
void __stdcall usb_root_port_connected(s_host *host, byte port)
{
	((s_controller *)host - 1)->root->device_connected(port, k_enumeration_tries);
}

// First step: resets the port of the current device. usb_port_reset_done goes on. If the device was taken out meanwhile, it is given up.
// @retail 0x40c47f
void usb_reset_port()
{
	c_node *node = g_usb_nodes.current;
	s_host *host = HOST(node->controller);
	if (g_usb_nodes.removed)
	{
		usb_disable_port(0, node);
		return;
	}
	g_usb_nodes.state = k_stage_reset;
	c_node *hub = node->get_parent();
	if (hub->type == k_node_root)
		ohci_reset_root_port(host, node->port & k_node_port, usb_port_reset_done, node);
	else
		usb_hub_set_port(hub, node->port & ~k_node_low_speed, node, 0);
}

// A hub has reset the port of a device, or has failed to.
// @retail 0x40c4e1
void c_node::hub_reset_done(long status, c_node *node)
{
	usb_port_reset_done(status, node);
}

// The driver has let go of the node: reports the change to the title and frees the node. The address is freed with it, but that of a
// device with several interfaces only with its last interface, together with the node of the device.
// @retail 0x40c4e6
void c_node::detach_done()
{
	if (type_index != k_type_index_none)
	{
		s_public_type *public_type = driver->types[type_index];
		if (public_type != 0)
			input_device_changed(public_type, slot, 0);
	}
	if (type == k_node_interface)
	{
		c_node *device = get_parent();
		if (!device->remove_child(this))
		{
			usb_free_address(device->controller, device->address);
			g_usb_nodes.free_node(device);
		}
	}
	else if (address != 0)
		usb_free_address(controller, address);
	g_usb_nodes.free_node(this);
}

// Tells the drivers of a device that it is gone; they answer with detach_done when they have closed everything. An interface without a
// driver is freed at once.
// @retail 0x40c55c
void __stdcall usb_detach(c_node *node)
{
	if (node->type == k_node_composite)
	{
		c_node *child = node->get_child();
		while (child != 0)
		{
			c_node *next = child->get_sibling();
			if (child->driver != 0)
				child->driver->detach(child);
			else
				child->detach_done();
			child = next;
		}
	}
	else if (node->driver != 0)
		node->driver->detach(node);
	else
		node->detach_done();
}

// The current device is finished, well or not: takes the next one from the queue. If it was taken out meanwhile, its drivers are told
// first. The next one begins with the reset, at once if it has waited USB_SETTLE_TIME already, else when that is over.
// @retail 0x40c5ae
void __stdcall usb_enumerate_next(s_request *, void *context)
{
	if (g_usb_nodes.removed)
		usb_detach((c_node *)context);
	g_usb_nodes.removed = 0;
	if (g_usb_nodes.waiting == 0)
	{
		g_usb_nodes.current = 0;
		g_usb_nodes.busy = 0;
	}
	else
	{
		g_usb_nodes.current = g_usb_nodes.waiting;
		g_usb_nodes.waiting = g_usb_nodes.current->next;
		g_usb_nodes.tries = g_usb_nodes.current->address;     // device_connected has put them there
		g_usb_nodes.state = k_stage_settle;
		g_usb_nodes.current->type = k_node_current;
		g_usb_nodes.current->next = 0;
		g_usb_nodes.current->address = 0;
		LARGE_INTEGER now;
		KeQuerySystemTime(&now);
		if (now.QuadPart > g_usb_nodes.current->time.QuadPart)
			usb_reset_port();
		else
		{
			g_usb_nodes.timer_state = k_enumeration_timer_settle;
			KeSetTimer(&g_usb_nodes.timer, g_usb_nodes.current->time, &g_usb_nodes.dpc);
		}
	}
}

// The device behind a port is gone. If it is still in the queue, it is only taken out of it; if it is being enumerated, it is marked and
// the enumeration drops it at its next step; otherwise its drivers are told. Nothing happens if no device is known there.
// @retail 0x40c65d
void c_node::device_removed(byte in_port)
{
	c_node *node = find_child(in_port);
	if (node != 0)
	{
		remove_child(node);
		if (node->type == k_node_waiting)
		{
			if (g_usb_nodes.waiting == node)
				g_usb_nodes.waiting = node->next;
			else
			{
				c_node *before = g_usb_nodes.waiting;
				while (node != before->next)
					before = before->next;
				before->next = node->next;
			}
			node->next = 0;
			g_usb_nodes.free_node(node);
		}
		else if (g_usb_nodes.busy && g_usb_nodes.current == node)
			g_usb_nodes.removed = 1;
		else
			usb_detach(node);
	}
}

// Treats a device that no longer answers as if it was taken out and put in again. For an interface this is done with the whole device.
// @retail 0x40c6d4
void c_node::reset_device()
{
	c_node *device;
	if (type == k_node_interface)
		device = get_parent();
	else
		device = this;
	c_node *hub = device->get_parent();
	if (hub != 0)
	{
		byte number = device->port & k_node_port;
		hub->device_removed(number);
		hub->device_connected(number, k_enumeration_tries);
	}
}

// The enumeration of this device failed: frees its node and address. If tries are left and it is still there, it is connected again with
// one try less. Then the next device has its turn.
// @retail 0x40c719
void c_node::give_up_or_retry()
{
	byte tries = 0;
	byte number = 0;
	c_node *hub = 0;
	g_usb_nodes.state = k_stage_failed;
	if (!g_usb_nodes.removed)
	{
		hub = get_parent();
		hub->remove_child(this);
		if (g_usb_nodes.tries)
		{
			tries = g_usb_nodes.tries;
			number = port & k_node_port;
		}
	}
	if (address != 0)
		usb_free_address(controller, address);
	g_usb_nodes.free_node(this);
	if (tries)
		hub->device_connected(number, tries - 1);
	g_usb_nodes.removed = 0;
	usb_enumerate_next(0, this);
}

// The device at a port of the root hub was taken out.
// @retail 0x40c79a
void __stdcall usb_root_port_removed(s_host *host, byte port)
{
	((s_controller *)host - 1)->root->device_removed(port);
}

// The port of the failed device `node` is disabled, or that has failed, too. In the second case the device may still answer to its
// address, so the address is not freed: the node forgets it, and give_up_or_retry finds none. A device that is gone gets no more tries.
// @retail 0x40c7ad
void c_node::port_disabled(long status, c_node *node)
{
	g_usb_nodes.state = k_stage_disabled;
	if (status < 0 && !g_usb_nodes.removed)
		node->address = 0;
	if (g_usb_nodes.removed)
		g_usb_nodes.tries = 0;
	node->give_up_or_retry();
}

// The enumeration failed: disables the port, then tries again or gives up. If the device was taken out, it gives up at once.
// @retail 0x40c7e0
void __stdcall usb_disable_port(s_request *, void *context)
{
	g_usb_nodes.state = k_stage_disable;
	if (!g_usb_nodes.removed)
	{
		c_node *node = (c_node *)context;
		c_node *hub = node->get_parent();
		if (hub->type == k_node_root)
		{
			ohci_disable_root_port(HOST(node->controller), node->port & k_node_port);
			node->port_disabled(0, node);
		}
		else
			usb_hub_set_port(hub, node->port & ~k_node_low_speed, node, 1);
	}
	else
	{
		g_usb_nodes.tries = 0;
		((c_node *)context)->give_up_or_retry();
	}
}

// Closes the control endpoint of the enumeration. It is called when the device has taken its address, whose endpoint is opened next
// (usb_address_closed), and after each failure, also later at the new address; then the port is disabled.
// @retail 0x40c84d
void __stdcall usb_close_enumeration_endpoint(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.state = k_stage_close;
	if (request->status >= 0 && !g_usb_nodes.removed)
		g_usb_nodes.request.done = usb_address_closed;
	else
		g_usb_nodes.request.done = usb_disable_port;
	c_node *node = (c_node *)context;
	g_usb_nodes.request.size = sizeof(s_close_request);
	g_usb_nodes.request.function = k_usb_close;
	ohci_dispatch_request(HOST(node->controller), &g_usb_nodes.request);
	node->endpoint = 0;
}

// The driver has taken the device or refused it (`status`). An interface that is refused is freed, and the next interface of the device
// gets its turn; when no interface is left at all, or a device without such children is refused, the port is disabled. k_usb_not_supported
// means that another try is no use. At the end the control endpoint of the enumeration is closed and the next device begins.
// @retail 0x40c8b2
void c_node::attach_done(long status)
{
	long again = 1;
	g_usb_nodes.state = k_stage_attached;
	// what the driver has said
	if (status < 0)
	{
		if (status == k_usb_not_supported)
			again = 0;
		driver = 0;
	}
	else if (type_index != k_type_index_none)
	{
		s_public_type *public_type = driver->types[type_index];
		if (public_type != 0)
			input_device_changed(public_type, slot, 1);
	}
	// Devices with a driver for the whole device never had the second control endpoint of the enumeration.
	if (type != k_node_device && type != k_node_hub)
	{
		c_node *node = this;
		void *old_endpoint = endpoint;
		endpoint = 0;
		request_callback done = usb_enumerate_next;
		if (type == k_node_interface)
		{
			c_node *after = get_sibling();
			node = get_parent();
			if (!g_usb_nodes.removed)
			{
				if (driver == 0)
				{
					node->remove_child(this);
					g_usb_nodes.free_node(this);
					if (node->get_child() == 0)
					{
						g_usb_nodes.tries = 0;
						usb_disable_port(0, node);
						return;
					}
				}
				// the next interface: its descriptor follows in the configuration
				if (after != 0)
				{
					byte *descriptor = g_usb_nodes.interface_descriptor;
					do
						descriptor += *descriptor;
					while (descriptor[1] != k_descriptor_interface);
					g_usb_nodes.interface_descriptor = descriptor;
					attach_interface(after);
					return;
				}
			}
		}
		else if (status < 0)
		{
			if (!again)
				g_usb_nodes.tries = 0;
			done = usb_disable_port;
		}
		// closes the endpoint; `done` is the step after that
		g_usb_nodes.request.done = done;
		g_usb_nodes.request.endpoint = old_endpoint;
		g_usb_nodes.request.size = sizeof(s_close_request);
		g_usb_nodes.request.function = k_usb_close;
		g_usb_nodes.request.context = node;
		ohci_dispatch_request(HOST(node->controller), &g_usb_nodes.request);
	}
	else if (status < 0)
	{
		if (!again)
			g_usb_nodes.tries = 0;
		usb_disable_port(0, this);
	}
	else
		usb_enumerate_next(0, this);
}

// Looks for a driver by class and hands the node to it; the driver answers with attach_done. Without a driver, or at a place that is not
// for devices, the answer is k_usb_not_supported.
// @retail 0x40ca3e
void c_node::attach_driver(dword kind)
{
	set_slot();
	if (slot != k_slot_none)
	{
		driver = usb_find_driver(kind);
		if (driver != 0)
		{
			driver->attach(this);
			return;
		}
		attach_done(k_usb_not_supported);
	}
	else
		attach_done(k_usb_not_supported);
}

// The first 8 bytes of the device descriptor have arrived: gives the device its address. After an error or with a descriptor that makes
// no sense the endpoint is closed and the port disabled.
// @retail 0x40ca72
void __stdcall usb_packet_size_read(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.state = k_stage_address;
	if (request->status >= 0 && !g_usb_nodes.removed)
	{
		if (request->length >= sizeof(g_usb_nodes.device) && g_usb_nodes.device.packet_size <= 0x40 && g_usb_nodes.device.type == k_descriptor_device
			&& (g_usb_nodes.device.length == sizeof(g_usb_nodes.device) || g_usb_nodes.device.length == k_device_descriptor_size))
		{
			c_node *node = (c_node *)context;
			node->packet_size = g_usb_nodes.device.packet_size;
			node->address = usb_take_address(node->controller);
			SET_NEXT_CONTROL(&g_usb_nodes.request, 0, 0, usb_close_enumeration_endpoint, 0, k_set_address, node->address, 0, 0);
			usb_start_enumeration_timer();
			ohci_dispatch_request(HOST(node->controller), &g_usb_nodes.request);
			return;
		}
		request->status = k_usb_failed;
	}
	usb_close_enumeration_endpoint(request, context);
}

// The device is configured: looks for the driver of its first interface. A device with one interface, or if no driver has asked for
// more, uses the node of the device for it; otherwise each interface gets a node of its own below it, as far as nodes and
// most_interfaces reach. The others follow in attach_done.
// @retail 0x40cb4d
void __stdcall usb_configuration_set(s_request *request, c_node *node)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.state = k_stage_interfaces;
	if (request->status >= 0 && !g_usb_nodes.removed)
	{
		node->toggle = 0;
		byte *descriptor = g_usb_nodes.configuration;
		do
		{
			descriptor += *descriptor;
			if (descriptor >= g_usb_nodes.configuration + sizeof(g_usb_nodes.configuration) || *descriptor == 0)
			{
				g_usb_nodes.tries = 0;
				request->status = k_usb_not_supported;
				usb_close_enumeration_endpoint(request, node);
				return;
			}
		}
		while (descriptor[1] != k_descriptor_interface);
		g_usb_nodes.interface_descriptor = descriptor;
		if (g_usb_nodes.header.interface_count != 1 && g_usb_nodes.most_interfaces != 0)
		{
			node->type = k_node_composite;
			node->child = k_node_none;
			for (dword i = 0; i < g_usb_nodes.header.interface_count && g_usb_nodes.most_interfaces > i; i++)
			{
				c_node *child = g_usb_nodes.take_node();
				if (child == 0)
					break;
				child->type = k_node_interface;
				child->port = node->port & k_node_low_speed | (byte)i + 1;
				child->address = node->address;
				child->endpoint = node->endpoint;
				child->controller = node->controller;
				child->packet_size = node->packet_size;
				child->toggle = node->toggle;
				node->add_child(child);
			}
			node->endpoint = 0;
			node = node->get_child();
		}
		else
			node->type = k_node_single;
		attach_interface(node);
	}
	else
		usb_close_enumeration_endpoint(request, node);
}

// Asks address 0, to which a device answers after a reset, for the first 8 bytes of the device descriptor; they tell the size of a packet.
// @retail 0x40cc94
void __fastcall usb_ask_packet_size(c_node *node)
{
	s_host *host = HOST(node->controller);
	g_usb_nodes.state = k_stage_packet_size;
	if (g_usb_nodes.removed)
	{
		usb_disable_port(0, node);
		return;
	}
	node->toggle = 0;
	s_request *request = &g_usb_nodes.request;
	SET_OPEN(&g_usb_nodes.request, 0, k_endpoint_control, 0, k_first_packet_size);
	g_usb_nodes.request.open.low_speed = node->port >> 7;
	g_usb_nodes.request.open.address = 0;
	ohci_dispatch_request(host, request);
	node->endpoint = g_usb_nodes.request.endpoint;
	SET_CONTROL_ON(&g_usb_nodes.request, node->endpoint, &g_usb_nodes.device, sizeof(g_usb_nodes.device), k_direction_in, 0, usb_packet_size_read, node,
		k_setup_in, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_device), 0, sizeof(g_usb_nodes.device));
	usb_start_enumeration_timer();
	ohci_dispatch_request(host, request);
}

// The configuration descriptor has arrived: selects it. A device whose descriptor is larger than our room for it is not supported.
// @retail 0x40cd94
void __stdcall usb_configuration_read(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.state = k_stage_select;
	if (request->status >= 0 && !g_usb_nodes.removed)
	{
		if (g_usb_nodes.header.total_length > sizeof(g_usb_nodes.configuration))
		{
			g_usb_nodes.tries = 0;
			request->status = k_usb_not_supported;
			usb_close_enumeration_endpoint(request, context);
		}
		else if (g_usb_nodes.header.total_length != request->length)
		{
			request->status = k_usb_wrong_length;
			usb_close_enumeration_endpoint(request, context);
		}
		else
		{
			SET_NEXT_CONTROL(&g_usb_nodes.request, 0, 0, (request_callback)usb_configuration_set, 0, k_set_configuration, g_usb_nodes.header.value, 0, 0);
			usb_start_enumeration_timer();
			ohci_dispatch_request(HOST(((c_node *)context)->controller), &g_usb_nodes.request);
		}
	}
	else
		usb_close_enumeration_endpoint(request, context);
}

// The device has its address: if it has a class as a whole, it goes to the driver for that, otherwise its configuration is read.
// @retail 0x40ce4d
void __fastcall usb_ask_configuration(s_request *, c_node *node)
{
	g_usb_nodes.state = k_stage_configuration;
	if (g_usb_nodes.removed)
	{
		usb_disable_port(0, node);
		return;
	}
	if (g_usb_nodes.device.class_code != 0)
	{
		node->type = g_usb_nodes.device.class_code != k_class_hub ? k_node_device : k_node_hub;
		u_kind kind;
		kind.class_code = g_usb_nodes.device.class_code;
		kind.subclass = g_usb_nodes.device.subclass;
		kind.protocol = g_usb_nodes.device.protocol;
		kind.type = k_driver_of_devices;
		node->attach_driver(kind.value);
		return;
	}
	s_request *request = &g_usb_nodes.request;
	SET_OPEN(&g_usb_nodes.request, 0, k_endpoint_control, 0, g_usb_nodes.device.packet_size);
	g_usb_nodes.request.open.low_speed = node->port >> 7;
	g_usb_nodes.request.open.address = node->address;
	ohci_dispatch_request(HOST(node->controller), request);
	node->endpoint = g_usb_nodes.request.endpoint;
	SET_CONTROL_ON(&g_usb_nodes.request, node->endpoint, &g_usb_nodes.header, sizeof(g_usb_nodes.configuration), k_direction_in, 1, usb_configuration_read, node,
		k_setup_in, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_configuration), 0, sizeof(g_usb_nodes.configuration));
	usb_start_enumeration_timer();
	ohci_dispatch_request(HOST(node->controller), request);
}

// Timer of the enumeration: a pause is over and the next step begins, or a request has taken too long and is cancelled.
// @retail 0x40cf98
void __stdcall usb_enumeration_timer(KDPC *, void *, void *, void *)
{
	switch (g_usb_nodes.timer_state)
	{
	case k_enumeration_timer_settle:
		usb_reset_port();
		break;
	case k_enumeration_timer_request:
		ohci_cancel_request(HOST(g_usb_nodes.current->controller), &g_usb_nodes.request);
		break;
	case k_enumeration_timer_reset:
		usb_ask_packet_size(g_usb_nodes.current);
		break;
	case k_enumeration_timer_address:
		usb_ask_configuration(&g_usb_nodes.request, g_usb_nodes.current);
		break;
	}
}
