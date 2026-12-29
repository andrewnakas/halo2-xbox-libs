// Enumeration: gets to know new devices, one at a time, and hands them to their drivers; and what happens when a device is
// taken out. Begin with c_node::device_connected in usb_nodes.cpp, which starts the timer of the enumeration. From then on each
// step ends with a request or a timer that calls the next one:
//   usb_reset_port                  resets the port, and usb_port_reset_done waits a little
//   usb_ask_packet_size             asks address 0 for the first bytes of the device descriptor
//   usb_packet_size_read            gives the device an address of its own
//   usb_close_enumeration_endpoint  closes the endpoint at address 0, and usb_address_zero_closed waits a little
//   usb_ask_configuration           a device with a class of its own: goes on with attach_driver. Else asks for the configuration
//   usb_configuration_read          selects the configuration
//   usb_configuration_set           makes nodes for the interfaces
//   c_node::attach_driver           calls the driver, for one interface after the other; it answers with c_node::attach_done
//   usb_enumerate_next              takes the next device
// After a failure: usb_disable_port, c_node::port_disabled, c_node::give_up_or_retry. A removal begins with
// c_node::device_removed, and the driver ends it with c_node::detach_done. A device that is taken out while it is being
// enumerated is only marked, and the next step sees that.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

// What usb_find_driver looks for: the class of a device or of an interface. Drivers are found by the first two fields alone.
union u_driver_key
{
	dword value;
	struct { byte kind, class_code, subclass, protocol; };     // kind: k_driver_of_devices or k_driver_of_interfaces
};
CHECK_SIZE(u_driver_key, 0x4);

#define k_first_packet_size 8             // each device can take a packet of this size
#define k_control_packet_most 0x40        // the largest one that a control endpoint may have (USB)
#define k_device_descriptor_size 0x12     // of the whole one
#define k_address_count 0x80

// Fills the request for another control transfer to the same device: size, function, endpoint, direction and context stay as
// they are.
#define SET_NEXT_CONTROL(r, buffer_, length_, done_, setup_type_, setup_request_, value_, index_, setup_length_) \
	((r)->done = (done_), (r)->buffer = (buffer_), (r)->length = (length_), \
	(r)->setup.type = (setup_type_), (r)->setup.request = (setup_request_), (r)->setup.value = (value_), (r)->setup.index = (index_), \
	(r)->setup.length = (setup_length_))


// The descriptor of the interface whose driver is asked.
#define CURRENT_INTERFACE ((s_interface_descriptor *)g_usb_nodes.interface_descriptor)

// Looks for the driver of the current interface and hands it `node`, which stands for the interface.
__forceinline void attach_interface(c_node *node)
{
	node->own_interface = CURRENT_INTERFACE->number;
	u_driver_key key;
	key.class_code = CURRENT_INTERFACE->class_code;
	key.subclass = CURRENT_INTERFACE->subclass;
	key.protocol = CURRENT_INTERFACE->protocol;
	key.kind = k_driver_of_interfaces;
	node->attach_driver(key.value);
}

// Gives a request of the enumeration five seconds. Then it is cancelled, which counts as a failure of the device.
// @retail 0x40c359
void __fastcall usb_start_enumeration_timer()
{
	g_usb_nodes.timer_purpose = k_enumeration_timer_request;
	start_timer(&g_usb_nodes.timer, -MILLISECONDS(5000), &g_usb_nodes.dpc);
}

// Gives a device 10 ms after the reset of its port; then usb_ask_packet_size has its turn. `status` tells how the reset went:
// k_usb_reset_low_speed if the device is a slow one, 0 if it is not. If the reset has failed, the port is disabled.
// @retail 0x40c37b
void __stdcall usb_port_reset_done(long status, void *context)
{
	g_usb_nodes.stage = k_stage_after_reset;
	if (status < 0)
		usb_disable_port(0, context);
	else
	{
		if (status == k_usb_reset_low_speed)
			((c_node *)context)->port |= k_node_low_speed;
		g_usb_nodes.timer_purpose = k_enumeration_timer_reset;
		start_timer(&g_usb_nodes.timer, -MILLISECONDS(10), &g_usb_nodes.dpc);
	}
}

// Gives the device 2 ms to take its new address, now that the endpoint of address 0 is closed. Then usb_ask_configuration has
// its turn.
// @retail 0x40c3cc
void __stdcall usb_address_zero_closed(s_request *, void *)
{
	g_usb_nodes.stage = k_stage_after_address;
	g_usb_nodes.timer_purpose = k_enumeration_timer_address;
	start_timer(&g_usb_nodes.timer, -MILLISECONDS(2), &g_usb_nodes.dpc);
}

// Takes a free device address, 1 to 127, and returns it; 0 if there is none.
// @retail 0x40c3f7
byte __fastcall usb_take_address(s_controller *controller)
{
	byte index = 0;
	dword mask = 1;
	byte address;
	for (address = 1; address < k_address_count; address++)
	{
		if (!(controller->used_addresses[index] & mask))
		{
			controller->used_addresses[index] |= mask;
			break;
		}
		mask <<= 1;
		if (mask == 0)                    // the next dword
		{
			index++;
			mask = 1;
		}
	}
	address &= k_address_count - 1;       // makes 0 of 128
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
	controller->used_addresses[index] &= ~(1 << address);
}

// Counts one more external hub as active.
// @retail 0x40c45c
void usb_hub_count_active()
{
	g_usb_nodes.active_hubs++;
}

// Counts one external hub less as active.
// @retail 0x40c463
void usb_hub_count_idle()
{
	g_usb_nodes.active_hubs--;
}

// Has a device enumerated that was connected to a port of the root hub.
// @retail 0x40c46a
void __stdcall usb_root_port_connected(s_host *host, byte port)
{
	CONTROLLER(host)->root->device_connected(port, k_enumeration_retries);
}

// Resets the port of the current device, the first step of the enumeration. usb_port_reset_done goes on. If the device was
// taken out meanwhile, usb_disable_port gives it up.
// @retail 0x40c47f
void usb_reset_port()
{
	c_node *node = g_usb_nodes.current;
	s_host *host = HOST(node->controller);
	if (g_usb_nodes.current_removed)
	{
		usb_disable_port(0, node);
		return;
	}
	g_usb_nodes.stage = k_stage_reset;
	c_node *hub = node->get_parent();
	if (hub->type == k_node_root)
		ohci_reset_root_port(host, node->port & k_node_port, usb_port_reset_done, node);
	else
		usb_hub_set_port(hub, node->port & ~k_node_low_speed, node, 0);     // 0 = reset it
}

// Tells the enumeration that an external hub has reset the port of the device `node`, or that this has failed.
// @retail 0x40c4e1
void c_node::hub_reset_done(long status, c_node *node)
{
	usb_port_reset_done(status, node);
}

// Ends the removal of a device: the driver calls this when it has closed everything. Notes the change for the title and frees
// the node and the address. Interfaces share the node and the address of their device, so these are freed with the last
// interface.
// @retail 0x40c4e6
void c_node::detach_done()
{
	if (type_index != k_type_index_none)
	{
		s_device_type *device_type = driver->types[type_index];
		if (device_type != 0)
			input_device_changed(device_type, slot, 0);
	}
	if (type == k_node_interface)
	{
		c_node *device = get_parent();
		if (!device->remove_child(this))  // this was the last one
		{
			usb_free_address(device->controller, device->address);
			g_usb_nodes.free_node(device);
		}
	}
	else if (address != 0)
		usb_free_address(controller, address);
	g_usb_nodes.free_node(this);
}

// Tells the drivers of a device that it is gone. They answer with detach_done when they have closed everything. What has no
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

// Ends the enumeration of the current device, `context`, after a success as after a failure, and takes the next one from the
// queue. If the current one was taken out meanwhile, its drivers are told first. The next one begins with the reset of its
// port, at once if its k_settle_time is over already.
// @retail 0x40c5ae
void __stdcall usb_enumerate_next(s_request *, void *context)
{
	if (g_usb_nodes.current_removed)
		usb_detach((c_node *)context);
	g_usb_nodes.current_removed = 0;
	if (g_usb_nodes.waiting == 0)
	{
		g_usb_nodes.current = 0;
		g_usb_nodes.busy = 0;
	}
	else
	{
		g_usb_nodes.current = g_usb_nodes.waiting;
		g_usb_nodes.waiting = g_usb_nodes.current->next;
		g_usb_nodes.retries_left = g_usb_nodes.current->waiting_retries;
		g_usb_nodes.stage = k_stage_settle;
		g_usb_nodes.current->type = k_node_current;
		g_usb_nodes.current->next = 0;
		g_usb_nodes.current->address = 0;
		LARGE_INTEGER now;
		KeQuerySystemTime(&now);
		if (now.QuadPart > g_usb_nodes.current->time.QuadPart)
			usb_reset_port();
		else
		{
			g_usb_nodes.timer_purpose = k_enumeration_timer_settle;
			KeSetTimer(&g_usb_nodes.timer, g_usb_nodes.current->time, &g_usb_nodes.dpc);
		}
	}
}

// Removes the device behind a port of this hub. One that still waits for its enumeration is only taken out of the queue; one
// that is being enumerated is marked, and the enumeration drops it at its next step; the drivers of any other are told. Does
// nothing if no device is known at the port.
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
			g_usb_nodes.current_removed = 1;
		else
			usb_detach(node);
	}
}

// Enumerates a device anew that no longer answers, as if it was taken out and put in again. For an interface this is done with
// the whole device. Drivers call this when they give up.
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
		hub->device_connected(number, k_enumeration_retries);
	}
}

// Ends the enumeration of a device that has failed: frees its node and its address. If tries are left and it is still there, it
// is connected again with one try less. Then the next device has its turn.
// @retail 0x40c719
void c_node::give_up_or_retry()
{
	byte tries = 0;
	byte number = 0;                      // of the port
	c_node *hub = 0;
	g_usb_nodes.stage = k_stage_failed;
	if (!g_usb_nodes.current_removed)
	{
		hub = get_parent();
		hub->remove_child(this);
		if (g_usb_nodes.retries_left)
		{
			tries = g_usb_nodes.retries_left;
			number = port & k_node_port;
		}
	}
	if (address != 0)
		usb_free_address(controller, address);
	g_usb_nodes.free_node(this);
	if (tries)
		hub->device_connected(number, tries - 1);
	g_usb_nodes.current_removed = 0;
	usb_enumerate_next(0, this);
}

// Removes the device at a port of the root hub.
// @retail 0x40c79a
void __stdcall usb_root_port_removed(s_host *host, byte port)
{
	CONTROLLER(host)->root->device_removed(port);
}

// Gives a device that has failed another try, or gives it up; its port is disabled now, or `status` says that this has failed
// as well. In that case the device may still answer to its address, which must not be given to another one: the node forgets
// it, so that give_up_or_retry does not free it. A device that was taken out gets no more tries.
// @retail 0x40c7ad
void c_node::port_disabled(long status, c_node *node)
{
	g_usb_nodes.stage = k_stage_disabled;
	if (status < 0 && !g_usb_nodes.current_removed)
		node->address = 0;
	if (g_usb_nodes.current_removed)
		g_usb_nodes.retries_left = 0;
	node->give_up_or_retry();
}

// Disables the port of a device whose enumeration has failed. Then port_disabled tries it again or gives up. If the device was
// taken out there is nothing to disable, and it is given up at once.
// @retail 0x40c7e0
void __stdcall usb_disable_port(s_request *, void *context)
{
	g_usb_nodes.stage = k_stage_disable;
	if (!g_usb_nodes.current_removed)
	{
		c_node *node = (c_node *)context;
		c_node *hub = node->get_parent();
		if (hub->type == k_node_root)
		{
			ohci_disable_root_port(HOST(node->controller), node->port & k_node_port);
			node->port_disabled(0, node);
		}
		else
			usb_hub_set_port(hub, node->port & ~k_node_low_speed, node, 1);     // 1 = disable it
	}
	else
	{
		g_usb_nodes.retries_left = 0;
		((c_node *)context)->give_up_or_retry();
	}
}

// Closes the control endpoint of the enumeration. This is the next step after a new address was sent, because the endpoint
// belongs to address 0; then usb_address_zero_closed goes on. It is also the first step after each failure, and then the port
// is disabled.
// @retail 0x40c84d
void __stdcall usb_close_enumeration_endpoint(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.stage = k_stage_close;
	if (request->status >= 0 && !g_usb_nodes.current_removed)
		g_usb_nodes.request.done = usb_address_zero_closed;
	else
		g_usb_nodes.request.done = usb_disable_port;
	c_node *node = (c_node *)context;
	// The endpoint is still in the request. As in the original close.toggle is not set: after a failure it is the buffer of the last
	// transfer, and one bit of what stands there is changed. By then nobody needs that any more.
	g_usb_nodes.request.size = sizeof(s_close_request);
	g_usb_nodes.request.function = k_usb_close;
	ohci_dispatch_request(HOST(node->controller), &g_usb_nodes.request);
	node->endpoint = 0;
}

// Takes the driver's answer: 0 = it has taken the device or interface, below 0 = it has refused it, and with
// k_usb_not_supported another try is no use. This ends in one of these ways:
//   an interface with others behind it     their turn comes, one after the other. One that was refused loses its node
//   all interfaces were refused            the port is disabled, without another try
//   it was the last interface              the control endpoint of the enumeration is closed, then the next device begins
//   the only interface was taken           the same
//   the only interface was refused         the endpoint is closed and the port disabled; another try, unless that is no use
//   a driver took the whole device         the next device begins at once: the enumeration has no endpoint open
//   a driver refused the whole device      the port is disabled; another try, unless that is no use
// @retail 0x40c8b2
void c_node::attach_done(long status)
{
	long again = 1;
	g_usb_nodes.stage = k_stage_attached;
	// a device that is taken is noted for the title
	if (status < 0)
	{
		if (status == k_usb_not_supported)
			again = 0;
		driver = 0;
	}
	else if (type_index != k_type_index_none)
	{
		s_device_type *device_type = driver->types[type_index];
		if (device_type != 0)
			input_device_changed(device_type, slot, 1);
	}
	if (type != k_node_device && type != k_node_hub)
	{
		// An interface, or a device that stands for its only one: the enumeration has a control endpoint at the new address open.
		c_node *node = this;
		void *old_endpoint = endpoint;
		endpoint = 0;
		request_callback done = usb_enumerate_next;
		if (type == k_node_interface)
		{
			c_node *after = get_sibling();
			node = get_parent();
			if (!g_usb_nodes.current_removed)
			{
				if (driver == 0)
				{
					node->remove_child(this);
					g_usb_nodes.free_node(this);
					if (node->get_child() == 0)
					{
						// As in the original old_endpoint is not closed here, so with each such device one endpoint is lost.
						g_usb_nodes.retries_left = 0;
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
				g_usb_nodes.retries_left = 0;
			done = usb_disable_port;
		}
		// closes the endpoint; `done` is the step after that
		SET_CLOSE(&g_usb_nodes.request, old_endpoint, done, node);
		ohci_dispatch_request(HOST(node->controller), &g_usb_nodes.request);
	}
	else if (status < 0)
	{
		if (!again)
			g_usb_nodes.retries_left = 0;
		usb_disable_port(0, this);
	}
	else
		usb_enumerate_next(0, this);
}

// Finds the driver for a class and hands it this node; the driver answers with attach_done. Without a driver, or at a place
// that is not for devices, the answer is k_usb_not_supported. `key` is the value of a u_driver_key.
// @retail 0x40ca3e
void c_node::attach_driver(dword key)
{
	set_slot();
	if (slot != k_slot_none)
	{
		driver = usb_find_driver(key);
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

// Notes the size of a packet, which the first 8 bytes of the device descriptor tell, and sends the device its address. After an
// error, or if the descriptor makes no sense, the endpoint is closed and the port disabled.
// @retail 0x40ca72
void __stdcall usb_packet_size_read(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.stage = k_stage_address;
	if (request->status >= 0 && !g_usb_nodes.current_removed)
	{
		if (request->length >= sizeof(g_usb_nodes.device_descriptor) && g_usb_nodes.device_descriptor.packet_size <= k_control_packet_most
			&& g_usb_nodes.device_descriptor.type == k_descriptor_device
			&& (g_usb_nodes.device_descriptor.length == sizeof(g_usb_nodes.device_descriptor) || g_usb_nodes.device_descriptor.length == k_device_descriptor_size))
		{
			c_node *node = (c_node *)context;
			node->packet_size = g_usb_nodes.device_descriptor.packet_size;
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

// Finds the first interface of the device, which is configured now, and looks for its driver. attach_done does the same for the
// others. A device with one interface keeps its node for that, and so does each device if no driver has asked for more
// interfaces. Otherwise each interface gets a node of its own below that of the device, up to most_interfaces of them.
// @retail 0x40cb4d
void __stdcall usb_configuration_set(s_request *request, c_node *node)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.stage = k_stage_interfaces;
	if (request->status >= 0 && !g_usb_nodes.current_removed)
	{
		node->toggle = 0;                 // with a new configuration all endpoints begin with DATA0
		// the first interface; without one the device is given up
		byte *descriptor = g_usb_nodes.configuration;
		do
		{
			descriptor += *descriptor;
			if (descriptor >= g_usb_nodes.configuration + sizeof(g_usb_nodes.configuration) || *descriptor == 0)
			{
				g_usb_nodes.retries_left = 0;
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
				child->port = node->port & k_node_low_speed | (byte)i + 1;     // the interfaces are counted like ports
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

// Asks the device for the first 8 bytes of its device descriptor, which tell the size of a packet. It has address 0, to which
// each device answers after a reset; that is why only one is enumerated at a time.
// @retail 0x40cc94
void __fastcall usb_ask_packet_size(c_node *node)
{
	s_host *host = HOST(node->controller);
	g_usb_nodes.stage = k_stage_packet_size;
	if (g_usb_nodes.current_removed)
	{
		usb_disable_port(0, node);
		return;
	}
	node->toggle = 0;
	s_request *request = &g_usb_nodes.request;
	SET_OPEN(request, 0, k_endpoint_control, 0, k_first_packet_size);
	request->open.low_speed = LOW_SPEED(node->port);
	request->open.device_address = 0;
	ohci_dispatch_request(host, request);
	node->endpoint = request->endpoint;
	SET_CONTROL_ON(request, node->endpoint, &g_usb_nodes.device_descriptor, sizeof(g_usb_nodes.device_descriptor), k_direction_in, 0, usb_packet_size_read, node,
		k_setup_in, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_device), 0, sizeof(g_usb_nodes.device_descriptor));
	usb_start_enumeration_timer();
	ohci_dispatch_request(host, request);
}

// Selects the configuration whose descriptor has arrived. A device whose descriptor has more bytes than we have room for is not
// supported, and is not tried again.
// @retail 0x40cd94
void __stdcall usb_configuration_read(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.stage = k_stage_select;
	if (request->status >= 0 && !g_usb_nodes.current_removed)
	{
		if (g_usb_nodes.header.total_length > sizeof(g_usb_nodes.configuration))
		{
			g_usb_nodes.retries_left = 0;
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

// Looks for the driver of a device that has a class as a whole. Any other device is asked for the descriptor of its
// configuration, which comes with those of its interfaces and endpoints. This is the first step at the new address.
// @retail 0x40ce4d
void __fastcall usb_ask_configuration(s_request *, c_node *node)
{
	g_usb_nodes.stage = k_stage_configuration;
	if (g_usb_nodes.current_removed)
	{
		usb_disable_port(0, node);
		return;
	}
	if (g_usb_nodes.device_descriptor.class_code != 0)
	{
		node->type = g_usb_nodes.device_descriptor.class_code != k_class_hub ? k_node_device : k_node_hub;
		u_driver_key key;
		key.class_code = g_usb_nodes.device_descriptor.class_code;
		key.subclass = g_usb_nodes.device_descriptor.subclass;
		key.protocol = g_usb_nodes.device_descriptor.protocol;
		key.kind = k_driver_of_devices;
		node->attach_driver(key.value);
		return;
	}
	s_request *request = &g_usb_nodes.request;
	SET_OPEN(request, 0, k_endpoint_control, 0, g_usb_nodes.device_descriptor.packet_size);
	request->open.low_speed = LOW_SPEED(node->port);
	request->open.device_address = node->address;
	ohci_dispatch_request(HOST(node->controller), request);
	node->endpoint = request->endpoint;
	SET_CONTROL_ON(request, node->endpoint, &g_usb_nodes.header, sizeof(g_usb_nodes.configuration), k_direction_in, 1, usb_configuration_read, node,
		k_setup_in, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_configuration), 0, sizeof(g_usb_nodes.configuration));
	usb_start_enumeration_timer();
	ohci_dispatch_request(HOST(node->controller), request);
}

// Begins the next step of the enumeration when its timer has run out after a pause. If the timer was for a request, that has
// taken too long and is cancelled.
// @retail 0x40cf98
void __stdcall usb_enumeration_timer(KDPC *, void *, void *, void *)
{
	switch (g_usb_nodes.timer_purpose)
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
