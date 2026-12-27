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
} hub_descriptors_484178;                    // the descriptor of the configuration, later of the hub
extern s_request hub_port_request_4841a8;     // resets and disables a port
extern c_node *hub_port_device_4841d8;       // the device behind that port
extern KDPC hub_timer_dpc_484208;
extern dword hub_timer_purpose_484224;         // what the timer waits for: 0 a descriptor, 1 a reset, 2 the end of a port, 3 a new hub

// The hub has taken the order to reset a port; the end of the reset comes as a change of the port.
void __stdcall hub_reset_sent_40dd2a(s_request *request, void *context)
{
	if (request->status < 0)
	{
		KeCancelTimer(&hub_timer_4841e0);
		((c_node *)context)->hub_reset_done_40c4e1(request->status, hub_port_device_4841d8);
	}
}

void __stdcall hub_port_disabled_40dd56(s_request *request, void *context)
{
	KeCancelTimer(&hub_timer_4841e0);
	((c_node *)context)->port_disabled_40c7ad(request->status, hub_port_device_4841d8);
}

void __stdcall hub_device_connected_40e65e(s_request *request, void *context);

// A device was connected: clears the change bit of the port, then hub_device_connected goes on.
void __stdcall clear_connect_change_40dd7a(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	SET_CONTROL(&hub->request, 0, 0, 0, 0, hub_device_connected_40e65e, node, 0x23, 1, 1, hub->port, 0);
	node->send_request_40b4df(&hub->request);
}

// Counts the hubs that are busy.
void __stdcall set_hub_active_40ddd7(s_hub *hub, dword active)
{
	if (hub->active && !active)
	{
		hub_idle_40c463();
		hub->active = 0;
	}
	else if (!hub->active && active)
	{
		hub_active_40c45c();
		hub->active = 1;
	}
}

// Timer of the hubs; what it does depends on what it was started for.
extern "C" void __stdcall hub_timed_out_40de0d(KDPC *, void *context, void *, void *)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	switch (hub_timer_purpose_484224)
	{
	case 0:
		node->cancel_request_40b117(&hub->request);
		break;
	case 1:
		node->hub_reset_done_40c4e1(USB_FAILED, hub_port_device_4841d8);
		break;
	case 2:
		node->port_disabled_40c7ad(USB_FAILED, hub_port_device_4841d8);
		break;
	case 3:
		if (new_hub_484228 != 0)
		{
			set_hub_active_40ddd7(new_hub_484228, 0);
			new_hub_484228 = 0;
		}
		break;
	}
}

// Starts the timer: 10 s for a descriptor, 75 ms for a new hub, 500 ms for the rest.
void __stdcall start_hub_timer_40de7e(dword step)
{
	if (new_hub_484228 != 0)
	{
		KeCancelTimer(&hub_timer_4841e0);
		set_hub_active_40ddd7(new_hub_484228, 0);
		new_hub_484228 = 0;
	}
	LARGE_INTEGER due;
	if (step == 0)
		due.QuadPart = -100000000;
	else if (step == 3)
		due.QuadPart = -750000;
	else
		due.QuadPart = -5000000;
	hub_timer_purpose_484224 = step;
	KeSetTimer(&hub_timer_4841e0, due, &hub_timer_dpc_484208);
}

// Takes one change bit of a port after the other: clears it at the hub and acts on it.
void __stdcall handle_port_changes_40dee1(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	word feature;
	if (hub->status.changed & 0x10)
	{
		if (hub_timer_purpose_484224 == 1 && hub_port_device_4841d8 != 0)
		{
			long status = 0;
			KeCancelTimer(&hub_timer_4841e0);
			if (hub->status.current & 2 && !(hub->status.current & 0x10))
			{
				if (hub->status.current & 0x200)
					status = 0x1000000;
			}
			else
				status = USB_FAILED;
			c_node *device = hub_port_device_4841d8;
			hub_port_device_4841d8 = 0;
			node->hub_reset_done_40c4e1(status, device);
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
				node->device_removed_40c65d(port);
			clear_connect_change_40dd7a(node);
			return;
		}
		if (hub->connected & mask)
		{
			hub->connected &= ~mask;
			node->device_removed_40c65d(port);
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
		port_change_cleared_40e62e(&hub->request, node);
		return;
	}
	SET_CONTROL(&hub->request, 0, 0, 0, 0, port_change_cleared_40e62e, node, 0x23, 1, feature, hub->port, 0);
	node->send_request_40b4df(&hub->request);
}

// The endpoints of a hub are closed: frees it.
void __stdcall hub_closed_40e02f(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	node->set_extension_40b12e(0);
	hub->flags &= ~1;
	hubs_used_484232--;
	if (hub->flags & 2)
	{
		set_hub_active_40ddd7(hub, 0);
		if (hub == new_hub_484228)
		{
			KeCancelTimer(&hub_timer_4841e0);
			new_hub_484228 = 0;
		}
		node->detach_done_40c4e6();
	}
	else
		node->attach_done_40c8b2(USB_NO_MEMORY);
}

// Lets a hub reset or disable one of its ports.
void __stdcall set_hub_port_40e092(c_node *node, byte port, c_node *device, byte disable)
{
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	byte code = 3;
	word feature = 4;
	dword step = 1;
	request_callback done = hub_reset_sent_40dd2a;
	if (hub != 0 && hub->port_count >= port)
	{
		hub_port_device_4841d8 = device;
		if (disable)
		{
			code = 1;
			feature = 1;
			done = hub_port_disabled_40dd56;
			step = 2;
		}
		SET_CONTROL(&hub_port_request_4841a8, 0, 0, 0, 0, done, node, 0x23, code, feature, port, 0);
		start_hub_timer_40de7e(step);
		node->send_request_40b4df(&hub_port_request_4841a8);
	}
	else
		node->hub_reset_done_40c4e1(USB_NO_SUCH_PORT, device);
}

void __stdcall close_hub_control_40e179(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	SET_CLOSE_CONTROL(request, hub_closed_40e02f, node);
	node->send_request_40b4df(request);
}

// Closes the endpoints of a hub, the interrupt endpoint first.
void __stdcall close_hub_40e19b(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	SET_CLOSE(&hub->request, hub->endpoint, close_hub_control_40e179, node);
	node->send_request_40b4df(&hub->request);
}

void __stdcall hub_changes_read_40e364(s_request *request, void *context);

// The halt of the interrupt endpoint is cleared: waits for changes again.
void __stdcall hub_halt_cleared_40e1cd(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	if (hub->flags & 2)
	{
		close_hub_40e19b(node);
		return;
	}
	if (request->status < 0)
	{
		hub->flags |= 8;
		node->reset_device_40c6d4();
		return;
	}
	SET_STATE(request, hub->endpoint, 4);
	node->send_request_40b4df(request);
	SET_INTERRUPT(request, hub->endpoint, &hub->status, hub->packet_size, 2, 1, hub_changes_read_40e364, node);
	node->send_request_40b4df(request);
}

// The status of a port has arrived. After the fourth error in a row the hub is reset.
void __stdcall port_status_read_40e25e(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	if (hub->flags & 2)
		close_hub_40e19b(node);
	else if (request->status >= 0)
	{
		hub->errors = 0;
		handle_port_changes_40dee1(node);
	}
	else
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->reset_device_40c6d4();
		}
		else
		{
			request->length = 4;
			node->send_request_40b4df(request);
		}
	}
}

void __stdcall hub_change_cleared_40e2b9(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	if (hub->flags & 2)
		close_hub_40e19b(node);
	else if (request->status < 0)
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->reset_device_40c6d4();
		}
		else
		{
			request->length = 4;
			node->send_request_40b4df(request);
		}
	}
	else
	{
		hub->errors = 0;
		ask_next_port_40e55b(node);
	}
}

// Driver detach: the hub is gone, and with it all devices behind it.
void __stdcall detach_hub_40e314(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	hub->flags |= 2;
	dword mask = 1;
	byte port = 1;
	do
	{
		if (hub->connected & mask)
		{
			node->device_removed_40c65d(port);
			hub->connected &= ~mask;
		}
		mask <<= 1;
		port++;
	}
	while (port <= hub->port_count);
	if (hub->flags & 8)
		close_hub_40e19b(node);
}

// The hub reports which ports have changed.
void __stdcall hub_changes_read_40e364(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	if (hub->flags & 2)
	{
		close_hub_40e19b(node);
		return;
	}
	if (request->status >= 0)
	{
		if (hub == new_hub_484228)
		{
			KeCancelTimer(&hub_timer_4841e0);
			new_hub_484228 = 0;
		}
		set_hub_active_40ddd7(hub, 1);
		hub->errors = 0;
		hub->waiting = (byte)hub->status.current & (1 << (hub->port_count + 1)) - 1;
		ask_next_port_40e55b(node);
	}
	else
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->reset_device_40c6d4();
		}
		else
		{
			SET_CONTROL(request, 0, 0, 0, 0, hub_halt_cleared_40e1cd, node, 2, 1, 0, hub->number, 0);
			node->send_request_40b4df(request);
		}
	}
}

// The status of the hub itself has arrived.
void __stdcall hub_status_read_40e430(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	if (hub->flags & 2)
	{
		close_hub_40e19b(node);
		return;
	}
	if (request->status < 0)
	{
		hub->errors++;
		if (hub->errors > 3)
		{
			hub->flags |= 8;
			node->reset_device_40c6d4();
		}
		else
		{
			request->length = 4;
			node->send_request_40b4df(request);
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
		ask_next_port_40e55b(node);
		return;
	}
	SET_CONTROL(&hub->request, 0, 0, 0, 0, hub_change_cleared_40e2b9, node, 0x20, 1, feature, 0, 0);
	node->send_request_40b4df(&hub->request);
}

// A port has power: goes on with the next one, then waits for changes.
void __stdcall port_powered_40e4f0(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	if (hub->port == hub->port_count)
	{
		hub->port = 0;
		SET_INTERRUPT(&hub->request, hub->endpoint, &hub->status, hub->packet_size, 2, 1, hub_changes_read_40e364, node);
	}
	else
	{
		hub->port++;
		request->setup.index = hub->port;
	}
	node->send_request_40b4df(&hub->request);
}

// Asks for the status of the next port with a change; waits for new changes if there is none.
void __stdcall ask_next_port_40e55b(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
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
		SET_INTERRUPT(&hub->request, hub->endpoint, &hub->status, hub->packet_size, 2, 1, hub_changes_read_40e364, node);
		set_hub_active_40ddd7(hub, 0);
	}
	else if (hub->port == 0)
		SET_CONTROL(&hub->request, &hub->status, 4, 2, 0, hub_status_read_40e430, node, 0xa0, 0, 0, 0, 4);
	else
		SET_CONTROL(&hub->request, &hub->status, 4, 2, 0, port_status_read_40e25e, node, 0xa3, 0, 0, hub->port, 4);
	node->send_request_40b4df(&hub->request);
}

void __stdcall port_change_cleared_40e62e(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	if (hub->flags & 2)
		close_hub_40e19b(node);
	else if (hub->status.changed != 0)
		handle_port_changes_40dee1(node);
	else
		ask_next_port_40e55b(node);
}

// A port has a new device: hands it to the enumeration.
void __stdcall hub_device_connected_40e65e(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	hub->status.changed &= ~1;
	byte mask = 1 << (hub->port - 1);
	node->device_connected_40c295(hub->port, 5);
	hub->connected |= mask;
	SET_CONTROL(&hub->request, 0, 0, 0, 0, port_change_cleared_40e62e, node, 0x23, 1, 0x10, hub->port, 0);
	node->send_request_40b4df(&hub->request);
}

// The hub has told its number of ports: gives them power.
void __stdcall hub_descriptor_read_40e6de(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	KeCancelTimer(&hub_timer_4841e0);
	if (request->status < 0)
	{
		close_hub_40e19b(node);
		return;
	}
	hub->port_count = hub_descriptors_484178.hub.port_count;
	if (hub->port_count > 7)
		hub->port_count = 7;
	start_hub_timer_40de7e(3);
	new_hub_484228 = hub;
	set_hub_active_40ddd7(hub, 1);
	node->attach_done_40c8b2(0);
	hub->port = 1;
	SET_CONTROL(&hub->request, 0, 0, 0, 0, port_powered_40e4f0, node, 0x23, 3, 8, 1, 0);
	node->send_request_40b4df(&hub->request);
}

// The hub is configured: asks for its hub descriptor.
void __stdcall hub_configured_40e789(s_request *request, void *context)
{
	KeCancelTimer(&hub_timer_4841e0);
	if (request->status < 0)
	{
		close_hub_40e19b((c_node *)context);
		return;
	}
	c_node *node = (c_node *)context;
	SET_CONTROL(request, &hub_descriptors_484178, 8, 2, 1, hub_descriptor_read_40e6de, node, 0xa0, 6, 0x2900, 0, 8);
	start_hub_timer_40de7e(0);
	node->send_request_40b4df(request);
}

// The configuration of the hub has arrived: opens its interrupt endpoint and selects the configuration.
void __stdcall hub_configuration_read_40e805(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension_40b12a();
	KeCancelTimer(&hub_timer_4841e0);
	if (request->status >= 0)
	{
		dword offset = 0;
		byte *descriptor = hub_descriptors_484178.bytes;
		if (hub_descriptors_484178.configuration.total_length <= sizeof(hub_descriptors_484178) && request->length >= hub_descriptors_484178.configuration.total_length)
		{
			dword length = hub_descriptors_484178.configuration.total_length;
			do
			{
				offset += *descriptor;
				if (*descriptor == 0 || offset >= length)
					goto failed;
				descriptor = &hub_descriptors_484178.bytes[offset];
			}
			while (descriptor[1] != 5);
			s_endpoint_descriptor *endpoint = (s_endpoint_descriptor *)descriptor;
			if (endpoint->packet_size <= 4)
				hub->packet_size = (byte)endpoint->packet_size;
			else
				hub->packet_size = 4;
			hub->number = endpoint->address;
			SET_OPEN(request, endpoint->address, endpoint->attributes & 3, 0x10, hub->packet_size);
			if (node->send_request_40b4df(request) >= 0)
			{
				hub->endpoint = request->endpoint;
				SET_CONTROL(request, 0, 0, 0, 0, hub_configured_40e789, node, 0, 9, hub_descriptors_484178.configuration.value, 0, 0);
				start_hub_timer_40de7e(0);
				node->send_request_40b4df(request);
				return;
			}
		}
	}
failed:
	close_hub_control_40e179(request, node);
}

// Driver attach: takes a free hub and asks for the configuration.
void __stdcall attach_hub_40e92b(c_node *node)
{
	dword i = 0;
	if (hubs_used_484232 < hub_count_484230)
	{
		while (hubs_484234[i].flags & 1)
			i++;
		hubs_used_484232++;
		s_hub *hub = &hubs_484234[i];
		node->set_extension_40b12e(hub);
		hub->flags = hub->flags & 0xf5 | 1;
		hub->connected = 0;
		hub->errors = 0;
		SET_OPEN_CONTROL(&hub->request);
		node->send_request_40b4df(&hub->request);
		SET_CONTROL(&hub->request, &hub_descriptors_484178, 0x30, 2, 1, hub_configuration_read_40e805, node, 0x80, 6, 0x200, 0, 0x30);
		KeInitializeDpc(&hub_timer_dpc_484208, hub_timed_out_40de0d, node);
		start_hub_timer_40de7e(0);
		node->send_request_40b4df(&hub->request);
	}
	else
		node->attach_done_40c8b2(USB_NO_MEMORY);
}

// Tells the enumeration which ports of the root hub have lost or got a device.
void __fastcall report_port_changes_40ea0d(s_host *host, s_port_changes *changes)
{
	byte mask = 1;
	for (byte i = 0; i < host->port_count; i++, mask <<= 1)
	{
		if (changes->changed & mask)
		{
			if (changes->connected & mask)
			{
				if (mask & host->connected)
					root_port_removed_40c79a(host, i + 1);
				else
					host->connected |= mask;
				root_port_connected_40c46a(host, i + 1);
			}
			else if (mask & host->connected)
			{
				host->connected &= ~mask;
				root_port_removed_40c79a(host, i + 1);
			}
		}
	}
}
