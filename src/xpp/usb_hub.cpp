// The driver of external hubs: their ports are asked one after the other, new devices are handed to the enumeration.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

struct s_hub_descriptor { byte length, type, port_count; };
struct s_hub_configuration { byte length, type; word total_length; byte interface_count, value; byte rest[0x2a]; };

extern union
{
	byte bytes[0x30];
	s_hub_configuration configuration;
	s_hub_descriptor hub;
} g_hub_descriptors;                    // the descriptor of the configuration, later of the hub
extern s_request g_hub_port_request;     // resets and disables a port
extern c_node *g_hub_port_device;       // the device behind that port
extern KDPC g_hub_timer_dpc;
extern dword g_hub_timer_purpose;         // what the timer waits for: 0 a descriptor, 1 a reset, 2 the end of a port, 3 a new hub

void __stdcall usb_hub_device_connected(s_request *request, void *context);

void __stdcall usb_hub_changes_read(s_request *request, void *context);

// Driver start of the external hubs: 14 if the title may have more of them, else 6.
// @retail 0x409347
void __stdcall usb_hub_start(c_needs *)
{
	g_hub_count = g_more_hubs ? 14 : 6;
	g_hubs_used = 0;
	g_hubs = (s_hub *)usb_allocate_at_start(g_hub_count * sizeof(s_hub), 'HBSU');
	memset(g_hubs, 0, g_hub_count * sizeof(s_hub));
	KeInitializeTimerEx(&g_hub_timer, (TIMER_TYPE)0);
	g_new_hub = 0;
}

// The hub has taken the order to reset a port; the end of the reset comes as a change of the port.
// @retail 0x40dd2a
void __stdcall usb_hub_reset_sent(s_request *request, void *context)
{
	if (request->status < 0)
	{
		KeCancelTimer(&g_hub_timer);
		((c_node *)context)->hub_reset_done(request->status, g_hub_port_device);
	}
}

// @retail 0x40dd56
void __stdcall usb_hub_port_disabled(s_request *request, void *context)
{
	KeCancelTimer(&g_hub_timer);
	((c_node *)context)->port_disabled(request->status, g_hub_port_device);
}

// A device was connected: clears the change bit of the port, then usb_hub_device_connected goes on.
// @retail 0x40dd7a
void __stdcall usb_hub_clear_connect_change(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_device_connected, node, 0x23, 1, 1, hub->port, 0);
	node->send_request(&hub->request);
}

// Counts the hubs that are busy.
// @retail 0x40ddd7
void __stdcall usb_hub_set_active(s_hub *hub, dword active)
{
	if (hub->active && !active)
	{
		usb_hub_idle();
		hub->active = 0;
	}
	else if (!hub->active && active)
	{
		usb_hub_active();
		hub->active = 1;
	}
}

// Timer of the hubs; what it does depends on what it was started for.
// @retail 0x40de0d
extern "C" void __stdcall usb_hub_timed_out(KDPC *, void *context, void *, void *)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	switch (g_hub_timer_purpose)
	{
	case 0:
		node->cancel_request(&hub->request);
		break;
	case 1:
		node->hub_reset_done(USB_FAILED, g_hub_port_device);
		break;
	case 2:
		node->port_disabled(USB_FAILED, g_hub_port_device);
		break;
	case 3:
		if (g_new_hub != 0)
		{
			usb_hub_set_active(g_new_hub, 0);
			g_new_hub = 0;
		}
		break;
	}
}

// Starts the timer: 10 s for a descriptor, 75 ms for a new hub, 500 ms for the rest.
// @retail 0x40de7e
void __stdcall usb_hub_start_timer(dword step)
{
	if (g_new_hub != 0)
	{
		KeCancelTimer(&g_hub_timer);
		usb_hub_set_active(g_new_hub, 0);
		g_new_hub = 0;
	}
	LARGE_INTEGER due;
	if (step == 0)
		due.QuadPart = -100000000;
	else if (step == 3)
		due.QuadPart = -750000;
	else
		due.QuadPart = -5000000;
	g_hub_timer_purpose = step;
	KeSetTimer(&g_hub_timer, due, &g_hub_timer_dpc);
}

// Takes one change bit of a port after the other: clears it at the hub and acts on it.
// @retail 0x40dee1
void __stdcall usb_hub_handle_port_changes(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	word feature;
	if (hub->status.changed & 0x10)
	{
		if (g_hub_timer_purpose == 1 && g_hub_port_device != 0)
		{
			long status = 0;
			KeCancelTimer(&g_hub_timer);
			if (hub->status.current & 2 && !(hub->status.current & 0x10))
			{
				if (hub->status.current & 0x200)
					status = 0x1000000;
			}
			else
				status = USB_FAILED;
			c_node *device = g_hub_port_device;
			g_hub_port_device = 0;
			node->hub_reset_done(status, device);
		}
		hub->status.changed &= ~0x10;
		feature = 0x14;
	}
	else if (hub->status.changed & 1)
	{
		byte port = hub->port;
		byte mask = 1 << (port - 1);
		if (hub->status.current & 1)
		{
			if (hub->connected & mask)
				node->device_removed(port);
			usb_hub_clear_connect_change(node);
			return;
		}
		if (hub->connected & mask)
		{
			hub->connected &= ~mask;
			node->device_removed(port);
		}
		hub->status.changed &= ~1;
		feature = 0x10;
	}
	else if (hub->status.changed & 2)
	{
		hub->status.changed &= ~2;
		feature = 0x11;
	}
	else if (hub->status.changed & 4)
	{
		hub->status.changed &= ~4;
		feature = 0x12;
	}
	else if (hub->status.changed & 8)
	{
		hub->status.changed &= ~8;
		feature = 0x13;
	}
	else
	{
		hub->status.changed = 0;
		usb_hub_port_change_cleared(&hub->request, node);
		return;
	}
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_port_change_cleared, node, 0x23, 1, feature, hub->port, 0);
	node->send_request(&hub->request);
}

// The endpoints of a hub are closed: frees it.
// @retail 0x40e02f
void __stdcall usb_hub_closed(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	node->set_extension(0);
	hub->flags &= ~1;
	g_hubs_used--;
	if (hub->flags & 2)
	{
		usb_hub_set_active(hub, 0);
		if (hub == g_new_hub)
		{
			KeCancelTimer(&g_hub_timer);
			g_new_hub = 0;
		}
		node->detach_done();
	}
	else
		node->attach_done(USB_NO_MEMORY);
}

// Lets a hub reset or disable one of its ports.
// @retail 0x40e092
void __stdcall usb_hub_set_port(c_node *node, byte port, c_node *device, byte disable)
{
	s_hub *hub = (s_hub *)node->get_extension();
	byte code = 3;
	word feature = 4;
	dword step = 1;
	request_callback done = usb_hub_reset_sent;
	if (hub != 0 && hub->port_count >= port)
	{
		g_hub_port_device = device;
		if (disable)
		{
			code = 1;
			feature = 1;
			done = usb_hub_port_disabled;
			step = 2;
		}
		SET_CONTROL(&g_hub_port_request, 0, 0, 0, 0, done, node, 0x23, code, feature, port, 0);
		usb_hub_start_timer(step);
		node->send_request(&g_hub_port_request);
	}
	else
		node->hub_reset_done(USB_NO_SUCH_PORT, device);
}

// @retail 0x40e179
void __stdcall usb_hub_close_control(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	SET_CLOSE_CONTROL(request, usb_hub_closed, node);
	node->send_request(request);
}

// Closes the endpoints of a hub, the interrupt endpoint first.
// @retail 0x40e19b
void __stdcall usb_hub_close(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	SET_CLOSE(&hub->request, hub->endpoint, usb_hub_close_control, node);
	node->send_request(&hub->request);
}

// The halt of the interrupt endpoint is cleared: waits for changes again.
// @retail 0x40e1cd
void __stdcall usb_hub_halt_cleared(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & 2)
	{
		usb_hub_close(node);
		return;
	}
	if (request->status < 0)
	{
		hub->flags |= 8;
		node->reset_device();
		return;
	}
	SET_STATE(request, hub->endpoint, 4);
	node->send_request(request);
	SET_INTERRUPT(request, hub->endpoint, &hub->status, hub->packet_size, 2, 1, usb_hub_changes_read, node);
	node->send_request(request);
}

// The status of a port has arrived. After the fourth error in a row the hub is reset.
// @retail 0x40e25e
void __stdcall usb_hub_port_status_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & 2)
		usb_hub_close(node);
	else if (request->status >= 0)
	{
		hub->errors = 0;
		usb_hub_handle_port_changes(node);
	}
	else
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->reset_device();
		}
		else
		{
			request->length = 4;
			node->send_request(request);
		}
	}
}

// @retail 0x40e2b9
void __stdcall usb_hub_change_cleared(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & 2)
		usb_hub_close(node);
	else if (request->status < 0)
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->reset_device();
		}
		else
		{
			request->length = 4;
			node->send_request(request);
		}
	}
	else
	{
		hub->errors = 0;
		usb_hub_ask_next_port(node);
	}
}

// Driver detach: the hub is gone, and with it all devices behind it.
// @retail 0x40e314
void __stdcall usb_hub_detach(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	hub->flags |= 2;
	dword mask = 1;
	byte port = 1;
	do
	{
		if (hub->connected & mask)
		{
			node->device_removed(port);
			hub->connected &= ~mask;
		}
		mask <<= 1;
		port++;
	}
	while (port <= hub->port_count);
	if (hub->flags & 8)
		usb_hub_close(node);
}

// The hub reports which ports have changed.
// @retail 0x40e364
void __stdcall usb_hub_changes_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & 2)
	{
		usb_hub_close(node);
		return;
	}
	if (request->status >= 0)
	{
		if (hub == g_new_hub)
		{
			KeCancelTimer(&g_hub_timer);
			g_new_hub = 0;
		}
		usb_hub_set_active(hub, 1);
		hub->errors = 0;
		hub->waiting = (byte)hub->status.current & (1 << (hub->port_count + 1)) - 1;
		usb_hub_ask_next_port(node);
	}
	else
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->reset_device();
		}
		else
		{
			SET_CONTROL(request, 0, 0, 0, 0, usb_hub_halt_cleared, node, 2, 1, 0, hub->number, 0);
			node->send_request(request);
		}
	}
}

// The status of the hub itself has arrived.
// @retail 0x40e430
void __stdcall usb_hub_status_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & 2)
	{
		usb_hub_close(node);
		return;
	}
	if (request->status < 0)
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->reset_device();
		}
		else
		{
			request->length = 4;
			node->send_request(request);
		}
		return;
	}
	word feature;
	hub->errors = 0;
	if (hub->status.changed & 1)
	{
		feature = 0;
		hub->status.changed &= ~1;
	}
	else if (hub->status.changed & 2)
	{
		feature = 1;
		hub->status.changed &= ~2;
	}
	else
	{
		usb_hub_ask_next_port(node);
		return;
	}
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_change_cleared, node, 0x20, 1, feature, 0, 0);
	node->send_request(&hub->request);
}

// A port has power: goes on with the next one, then waits for changes.
// @retail 0x40e4f0
void __stdcall usb_hub_port_powered(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->port == hub->port_count)
	{
		hub->port = 0;
		SET_INTERRUPT(&hub->request, hub->endpoint, &hub->status, hub->packet_size, 2, 1, usb_hub_changes_read, node);
	}
	else
	{
		hub->port++;
		request->setup.index = hub->port;
	}
	node->send_request(&hub->request);
}

// Asks for the status of the next port with a change; waits for new changes if there is none.
// @retail 0x40e55b
void __stdcall usb_hub_ask_next_port(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	byte waiting, mask;
	mask = 1;
	hub->port = 0;
	waiting = hub->waiting;
	do
	{
		if (waiting & mask)
		{
			hub->waiting &= ~mask;
			break;
		}
		hub->port++;
		mask <<= 1;
	}
	while (hub->port <= hub->port_count);
	if (hub->port > hub->port_count)
	{
		SET_INTERRUPT(&hub->request, hub->endpoint, &hub->status, hub->packet_size, 2, 1, usb_hub_changes_read, node);
		usb_hub_set_active(hub, 0);
	}
	else if (hub->port == 0)
		SET_CONTROL(&hub->request, &hub->status, 4, 2, 0, usb_hub_status_read, node, 0xa0, 0, 0, 0, 4);
	else
		SET_CONTROL(&hub->request, &hub->status, 4, 2, 0, usb_hub_port_status_read, node, 0xa3, 0, 0, hub->port, 4);
	node->send_request(&hub->request);
}

// @retail 0x40e62e
void __stdcall usb_hub_port_change_cleared(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & 2)
		usb_hub_close(node);
	else if (hub->status.changed != 0)
		usb_hub_handle_port_changes(node);
	else
		usb_hub_ask_next_port(node);
}

// A port has a new device: hands it to the enumeration.
// @retail 0x40e65e
void __stdcall usb_hub_device_connected(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	hub->status.changed &= ~1;
	byte mask = 1 << (hub->port - 1);
	node->device_connected(hub->port, 5);
	hub->connected |= mask;
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_port_change_cleared, node, 0x23, 1, 0x10, hub->port, 0);
	node->send_request(&hub->request);
}

// The hub has told its number of ports: gives them power.
// @retail 0x40e6de
void __stdcall usb_hub_descriptor_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	KeCancelTimer(&g_hub_timer);
	if (request->status < 0)
	{
		usb_hub_close(node);
		return;
	}
	hub->port_count = g_hub_descriptors.hub.port_count;
	if (hub->port_count > 7)
		hub->port_count = 7;
	usb_hub_start_timer(3);
	g_new_hub = hub;
	usb_hub_set_active(hub, 1);
	node->attach_done(0);
	hub->port = 1;
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_port_powered, node, 0x23, 3, 8, 1, 0);
	node->send_request(&hub->request);
}

// The hub is configured: asks for its hub descriptor.
// @retail 0x40e789
void __stdcall usb_hub_configured(s_request *request, void *context)
{
	KeCancelTimer(&g_hub_timer);
	if (request->status < 0)
	{
		usb_hub_close((c_node *)context);
		return;
	}
	c_node *node = (c_node *)context;
	SET_CONTROL(request, &g_hub_descriptors, 8, 2, 1, usb_hub_descriptor_read, node, 0xa0, 6, 0x2900, 0, 8);
	usb_hub_start_timer(0);
	node->send_request(request);
}

// The configuration of the hub has arrived: opens its interrupt endpoint and selects the configuration.
// @retail 0x40e805
void __stdcall usb_hub_configuration_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	KeCancelTimer(&g_hub_timer);
	if (request->status >= 0)
	{
		dword offset = 0;
		byte *descriptor = g_hub_descriptors.bytes;
		if (g_hub_descriptors.configuration.total_length <= sizeof(g_hub_descriptors) && request->length >= g_hub_descriptors.configuration.total_length)
		{
			dword length = g_hub_descriptors.configuration.total_length;
			do
			{
				offset += *descriptor;
				if (*descriptor == 0 || offset >= length)
					goto failed;
				descriptor = &g_hub_descriptors.bytes[offset];
			}
			while (descriptor[1] != 5);
			s_endpoint_descriptor *endpoint = (s_endpoint_descriptor *)descriptor;
			if (endpoint->packet_size <= 4)
				hub->packet_size = (byte)endpoint->packet_size;
			else
				hub->packet_size = 4;
			hub->number = endpoint->address;
			SET_OPEN(request, endpoint->address, endpoint->attributes & 3, 0x10, hub->packet_size);
			if (node->send_request(request) >= 0)
			{
				hub->endpoint = request->endpoint;
				SET_CONTROL(request, 0, 0, 0, 0, usb_hub_configured, node, 0, 9, g_hub_descriptors.configuration.value, 0, 0);
				usb_hub_start_timer(0);
				node->send_request(request);
				return;
			}
		}
	}
failed:
	usb_hub_close_control(request, node);
}

// Driver attach: takes a free hub and asks for the configuration.
// @retail 0x40e92b
void __stdcall usb_hub_attach(c_node *node)
{
	dword i = 0;
	if (g_hubs_used < g_hub_count)
	{
		while (g_hubs[i].flags & 1)
			i++;
		g_hubs_used++;
		s_hub *hub = &g_hubs[i];
		node->set_extension(hub);
		hub->flags = hub->flags & 0xf5 | 1;
		hub->connected = 0;
		hub->errors = 0;
		SET_OPEN_CONTROL(&hub->request);
		node->send_request(&hub->request);
		SET_CONTROL(&hub->request, &g_hub_descriptors, 0x30, 2, 1, usb_hub_configuration_read, node, 0x80, 6, 0x200, 0, 0x30);
		KeInitializeDpc(&g_hub_timer_dpc, usb_hub_timed_out, node);
		usb_hub_start_timer(0);
		node->send_request(&hub->request);
	}
	else
		node->attach_done(USB_NO_MEMORY);
}
