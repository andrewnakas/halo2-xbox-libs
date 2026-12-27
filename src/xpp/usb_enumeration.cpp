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

void __stdcall configuration_read_40cd94(s_request *request, void *context);

// Gives a request of the enumeration five seconds.
void __fastcall start_enumeration_timer_40c359()
{
	usb_nodes_484090.timer_state = 1;
	start_timer(&usb_nodes_484090.timer, -50000000, &usb_nodes_484090.dpc);
}

// The port is reset: the device gets 10 ms, then it is asked for its descriptor.
void __stdcall port_reset_done_40c37b(long status, void *context)
{
	usb_nodes_484090.state = 0x81;
	if (status < 0)
		disable_port_40c7e0(0, context);
	else
	{
		if (status == 0x1000000)
			((c_node *)context)->port |= 0x80;
		usb_nodes_484090.timer_state = 2;
		start_timer(&usb_nodes_484090.timer, -100000, &usb_nodes_484090.dpc);
	}
}

// The endpoint of address 0 is closed: the device gets 2 ms to take its new address.
void __stdcall address_closed_40c3cc(s_request *, void *)
{
	usb_nodes_484090.state = 0x84;
	usb_nodes_484090.timer_state = 3;
	start_timer(&usb_nodes_484090.timer, -20000, &usb_nodes_484090.dpc);
}

// Takes a free device address, 1 to 127; 0 if there is none.
byte __fastcall take_address_40c3f7(s_controller *controller)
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

void __fastcall free_address_40c428(s_controller *controller, byte address)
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
void hub_active_40c45c()
{
	usb_nodes_484090.active_hubs++;
}

// One hub less is busy.
void hub_idle_40c463()
{
	usb_nodes_484090.active_hubs--;
}

void __stdcall root_port_connected_40c46a(s_host *host, byte port)
{
	((s_controller *)host - 1)->root->device_connected_40c295(port, 5);
}

// First step: resets the port of the current device.
void reset_port_40c47f()
{
	c_node *node = usb_nodes_484090.current;
	s_host *host = HOST(node->controller);
	if (usb_nodes_484090.removed)
	{
		disable_port_40c7e0(0, node);
		return;
	}
	usb_nodes_484090.state = 0;
	c_node *hub = node->get_parent_40b0d2();
	if (hub->type == NODE_ROOT)
		reset_root_port_40ea9c(host, node->port & 0x7f, port_reset_done_40c37b, node);
	else
		set_hub_port_40e092(hub, node->port & ~0x80, node, 0);
}

// A hub has reset the port of a device.
void c_node::hub_reset_done_40c4e1(long status, c_node *node)
{
	port_reset_done_40c37b(status, node);
}

// The driver has let go of the node: reports the change and frees node and address.
void c_node::detach_done_40c4e6()
{
	if (type_index != 0xff)
	{
		s_public_type *public_type = driver->types[type_index];
		if (public_type != 0)
			device_changed_409862(public_type, slot, 0);
	}
	if (type == NODE_INTERFACE)
	{
		c_node *device = get_parent_40b0d2();
		if (!device->remove_child_40b40e(this))
		{
			free_address_40c428(device->controller, device->address);
			usb_nodes_484090.free_node_40c263(device);
		}
	}
	else if (address != 0)
		free_address_40c428(controller, address);
	usb_nodes_484090.free_node_40c263(this);
}

// Tells the drivers of a device that it is gone.
void __stdcall detach_40c55c(c_node *node)
{
	if (node->type == NODE_COMPOSITE)
	{
		c_node *child = node->get_child_40b0e9();
		while (child != 0)
		{
			c_node *next = child->get_sibling_40b100();
			if (child->driver != 0)
				child->driver->detach(child);
			else
				child->detach_done_40c4e6();
			child = next;
		}
	}
	else if (node->driver != 0)
		node->driver->detach(node);
	else
		node->detach_done_40c4e6();
}

// The current device is finished: takes the next one from the queue.
void __stdcall enumerate_next_40c5ae(s_request *, void *context)
{
	if (usb_nodes_484090.removed)
		detach_40c55c((c_node *)context);
	usb_nodes_484090.removed = 0;
	if (usb_nodes_484090.waiting == 0)
	{
		usb_nodes_484090.current = 0;
		usb_nodes_484090.busy = 0;
	}
	else
	{
		usb_nodes_484090.current = usb_nodes_484090.waiting;
		usb_nodes_484090.waiting = usb_nodes_484090.current->next;
		usb_nodes_484090.tries = usb_nodes_484090.current->address;
		usb_nodes_484090.state = 0x80;
		usb_nodes_484090.current->type = NODE_CURRENT;
		usb_nodes_484090.current->next = 0;
		usb_nodes_484090.current->address = 0;
		LARGE_INTEGER now;
		KeQuerySystemTime(&now);
		if (now.QuadPart > usb_nodes_484090.current->time.QuadPart)
			reset_port_40c47f();
		else
		{
			usb_nodes_484090.timer_state = 0;
			KeSetTimer(&usb_nodes_484090.timer, usb_nodes_484090.current->time, &usb_nodes_484090.dpc);
		}
	}
}

// The device behind a port is gone, also if it is still in the queue or being enumerated.
void c_node::device_removed_40c65d(byte in_port)
{
	c_node *node = find_child_40b395(in_port);
	if (node != 0)
	{
		remove_child_40b40e(node);
		if (node->type == NODE_WAITING)
		{
			if (usb_nodes_484090.waiting == node)
				usb_nodes_484090.waiting = node->next;
			else
			{
				c_node *before = usb_nodes_484090.waiting;
				while (node != before->next)
					before = before->next;
				before->next = node->next;
			}
			node->next = 0;
			usb_nodes_484090.free_node_40c263(node);
		}
		else if (usb_nodes_484090.busy && usb_nodes_484090.current == node)
			usb_nodes_484090.removed = 1;
		else
			detach_40c55c(node);
	}
}

// Treats a device that no longer answers as if it was taken out and put in again.
void c_node::reset_device_40c6d4()
{
	c_node *device;
	if (type == NODE_INTERFACE)
		device = get_parent_40b0d2();
	else
		device = this;
	c_node *hub = device->get_parent_40b0d2();
	if (hub != 0)
	{
		byte number = device->port & 0x7f;
		hub->device_removed_40c65d(number);
		hub->device_connected_40c295(number, 5);
	}
}

// The enumeration of this device failed: tries again if tries are left.
void c_node::give_up_or_retry_40c719()
{
	byte tries = 0;
	byte number = 0;
	c_node *hub = 0;
	usb_nodes_484090.state = 10;
	if (!usb_nodes_484090.removed)
	{
		hub = get_parent_40b0d2();
		hub->remove_child_40b40e(this);
		if (usb_nodes_484090.tries)
		{
			tries = usb_nodes_484090.tries;
			number = port & 0x7f;
		}
	}
	if (address != 0)
		free_address_40c428(controller, address);
	usb_nodes_484090.free_node_40c263(this);
	if (tries)
		hub->device_connected_40c295(number, tries - 1);
	usb_nodes_484090.removed = 0;
	enumerate_next_40c5ae(0, this);
}

void __stdcall root_port_removed_40c79a(s_host *host, byte port)
{
	((s_controller *)host - 1)->root->device_removed_40c65d(port);
}

void c_node::port_disabled_40c7ad(long status, c_node *node)
{
	usb_nodes_484090.state = 9;
	if (status < 0 && !usb_nodes_484090.removed)
		node->address = 0;
	if (usb_nodes_484090.removed)
		usb_nodes_484090.tries = 0;
	node->give_up_or_retry_40c719();
}

// The enumeration failed: disables the port, then tries again or gives up.
void __stdcall disable_port_40c7e0(s_request *, void *context)
{
	usb_nodes_484090.state = 8;
	if (!usb_nodes_484090.removed)
	{
		c_node *node = (c_node *)context;
		c_node *hub = node->get_parent_40b0d2();
		if (hub->type == NODE_ROOT)
		{
			disable_root_port_40eae9(HOST(node->controller), node->port & 0x7f);
			node->port_disabled_40c7ad(0, node);
		}
		else
			set_hub_port_40e092(hub, node->port & ~0x80, node, 1);
	}
	else
	{
		usb_nodes_484090.tries = 0;
		((c_node *)context)->give_up_or_retry_40c719();
	}
}

// Closes the control endpoint, after success to open it again at the new address.
void __stdcall close_address_zero_40c84d(s_request *request, void *context)
{
	KeCancelTimer(&usb_nodes_484090.timer);
	usb_nodes_484090.state = 3;
	if (request->status >= 0 && !usb_nodes_484090.removed)
		usb_nodes_484090.request.done = address_closed_40c3cc;
	else
		usb_nodes_484090.request.done = disable_port_40c7e0;
	c_node *node = (c_node *)context;
	usb_nodes_484090.request.size = 0x1c;
	usb_nodes_484090.request.function = USB_CLOSE;
	dispatch_request_40dc12(HOST(node->controller), &usb_nodes_484090.request);
	node->endpoint = 0;
}

// The driver has taken the device or refused it: goes on with the next interface or the next device.
void c_node::attach_done_40c8b2(long status)
{
	long again = 1;
	usb_nodes_484090.state = 7;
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
			device_changed_409862(public_type, slot, 1);
	}
	if (type != NODE_DEVICE && type != NODE_HUB)
	{
		c_node *node = this;
		void *old_endpoint = endpoint;
		endpoint = 0;
		request_callback done = enumerate_next_40c5ae;
		if (type == NODE_INTERFACE)
		{
			c_node *after = get_sibling_40b100();
			node = get_parent_40b0d2();
			if (!usb_nodes_484090.removed)
			{
				if (driver == 0)
				{
					node->remove_child_40b40e(this);
					usb_nodes_484090.free_node_40c263(this);
					if (node->get_child_40b0e9() == 0)
					{
						usb_nodes_484090.tries = 0;
						disable_port_40c7e0(0, node);
						return;
					}
				}
				if (after != 0)
				{
					byte *descriptor = usb_nodes_484090.interface_descriptor;
					do
						descriptor += *descriptor;
					while (descriptor[1] != 4);
					usb_nodes_484090.interface_descriptor = descriptor;
					after->child = usb_nodes_484090.interface_descriptor[2];
					u_kind kind;
					kind.class_code = usb_nodes_484090.interface_descriptor[5];
					kind.subclass = usb_nodes_484090.interface_descriptor[6];
					kind.protocol = usb_nodes_484090.interface_descriptor[7];
					kind.type = 0x82;
					after->attach_driver_40ca3e(kind.value);
					return;
				}
			}
		}
		else if (status < 0)
		{
			if (!again)
				usb_nodes_484090.tries = 0;
			done = disable_port_40c7e0;
		}
		usb_nodes_484090.request.done = done;
		usb_nodes_484090.request.endpoint = old_endpoint;
		usb_nodes_484090.request.size = 0x1c;
		usb_nodes_484090.request.function = USB_CLOSE;
		usb_nodes_484090.request.context = node;
		dispatch_request_40dc12(HOST(node->controller), &usb_nodes_484090.request);
	}
	else if (status < 0)
	{
		if (!again)
			usb_nodes_484090.tries = 0;
		disable_port_40c7e0(0, this);
	}
	else
		enumerate_next_40c5ae(0, this);
}

// Looks for a driver by class and hands the node to it.
void c_node::attach_driver_40ca3e(dword kind)
{
	set_slot_40b60b();
	if (slot != 0x20)
	{
		driver = find_driver_40b09d(kind);
		if (driver != 0)
		{
			driver->attach(this);
			return;
		}
		attach_done_40c8b2(USB_NOT_SUPPORTED);
	}
	else
		attach_done_40c8b2(USB_NOT_SUPPORTED);
}

// The first 8 bytes of the device descriptor have arrived: sets the address.
void __stdcall packet_size_read_40ca72(s_request *request, void *context)
{
	KeCancelTimer(&usb_nodes_484090.timer);
	usb_nodes_484090.state = 2;
	if (request->status >= 0 && !usb_nodes_484090.removed)
	{
		if (request->length >= 8 && usb_nodes_484090.device.packet_size <= 0x40 && usb_nodes_484090.device.type == 1
			&& (usb_nodes_484090.device.length == 8 || usb_nodes_484090.device.length == 0x12))
		{
			c_node *node = (c_node *)context;
			node->packet_size = usb_nodes_484090.device.packet_size;
			node->address = take_address_40c3f7(node->controller);
			SET_NEXT_CONTROL(&usb_nodes_484090.request, 0, 0, close_address_zero_40c84d, 0, 5, node->address, 0, 0);
			start_enumeration_timer_40c359();
			dispatch_request_40dc12(HOST(node->controller), &usb_nodes_484090.request);
			return;
		}
		request->status = USB_FAILED;
	}
	close_address_zero_40c84d(request, context);
}

// The device is configured: makes a node for each interface and looks for the drivers.
void __stdcall configuration_set_40cb4d(s_request *request, c_node *node)
{
	KeCancelTimer(&usb_nodes_484090.timer);
	usb_nodes_484090.state = 6;
	if (request->status >= 0 && !usb_nodes_484090.removed)
	{
		node->toggle = 0;
		byte *descriptor = usb_nodes_484090.configuration;
		do
		{
			descriptor += *descriptor;
			if (descriptor >= usb_nodes_484090.configuration + sizeof(usb_nodes_484090.configuration) || *descriptor == 0)
			{
				usb_nodes_484090.tries = 0;
				request->status = USB_NOT_SUPPORTED;
				close_address_zero_40c84d(request, node);
				return;
			}
		}
		while (descriptor[1] != 4);
		usb_nodes_484090.interface_descriptor = descriptor;
		if (usb_nodes_484090.header.interface_count != 1 && usb_nodes_484090.most_interfaces != 0)
		{
			node->type = NODE_COMPOSITE;
			node->child = 0x80;
			for (dword i = 0; i < usb_nodes_484090.header.interface_count && usb_nodes_484090.most_interfaces > i; i++)
			{
				c_node *child = usb_nodes_484090.take_node_40aff0();
				if (child == 0)
					break;
				child->type = NODE_INTERFACE;
				child->port = node->port & 0x80 | (byte)i + 1;
				child->address = node->address;
				child->endpoint = node->endpoint;
				child->controller = node->controller;
				child->packet_size = node->packet_size;
				child->toggle = node->toggle;
				node->add_child_40b3c6(child);
			}
			node->endpoint = 0;
			node = node->get_child_40b0e9();
		}
		else
			node->type = NODE_SINGLE;
		node->child = usb_nodes_484090.interface_descriptor[2];
		u_kind kind;
		kind.class_code = usb_nodes_484090.interface_descriptor[5];
		kind.subclass = usb_nodes_484090.interface_descriptor[6];
		kind.protocol = usb_nodes_484090.interface_descriptor[7];
		kind.type = 0x82;
		node->attach_driver_40ca3e(kind.value);
	}
	else
		close_address_zero_40c84d(request, node);
}

// Asks address 0 for the first 8 bytes of the device descriptor; they tell the size of a packet.
void __fastcall ask_packet_size_40cc94(c_node *node)
{
	s_host *host = HOST(node->controller);
	usb_nodes_484090.state = 1;
	if (usb_nodes_484090.removed)
	{
		disable_port_40c7e0(0, node);
		return;
	}
	node->toggle = 0;
	s_request *request = &usb_nodes_484090.request;
	SET_OPEN(&usb_nodes_484090.request, 0, 0, 0, 8);
	usb_nodes_484090.request.open.low_speed = node->port >> 7;
	usb_nodes_484090.request.open.address = 0;
	dispatch_request_40dc12(host, request);
	node->endpoint = usb_nodes_484090.request.endpoint;
	SET_CONTROL_ON(&usb_nodes_484090.request, node->endpoint, &usb_nodes_484090.device, 8, 2, 0, packet_size_read_40ca72, node, 0x80, 6, 0x100, 0, 8);
	start_enumeration_timer_40c359();
	dispatch_request_40dc12(host, request);
}

// The configuration descriptor has arrived: selects it.
void __stdcall configuration_read_40cd94(s_request *request, void *context)
{
	KeCancelTimer(&usb_nodes_484090.timer);
	usb_nodes_484090.state = 5;
	if (request->status >= 0 && !usb_nodes_484090.removed)
	{
		if (usb_nodes_484090.header.total_length > 0x50)
		{
			usb_nodes_484090.tries = 0;
			request->status = USB_NOT_SUPPORTED;
			close_address_zero_40c84d(request, context);
		}
		else if (usb_nodes_484090.header.total_length != request->length)
		{
			request->status = USB_WRONG_LENGTH;
			close_address_zero_40c84d(request, context);
		}
		else
		{
			SET_NEXT_CONTROL(&usb_nodes_484090.request, 0, 0, (request_callback)configuration_set_40cb4d, 0, 9, usb_nodes_484090.header.value, 0, 0);
			start_enumeration_timer_40c359();
			dispatch_request_40dc12(HOST(((c_node *)context)->controller), &usb_nodes_484090.request);
		}
	}
	else
		close_address_zero_40c84d(request, context);
}

// The device has its address: a device class goes to its driver, otherwise the configuration is read.
void __fastcall ask_configuration_40ce4d(s_request *, c_node *node)
{
	usb_nodes_484090.state = 4;
	if (usb_nodes_484090.removed)
	{
		disable_port_40c7e0(0, node);
		return;
	}
	if (usb_nodes_484090.device.class_code != 0)
	{
		node->type = usb_nodes_484090.device.class_code != 9 ? 2 : 1;
		u_kind kind;
		kind.class_code = usb_nodes_484090.device.class_code;
		kind.subclass = usb_nodes_484090.device.subclass;
		kind.protocol = usb_nodes_484090.device.protocol;
		kind.type = 0x81;
		node->attach_driver_40ca3e(kind.value);
		return;
	}
	s_request *request = &usb_nodes_484090.request;
	SET_OPEN(&usb_nodes_484090.request, 0, 0, 0, usb_nodes_484090.device.packet_size);
	usb_nodes_484090.request.open.low_speed = node->port >> 7;
	usb_nodes_484090.request.open.address = node->address;
	dispatch_request_40dc12(HOST(node->controller), request);
	node->endpoint = usb_nodes_484090.request.endpoint;
	SET_CONTROL_ON(&usb_nodes_484090.request, node->endpoint, &usb_nodes_484090.header, 0x50, 2, 1, configuration_read_40cd94, node, 0x80, 6, 0x200, 0, 0x50);
	start_enumeration_timer_40c359();
	dispatch_request_40dc12(HOST(node->controller), request);
}

// Timer of the enumeration: a delay is over, or a request has taken too long.
void __stdcall enumeration_timer_40cf98(KDPC *, void *, void *, void *)
{
	switch (usb_nodes_484090.timer_state)
	{
	case 0:
		reset_port_40c47f();
		break;
	case 1:
		cancel_host_request_40daa1(HOST(usb_nodes_484090.current->controller), &usb_nodes_484090.request);
		break;
	case 2:
		ask_packet_size_40cc94(usb_nodes_484090.current);
		break;
	case 3:
		ask_configuration_40ce4d(&usb_nodes_484090.request, usb_nodes_484090.current);
		break;
	}
}
