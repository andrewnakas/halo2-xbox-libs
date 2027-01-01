// Enumeration: gives each new device an address, reads its descriptors and hands it to its driver, one device at a time. Also
// the removal of devices. Begin with c_node::device_connected in usb_nodes.cpp, which starts the timer of the enumeration. From
// then on each step ends with a request or a timer that calls the next one:
//   usb_reset_port                  resets the port, and usb_port_reset_done waits a little
//   usb_ask_packet_size             asks address 0 for the first bytes of the device descriptor
//   usb_packet_size_read            gives the device an address of its own
//   usb_close_enumeration_endpoint  closes the endpoint at address 0, and usb_address_zero_closed waits a little
//   usb_ask_configuration           asks for the configuration; a device with a class of its own goes to attach_driver at once
//   usb_configuration_read          selects the configuration
//   usb_configuration_set           makes the nodes for the interfaces
//   c_node::attach_driver           calls the driver, for one interface after the other. The driver answers with attach_done
//   usb_enumerate_next              takes the next device
// After a failure usb_disable_port, c_node::port_disabled and c_node::give_up_or_retry follow. A removal begins with
// c_node::device_removed, and the driver ends it with c_node::detach_done. If the device is just being enumerated,
// device_removed only takes it from its hub and sets current_removed; a later step of the enumeration sees that and ends the
// removal.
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

// Gives a request of the enumeration five seconds. After that usb_enumeration_timer cancels it, and the device has failed.
// @retail 0x40c359
void __fastcall usb_start_enumeration_timer()
{
	g_usb_nodes.timer_purpose = k_enumeration_timer_request;
	start_timer(&g_usb_nodes.timer, -MILLISECONDS(5000), &g_usb_nodes.dpc);
}

// Lets a device rest for 10 ms after the reset of its port; then usb_ask_packet_size goes on. `status` is the result of the
// reset: k_usb_reset_low_speed for a slow device, 0 for any other, below 0 for a failure, after which the port is disabled.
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

// Gives the device 2 ms to take its new address, now that the endpoint at address 0 is closed. Then usb_ask_configuration goes
// on.
// @retail 0x40c3cc
void __stdcall usb_address_zero_closed(s_request *, void *)
{
	g_usb_nodes.stage = k_stage_after_address;
	g_usb_nodes.timer_purpose = k_enumeration_timer_address;
	start_timer(&g_usb_nodes.timer, -MILLISECONDS(2), &g_usb_nodes.dpc);
}

// Takes a free device address, 1 to 127, and returns it, or 0 if there is none, for which the caller does not test.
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

// Clears the device's address bit in the controller's table of addresses in use.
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

// Enumerates a device that was connected to a port of the root hub.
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

// Goes on with the enumeration of `node` when an external hub has reset its port, or has failed to. Hubs call this.
// @retail 0x40c4e1
void c_node::hub_reset_done(long status, c_node *node)
{
	usb_port_reset_done(status, node);
}

// Notes for the title that the device of a node was attached or taken out, if the title knows its type.
__forceinline void note_device_change(c_node *node, byte type_index, long attached)
{
	if (type_index != k_type_index_none)
	{
		s_device_type *device_type = node->driver->types[type_index];
		if (device_type != 0)
			input_device_changed(device_type, node->slot, attached);
	}
}

// Ends the removal of a device or an interface: the driver calls this when it has closed everything. Notes the change for the
// title and frees the node and the address of the device. An interface has a node of its own below that of its device; the node
// and the address of the device are freed with the last interface.
// @retail 0x40c4e6
void c_node::detach_done()
{
	note_device_change(this, type_index, 0);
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

// Tells the driver of a device, or those of its interfaces, that the device is gone. Each driver answers with detach_done when
// it has closed everything. A node without a driver is freed at once.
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

// Ends the enumeration of the current device, `context`, whether it has succeeded or failed, and takes the next one from the
// queue. If the current device was taken out meanwhile, its drivers are told first. The next device begins with the reset of its
// port when its k_settle_time has run out, which may be at once.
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
		// the first one in the queue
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

// Removes the device behind a port of this hub, or does nothing if none is known there. The device is taken out of the tree in
// any case. If it waits for its enumeration, it leaves the queue and its node is freed. If it is being enumerated,
// current_removed is set, and the enumeration ends the removal. Otherwise its drivers are told.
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

// Enumerates a device again that no longer answers, as if it had been taken out and put back in. For an interface this is done
// with the whole device. Drivers call this when they give up. Does nothing if the device was taken out already.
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

// Ends the enumeration of a device that has failed: frees its node and its address. If it is still there and tries are left, it
// is connected again with one try less. Then the next device in the queue has its turn.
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

// Tries a device again that has failed, or gives it up, after its port was disabled. `status` is below 0 if that has failed,
// too. Then the device may still answer to its address, which must not go to another one: the node forgets the address, so that
// give_up_or_retry does not free it. A device that was taken out gets no more tries.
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

// Disables the port of a device whose enumeration has failed; then port_disabled tries the device again or gives it up. If the
// device was taken out there is nothing to disable, and it is given up at once.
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

// Closes the control endpoint of the enumeration. After the new address was sent to the device this is the next step, because the
// endpoint belongs to address 0; then usb_address_zero_closed goes on. If the request before has failed or the device is gone,
// usb_disable_port goes on instead.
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
	// The endpoint is still in the request. As in the original close.toggle is not set, and the address of the last transfer's
	// buffer is in its place: if there was a buffer, the closing changes a bit of its contents, which are not needed anymore.
	g_usb_nodes.request.size = sizeof(s_close_request);
	g_usb_nodes.request.function = k_usb_close;
	ohci_dispatch_request(HOST(node->controller), &g_usb_nodes.request);
	node->endpoint = 0;
}

// Takes the driver's answer: 0 if it has taken the device or interface, below 0 if it has refused it. After k_usb_not_supported
// another try would be pointless. The enumeration goes on in one of these ways:
//   an interface with others after it     their turn comes, one after the other. One that was refused loses its node
//   all interfaces were refused            the port is disabled, without another try
//   it was the last interface              the control endpoint of the enumeration is closed, then the next device begins
//   the device was taken out meanwhile     the same after any interface: the others get no turn, and usb_enumerate_next removes the device
//   the only interface was taken           as after the last interface
//   the only interface was refused         the endpoint is closed and the port disabled; another try, unless that is pointless
//   a driver took the whole device         the next device begins at once: the enumeration has no endpoint open
//   a driver refused the whole device      the port is disabled; another try, unless that is pointless
// @retail 0x40c8b2
void c_node::attach_done(long status)
{
	long may_retry = 1;
	g_usb_nodes.stage = k_stage_attached;
	// Record a successful attachment for the title before closing the enumeration endpoint.
	if (status < 0)
	{
		if (status == k_usb_not_supported)
			may_retry = 0;
		driver = 0;
	}
	else
		note_device_change(this, type_index, 1);
	if (type != k_node_device && type != k_node_hub)
	{
		// Save the enumeration endpoint for the close request. Clearing this node's pointer leaves it open.
		c_node *node = this;
		void *old_endpoint = endpoint;
		endpoint = 0;
		request_callback done = usb_enumerate_next;
		if (type == k_node_interface)
		{
			c_node *after = get_sibling();
			node = get_parent();          // `this` is the interface. The callback needs its parent device.
			if (!g_usb_nodes.current_removed)
			{
				if (driver == 0)
				{
					node->remove_child(this);
					g_usb_nodes.free_node(this);
					if (node->get_child() == 0)
					{
						// As in the original old_endpoint is not closed here: each device with several interfaces, all of them
						// refused, costs one endpoint for good.
						g_usb_nodes.retries_left = 0;
						usb_disable_port(0, node);
						return;          // No interface remains. Skip the close request below.
					}
				}
				// The next interface can still use the same endpoint. Its descriptor follows in the configuration.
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
			if (!may_retry)
				g_usb_nodes.retries_left = 0;
			done = usb_disable_port;
		}
		// Close the enumeration endpoint. The callback in done continues with the device node.
		SET_CLOSE(&g_usb_nodes.request, old_endpoint, done, node);
		ohci_dispatch_request(HOST(node->controller), &g_usb_nodes.request);
	}
	else if (status < 0)
	{
		if (!may_retry)
			g_usb_nodes.retries_left = 0;
		usb_disable_port(0, this);
	}
	else
		usb_enumerate_next(0, this);
}

// Finds the driver for a class and hands it this node; the driver answers with attach_done. If there is no driver, or the node
// has no slot, this gives the answer itself, k_usb_not_supported. `key` is the value of a u_driver_key.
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

// Notes the packet size of the control endpoint, which is in the first 8 bytes of the device descriptor, and sends the
// device its address. After an error, or if the descriptor makes no sense, the endpoint is closed and the port disabled.
// @retail 0x40ca72
void __stdcall usb_packet_size_read(s_request *request, void *context)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.stage = k_stage_address;
	if (request->status >= 0 && !g_usb_nodes.current_removed)
	{
		if (request->length >= sizeof(g_usb_nodes.device_descriptor) && g_usb_nodes.device_descriptor.packet_size <= k_control_packet_most
			&& g_usb_nodes.device_descriptor.type == k_descriptor_device
			&& (g_usb_nodes.device_descriptor.length == sizeof(g_usb_nodes.device_descriptor)
				|| g_usb_nodes.device_descriptor.length == k_device_descriptor_size))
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

// Finds the first interface of the device, whose configuration is selected now, and looks for its driver; attach_done goes on
// with the others. If the device has only one interface, or no driver has asked for interfaces, the node of the device stands for
// the first one. Otherwise each interface gets a node of its own below that of the device, up to most_interfaces of them. If the
// configuration has no descriptor of an interface, the device is given up; attach_done looks for the later ones without such a test.
// @retail 0x40cb4d
void __stdcall usb_configuration_set(s_request *request, c_node *node)
{
	KeCancelTimer(&g_usb_nodes.timer);
	g_usb_nodes.stage = k_stage_interfaces;
	if (request->status >= 0 && !g_usb_nodes.current_removed)
	{
		node->toggle = 0;                 // with a new configuration all endpoints begin with DATA0
		// the first interface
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
			// a node for each interface; the first one goes to its driver now
			node->type = k_node_composite;
			node->child = k_node_none;
			for (dword i = 0; i < g_usb_nodes.header.interface_count && g_usb_nodes.most_interfaces > i; i++)
			{
				c_node *child = g_usb_nodes.take_node();
				if (child == 0)           // never true, see c_nodes::take_node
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
			node = node->get_child();         // as in the original this is a null pointer, which attach_interface then uses, if the device claims to have 0 interfaces
		}
		else
			node->type = k_node_single;
		attach_interface(node);
	}
	else
		usb_close_enumeration_endpoint(request, node);
}

// Asks the device for the first 8 bytes of its device descriptor, with the packet size of the control endpoint. After a reset
// each device answers to address 0; that is why only one is enumerated at a time.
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
	// opens the control endpoint at address 0, then asks
	node->toggle = 0;
	s_request *request = &g_usb_nodes.request;
	SET_OPEN(request, 0, k_endpoint_control, 0, k_first_packet_size);
	request->open.low_speed = LOW_SPEED(node->port);
	request->open.device_address = 0;
	ohci_dispatch_request(host, request);
	node->endpoint = request->endpoint;
	SET_CONTROL_ON(request, node->endpoint, &g_usb_nodes.device_descriptor, sizeof(g_usb_nodes.device_descriptor),
		k_direction_in, k_all_or_error,
		usb_packet_size_read, node,
		k_setup_in, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_device), 0, sizeof(g_usb_nodes.device_descriptor));
	usb_start_enumeration_timer();
	ohci_dispatch_request(host, request);
}

// Selects the configuration whose descriptor has arrived. If the descriptor is longer than our room for it, the device is not
// supported and not tried again. After an error, or if not all of the descriptor has come, the device has failed.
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

// Asks the device for the descriptor of its configuration, which comes with those of its interfaces and endpoints. If the device
// has a class as a whole, this looks for its driver instead. It is the first step at the new address.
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
		// a class for the whole device: straight to its driver
		node->type = g_usb_nodes.device_descriptor.class_code != k_class_hub ? k_node_device : k_node_hub;
		u_driver_key key;
		key.class_code = g_usb_nodes.device_descriptor.class_code;
		key.subclass = g_usb_nodes.device_descriptor.subclass;
		key.protocol = g_usb_nodes.device_descriptor.protocol;
		key.kind = k_driver_of_devices;
		node->attach_driver(key.value);
		return;
	}
	// opens the control endpoint at the new address, then asks
	s_request *request = &g_usb_nodes.request;
	SET_OPEN(request, 0, k_endpoint_control, 0, g_usb_nodes.device_descriptor.packet_size);
	request->open.low_speed = LOW_SPEED(node->port);
	request->open.device_address = node->address;
	ohci_dispatch_request(HOST(node->controller), request);
	node->endpoint = request->endpoint;
	SET_CONTROL_ON(request, node->endpoint, &g_usb_nodes.header, sizeof(g_usb_nodes.configuration), k_direction_in, k_may_be_short,
		usb_configuration_read, node,
		k_setup_in, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_configuration), 0, sizeof(g_usb_nodes.configuration));
	usb_start_enumeration_timer();
	ohci_dispatch_request(HOST(node->controller), request);
}

// Begins the next step of the enumeration when the timer has run out after a pause. If the timer was for a request, the request
// has taken too long and is canceled.
// @retail 0x40cf98
extern "C" void __stdcall usb_enumeration_timer(KDPC *, void *, void *, void *)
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
