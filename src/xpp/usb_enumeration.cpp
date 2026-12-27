// Enumeration of new devices, one at a time: address, descriptors, interfaces, drivers.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

union u_kind                      // of a device or an interface, to look up its driver
{
	dword value;
	struct { byte type, class_code, subclass, protocol; };
};

#define SET_NEXT_CONTROL(r, buffer_, length_, done_, setup_type_, setup_request_, value_, index_, setup_length_) \
	((r)->done = (done_), (r)->buffer = (buffer_), (r)->length = (length_), \
	(r)->setup.type = (setup_type_), (r)->setup.request = (setup_request_), (r)->setup.value = (value_), (r)->setup.index = (index_), \
	(r)->setup.length = (setup_length_))

void __stdcall usb_configuration_read(s_request *request, void *context);

// Gives a request of the enumeration five seconds.
// @retail 0x40c359
void __fastcall usb_start_enumeration_timer()
{
	g_usb_nodes.timer_state = 1;
	start_timer(&g_usb_nodes.timer, -50000000, &g_usb_nodes.dpc);
}

// The port is reset: the device gets 10 ms, then it is asked for its descriptor.
// @retail 0x40c37b
void __stdcall usb_port_reset_done(long status, void *context)
{
	g_usb_nodes.state = 0x81;
	if (status < 0)
		usb_disable_port(0, context);
	else
	{
		if (status == 0x1000000)
			((c_node *)context)->port |= 0x80;
		g_usb_nodes.timer_state = 2;
		start_timer(&g_usb_nodes.timer, -100000, &g_usb_nodes.dpc);
	}
}

// The endpoint of address 0 is closed: the device gets 2 ms to take its new address.
// @retail 0x40c3cc
void __stdcall usb_address_closed(s_request *, void *)
{
	g_usb_nodes.state = 0x84;
	g_usb_nodes.timer_state = 3;
	start_timer(&g_usb_nodes.timer, -20000, &g_usb_nodes.dpc);
}

// Takes a free device address, 1 to 127; 0 if there is none.
// @retail 0x40c3f7
byte __fastcall usb_take_address(s_controller *controller)
{
	byte index = 0;
	dword mask = 1;
	byte address;
	for (address = 1; address < 0x80; address++)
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
	address &= 0x7f;
	return address;
}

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

// @retail 0x40c46a
void __stdcall usb_root_port_connected(s_host *host, byte port)
{
	((s_controller *)host - 1)->root->device_connected(port, 5);
}

// First step: resets the port of the current device.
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
	g_usb_nodes.state = 0;
	c_node *hub = node->get_parent();
	if (hub->type == NODE_ROOT)
		ohci_reset_root_port(host, node->port & 0x7f, usb_port_reset_done, node);
	else
		usb_hub_set_port(hub, node->port & ~0x80, node, 0);
}

// A hub has reset the port of a device.
// @retail 0x40c4e1
void c_node::hub_reset_done(long status, c_node *node)
{
	usb_port_reset_done(status, node);
}

// The driver has let go of the node: reports the change and frees node and address.
// @retail 0x40c4e6
void c_node::detach_done()
{
	if (type_index != 0xff)
	{
		s_public_type *public_type = driver->types[type_index];
		if (public_type != 0)
			input_device_changed(public_type, slot, 0);
	}
	if (type == NODE_INTERFACE)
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

// Tells the drivers of a device that it is gone.
// @retail 0x40c55c
void __stdcall usb_detach(c_node *node)
{
	if (node->type == NODE_COMPOSITE)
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

// The current device is finished: takes the next one from the queue.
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
		g_usb_nodes.tries = g_usb_nodes.current->address;
		g_usb_nodes.state = 0x80;
		g_usb_nodes.current->type = NODE_CURRENT;
		g_usb_nodes.current->next = 0;
		g_usb_nodes.current->address = 0;
		LARGE_INTEGER now;
		KeQuerySystemTime(&now);
		if (now.QuadPart > g_usb_nodes.current->time.QuadPart)
			usb_reset_port();
		else
		{
			g_usb_nodes.timer_state = 0;
			KeSetTimer(&g_usb_nodes.timer, g_usb_nodes.current->time, &g_usb_nodes.dpc);
		}
	}
}

// The device behind a port is gone, also if it is still in the queue or being enumerated.
// @retail 0x40c65d
void c_node::device_removed(byte in_port)
{
	c_node *node = find_child(in_port);
	if (node != 0)
	{
		remove_child(node);
		if (node->type == NODE_WAITING)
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

// Treats a device that no longer answers as if it was taken out and put in again.
// @retail 0x40c6d4
void c_node::reset_device()
{
	c_node *device;
	if (type == NODE_INTERFACE)
		device = get_parent();
	else
		device = this;
	c_node *hub = device->get_parent();
	if (hub != 0)
	{
		byte number = device->port & 0x7f;
		hub->device_removed(number);
		hub->device_connected(number, 5);
	}
}

// The enumeration of this device failed: tries again if tries are left.
// @retail 0x40c719
void c_node::give_up_or_retry()
{
	byte tries = 0;
	byte number = 0;
	c_node *hub = 0;
	g_usb_nodes.state = 10;
	if (!g_usb_nodes.removed)
	{
		hub = get_parent();
		hub->remove_child(this);
		if (g_usb_nodes.tries)
		{
			tries = g_usb_nodes.tries;
			number = port & 0x7f;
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

// @retail 0x40c79a
void __stdcall usb_root_port_removed(s_host *host, byte port)
{
	((s_controller *)host - 1)->root->device_removed(port);
}

// @retail 0x40c7ad
void c_node::port_disabled(long status, c_node *node)
{
	g_usb_nodes.state = 9;
	if (status < 0 && !g_usb_nodes.removed)
		node->address = 0;
	if (g_usb_nodes.removed)
		g_usb_nodes.tries = 0;
	node->give_up_or_retry();
}

// The enumeration failed: disables the port, then tries again or gives up.
// @retail 0x40c7e0
void __stdcall usb_disable_port(s_request *, void *context)
{
	g_usb_nodes.state = 8;
	if (!g_usb_nodes.removed)
	{
		c_node *node = (c_node *)context;
		c_node *hub = node->get_parent();
		if (hub->type == NODE_ROOT)
		{
			ohci_disable_root_port(HOST(node->controller), node->port & 0x7f);
			node->port_disabled(0, node);
		}
		else
			usb_hub_set_port(hub, node->port & ~0x80, node, 1);
	}
	else
	{
		g_usb_nodes.tries = 0;
		((c_node *)context)->give_up_or_retry();
	}
}

// Closes the control endpoint, after success to open it again at the new address.
// @retail 0x40c84d
void __stdcall usb_close_address_zero(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.state = 3;
	if (request->status >= 0 && !g_usb_nodes.removed)
		g_usb_nodes.request.done = usb_address_closed;
	else
		g_usb_nodes.request.done = usb_disable_port;
	c_node *node = (c_node *)context;
	g_usb_nodes.request.size = 0x1c;
	g_usb_nodes.request.function = USB_CLOSE;
	ohci_dispatch_request(HOST(node->controller), &g_usb_nodes.request);
	node->endpoint = 0;
}

// The driver has taken the device or refused it: goes on with the next interface or the next device.
// @retail 0x40c8b2
void c_node::attach_done(long status)
{
	long again = 1;
	g_usb_nodes.state = 7;
	if (status < 0)
	{
		if (status == USB_NOT_SUPPORTED)
			again = 0;
		driver = 0;
	}
	else if (type_index != 0xff)
	{
		s_public_type *public_type = driver->types[type_index];
		if (public_type != 0)
			input_device_changed(public_type, slot, 1);
	}
	if (type != NODE_DEVICE && type != NODE_HUB)
	{
		c_node *node = this;
		void *old_endpoint = endpoint;
		endpoint = 0;
		request_callback done = usb_enumerate_next;
		if (type == NODE_INTERFACE)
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
				if (after != 0)
				{
					byte *descriptor = g_usb_nodes.interface_descriptor;
					do
						descriptor += *descriptor;
					while (descriptor[1] != 4);
					g_usb_nodes.interface_descriptor = descriptor;
					after->child = g_usb_nodes.interface_descriptor[2];
					u_kind kind;
					kind.class_code = g_usb_nodes.interface_descriptor[5];
					kind.subclass = g_usb_nodes.interface_descriptor[6];
					kind.protocol = g_usb_nodes.interface_descriptor[7];
					kind.type = 0x82;
					after->attach_driver(kind.value);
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
		g_usb_nodes.request.done = done;
		g_usb_nodes.request.endpoint = old_endpoint;
		g_usb_nodes.request.size = 0x1c;
		g_usb_nodes.request.function = USB_CLOSE;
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

// Looks for a driver by class and hands the node to it.
// @retail 0x40ca3e
void c_node::attach_driver(dword kind)
{
	set_slot();
	if (slot != 0x20)
	{
		driver = usb_find_driver(kind);
		if (driver != 0)
		{
			driver->attach(this);
			return;
		}
		attach_done(USB_NOT_SUPPORTED);
	}
	else
		attach_done(USB_NOT_SUPPORTED);
}

// The first 8 bytes of the device descriptor have arrived: sets the address.
// @retail 0x40ca72
void __stdcall usb_packet_size_read(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.state = 2;
	if (request->status >= 0 && !g_usb_nodes.removed)
	{
		if (request->length >= 8 && g_usb_nodes.device.packet_size <= 0x40 && g_usb_nodes.device.type == 1
			&& (g_usb_nodes.device.length == 8 || g_usb_nodes.device.length == 0x12))
		{
			c_node *node = (c_node *)context;
			node->packet_size = g_usb_nodes.device.packet_size;
			node->address = usb_take_address(node->controller);
			SET_NEXT_CONTROL(&g_usb_nodes.request, 0, 0, usb_close_address_zero, 0, 5, node->address, 0, 0);
			usb_start_enumeration_timer();
			ohci_dispatch_request(HOST(node->controller), &g_usb_nodes.request);
			return;
		}
		request->status = USB_FAILED;
	}
	usb_close_address_zero(request, context);
}

// The device is configured: makes a node for each interface and looks for the drivers.
// @retail 0x40cb4d
void __stdcall usb_configuration_set(s_request *request, c_node *node)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.state = 6;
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
				request->status = USB_NOT_SUPPORTED;
				usb_close_address_zero(request, node);
				return;
			}
		}
		while (descriptor[1] != 4);
		g_usb_nodes.interface_descriptor = descriptor;
		if (g_usb_nodes.header.interface_count != 1 && g_usb_nodes.most_interfaces != 0)
		{
			node->type = NODE_COMPOSITE;
			node->child = 0x80;
			for (dword i = 0; i < g_usb_nodes.header.interface_count && g_usb_nodes.most_interfaces > i; i++)
			{
				c_node *child = g_usb_nodes.take_node();
				if (child == 0)
					break;
				child->type = NODE_INTERFACE;
				child->port = node->port & 0x80 | (byte)i + 1;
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
			node->type = NODE_SINGLE;
		node->child = g_usb_nodes.interface_descriptor[2];
		u_kind kind;
		kind.class_code = g_usb_nodes.interface_descriptor[5];
		kind.subclass = g_usb_nodes.interface_descriptor[6];
		kind.protocol = g_usb_nodes.interface_descriptor[7];
		kind.type = 0x82;
		node->attach_driver(kind.value);
	}
	else
		usb_close_address_zero(request, node);
}

// Asks address 0 for the first 8 bytes of the device descriptor; they tell the size of a packet.
// @retail 0x40cc94
void __fastcall usb_ask_packet_size(c_node *node)
{
	s_host *host = HOST(node->controller);
	g_usb_nodes.state = 1;
	if (g_usb_nodes.removed)
	{
		usb_disable_port(0, node);
		return;
	}
	node->toggle = 0;
	s_request *request = &g_usb_nodes.request;
	SET_OPEN(&g_usb_nodes.request, 0, 0, 0, 8);
	g_usb_nodes.request.open.low_speed = node->port >> 7;
	g_usb_nodes.request.open.address = 0;
	ohci_dispatch_request(host, request);
	node->endpoint = g_usb_nodes.request.endpoint;
	SET_CONTROL_ON(&g_usb_nodes.request, node->endpoint, &g_usb_nodes.device, 8, 2, 0, usb_packet_size_read, node, 0x80, 6, 0x100, 0, 8);
	usb_start_enumeration_timer();
	ohci_dispatch_request(host, request);
}

// The configuration descriptor has arrived: selects it.
// @retail 0x40cd94
void __stdcall usb_configuration_read(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.state = 5;
	if (request->status >= 0 && !g_usb_nodes.removed)
	{
		if (g_usb_nodes.header.total_length > 0x50)
		{
			g_usb_nodes.tries = 0;
			request->status = USB_NOT_SUPPORTED;
			usb_close_address_zero(request, context);
		}
		else if (g_usb_nodes.header.total_length != request->length)
		{
			request->status = USB_WRONG_LENGTH;
			usb_close_address_zero(request, context);
		}
		else
		{
			SET_NEXT_CONTROL(&g_usb_nodes.request, 0, 0, (request_callback)usb_configuration_set, 0, 9, g_usb_nodes.header.value, 0, 0);
			usb_start_enumeration_timer();
			ohci_dispatch_request(HOST(((c_node *)context)->controller), &g_usb_nodes.request);
		}
	}
	else
		usb_close_address_zero(request, context);
}

// The device has its address: a device class goes to its driver, otherwise the configuration is read.
// @retail 0x40ce4d
void __fastcall usb_ask_configuration(s_request *, c_node *node)
{
	g_usb_nodes.state = 4;
	if (g_usb_nodes.removed)
	{
		usb_disable_port(0, node);
		return;
	}
	if (g_usb_nodes.device.class_code != 0)
	{
		node->type = g_usb_nodes.device.class_code != 9 ? 2 : 1;
		u_kind kind;
		kind.class_code = g_usb_nodes.device.class_code;
		kind.subclass = g_usb_nodes.device.subclass;
		kind.protocol = g_usb_nodes.device.protocol;
		kind.type = 0x81;
		node->attach_driver(kind.value);
		return;
	}
	s_request *request = &g_usb_nodes.request;
	SET_OPEN(&g_usb_nodes.request, 0, 0, 0, g_usb_nodes.device.packet_size);
	g_usb_nodes.request.open.low_speed = node->port >> 7;
	g_usb_nodes.request.open.address = node->address;
	ohci_dispatch_request(HOST(node->controller), request);
	node->endpoint = g_usb_nodes.request.endpoint;
	SET_CONTROL_ON(&g_usb_nodes.request, node->endpoint, &g_usb_nodes.header, 0x50, 2, 1, usb_configuration_read, node, 0x80, 6, 0x200, 0, 0x50);
	usb_start_enumeration_timer();
	ohci_dispatch_request(HOST(node->controller), request);
}

// Timer of the enumeration: a delay is over, or a request has taken too long.
// @retail 0x40cf98
void __stdcall usb_enumeration_timer(KDPC *, void *, void *, void *)
{
	switch (g_usb_nodes.timer_state)
	{
	case 0:
		usb_reset_port();
		break;
	case 1:
		ohci_cancel_request(HOST(g_usb_nodes.current->controller), &g_usb_nodes.request);
		break;
	case 2:
		usb_ask_packet_size(g_usb_nodes.current);
		break;
	case 3:
		usb_ask_configuration(&g_usb_nodes.request, g_usb_nodes.current);
		break;
	}
}
