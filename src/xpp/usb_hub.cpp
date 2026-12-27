// The driver of external hubs. Begin with usb_hub_attach. Attaching goes on through usb_hub_configuration_read, usb_hub_configured,
// usb_hub_descriptor_read and usb_hub_port_powered, once for each port. From then on the hub is waited for:
//   usb_hub_changes_read       the hub tells which ports have changed
//   usb_hub_ask_next_port      asks for the status of one of them after the other
//   usb_hub_handle_port_changes  clears what has changed and acts on it; new devices are handed to the enumeration
// The other way round the enumeration has a port reset or disabled with usb_hub_set_port.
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
extern dword g_hub_timer_purpose;       // HUB_TIMER_..., what the timer waits for; there is one for all hubs

#define HUB_TIMER_REQUEST 0             // a request while a hub is being attached
#define HUB_TIMER_RESET 1               // the reset of a port
#define HUB_TIMER_DISABLE 2             // the end of a port
#define HUB_TIMER_NEW_HUB 3             // a new hub that has nothing to report

#define HUB_PORTS_MOST 7                // more are not used
#define HUB_POLLING_INTERVAL 0x10       // ms
#define HUB_ERRORS_MOST 3               // in a row; one more, and the hub is reset
#define HUB_DESCRIPTOR_ASKED 8          // so much of the hub descriptor is asked for

#define SETUP_TO_HUB SETUP_CLASS                    // s_setup::type of what a hub is asked and told
#define SETUP_TO_PORT (SETUP_CLASS | SETUP_PORT)

// features of a port and of the hub itself (USB), for SET_FEATURE and CLEAR_FEATURE. CHANGED = the bit that something has changed
#define FEATURE_PORT_ENABLE 1
#define FEATURE_PORT_RESET 4
#define FEATURE_PORT_POWER 8
#define FEATURE_CONNECTION_CHANGED 16
#define FEATURE_ENABLE_CHANGED 17
#define FEATURE_SUSPEND_CHANGED 18
#define FEATURE_OVERCURRENT_CHANGED 19
#define FEATURE_RESET_CHANGED 20
#define FEATURE_HUB_POWER_CHANGED 0
#define FEATURE_HUB_OVERCURRENT_CHANGED 1

#define HUB_POWER_CHANGED 1             // bits of the hub's own status
#define HUB_OVERCURRENT_CHANGED 2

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
	KeInitializeTimerEx(&g_hub_timer, NotificationTimer);
	g_new_hub = 0;
}

// The order to reset a port was sent. If the hub has taken it, the end of the reset comes as a change of the port
// (usb_hub_handle_port_changes); if not, the reset has failed, and the enumeration hears that now.
// @retail 0x40dd2a
void __stdcall usb_hub_reset_sent(s_request *request, void *context)
{
	if (request->status < 0)
	{
		KeCancelTimer(&g_hub_timer);
		((c_node *)context)->hub_reset_done(request->status, g_hub_port_device);
	}
}

// A port is disabled, or that has failed: tells the enumeration.
// @retail 0x40dd56
void __stdcall usb_hub_port_disabled(s_request *request, void *context)
{
	KeCancelTimer(&g_hub_timer);
	((c_node *)context)->port_disabled(request->status, g_hub_port_device);
}

// A device was connected: disables its port, which the reset by the enumeration enables again. Then usb_hub_device_connected
// goes on, also if that has failed.
// @retail 0x40dd7a
void __stdcall usb_hub_disable_before_enumeration(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_device_connected, node, SETUP_TO_PORT, CLEAR_FEATURE, FEATURE_PORT_ENABLE, hub->port, 0);
	node->send_request(&hub->request);
}

// Notes whether a hub is busy, and counts those that are.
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

// Timer of the hubs. A request of the attachment has taken too long: cancels it. A port was not reset or disabled in time: tells the
// enumeration that it has failed. A new hub had nothing to report for a while: it no longer counts as busy.
// @retail 0x40de0d
extern "C" void __stdcall usb_hub_timed_out(KDPC *, void *context, void *, void *)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	switch (g_hub_timer_purpose)
	{
	case HUB_TIMER_REQUEST:
		node->cancel_request(&hub->request);
		break;
	case HUB_TIMER_RESET:
		node->hub_reset_done(USB_FAILED, g_hub_port_device);
		break;
	case HUB_TIMER_DISABLE:
		node->port_disabled(USB_FAILED, g_hub_port_device);
		break;
	case HUB_TIMER_NEW_HUB:
		if (g_new_hub != 0)
		{
			usb_hub_set_active(g_new_hub, 0);
			g_new_hub = 0;
		}
		break;
	}
}

// Starts the timer: 10 s for a request of the attachment (the descriptors and the choice of the configuration), 75 ms for a new hub,
// 500 ms to reset or disable a port. A new hub that the timer was running for no longer counts as busy.
// @retail 0x40de7e
void __stdcall usb_hub_start_timer(dword purpose)
{
	if (g_new_hub != 0)
	{
		KeCancelTimer(&g_hub_timer);
		usb_hub_set_active(g_new_hub, 0);
		g_new_hub = 0;
	}
	LARGE_INTEGER due;
	if (purpose == HUB_TIMER_REQUEST)
		due.QuadPart = -MILLISECONDS(10000);
	else if (purpose == HUB_TIMER_NEW_HUB)
		due.QuadPart = -MILLISECONDS(75);
	else
		due.QuadPart = -MILLISECONDS(500);
	g_hub_timer_purpose = purpose;
	KeSetTimer(&g_hub_timer, due, &g_hub_timer_dpc);
}

// Takes one change bit of a port, acts on it and clears it at the hub; usb_hub_port_change_cleared calls this again for the next one.
//   reset       the enumeration hears how it went, if it waits for that
//   connection  the old device is removed; if there is a new one, usb_hub_disable_before_enumeration goes on with it
//   the others  are only cleared
// @retail 0x40dee1
void __stdcall usb_hub_handle_port_changes(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	word feature;
	if (hub->status.changed & PORT_RESETTING)
	{
		if (g_hub_timer_purpose == HUB_TIMER_RESET && g_hub_port_device != 0)
		{
			long status = 0;
			KeCancelTimer(&g_hub_timer);
			if (hub->status.current & PORT_ENABLED && !(hub->status.current & PORT_RESETTING))
			{
				if (hub->status.current & PORT_LOW_SPEED)
					status = USB_RESET_LOW_SPEED;
			}
			else
				status = USB_FAILED;
			c_node *device = g_hub_port_device;
			g_hub_port_device = 0;
			node->hub_reset_done(status, device);
		}
		hub->status.changed &= ~PORT_RESETTING;
		feature = FEATURE_RESET_CHANGED;
	}
	else if (hub->status.changed & PORT_CONNECTED)
	{
		byte port = hub->port;
		byte mask = 1 << (port - 1);
		if (hub->status.current & PORT_CONNECTED)
		{
			if (hub->connected & mask)
				node->device_removed(port);
			usb_hub_disable_before_enumeration(node);
			return;
		}
		if (hub->connected & mask)
		{
			hub->connected &= ~mask;
			node->device_removed(port);
		}
		hub->status.changed &= ~PORT_CONNECTED;
		feature = FEATURE_CONNECTION_CHANGED;
	}
	else if (hub->status.changed & PORT_ENABLED)
	{
		hub->status.changed &= ~PORT_ENABLED;
		feature = FEATURE_ENABLE_CHANGED;
	}
	else if (hub->status.changed & PORT_SUSPENDED)
	{
		hub->status.changed &= ~PORT_SUSPENDED;
		feature = FEATURE_SUSPEND_CHANGED;
	}
	else if (hub->status.changed & PORT_OVERCURRENT)
	{
		hub->status.changed &= ~PORT_OVERCURRENT;
		feature = FEATURE_OVERCURRENT_CHANGED;
	}
	else
	{
		hub->status.changed = 0;
		usb_hub_port_change_cleared(&hub->request, node);
		return;
	}
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_port_change_cleared, node, SETUP_TO_PORT, CLEAR_FEATURE, feature, hub->port, 0);
	node->send_request(&hub->request);
}

// The endpoints of a hub are closed: frees it. If the hub was taken out, this ends its removal; otherwise its attachment has failed, and
// the enumeration hears that. (It says USB_NO_MEMORY for each kind of failure.)
// @retail 0x40e02f
void __stdcall usb_hub_closed(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	node->set_extension(0);
	hub->flags &= ~HUB_USED;
	g_hubs_used--;
	if (hub->flags & HUB_REMOVED)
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

// Lets a hub reset or disable one of its ports, for the device `device` of the enumeration. The end is reported with hub_reset_done or
// port_disabled; if the hub is gone or has no such port, with hub_reset_done in both cases.
// @retail 0x40e092
void __stdcall usb_hub_set_port(c_node *node, byte port, c_node *device, byte disable)
{
	s_hub *hub = (s_hub *)node->get_extension();
	byte code = SET_FEATURE;
	word feature = FEATURE_PORT_RESET;
	dword purpose = HUB_TIMER_RESET;
	request_callback done = usb_hub_reset_sent;
	if (hub != 0 && hub->port_count >= port)
	{
		g_hub_port_device = device;
		if (disable)
		{
			code = CLEAR_FEATURE;
			feature = FEATURE_PORT_ENABLE;
			done = usb_hub_port_disabled;
			purpose = HUB_TIMER_DISABLE;
		}
		SET_CONTROL(&g_hub_port_request, 0, 0, 0, 0, done, node, SETUP_TO_PORT, code, feature, port, 0);
		usb_hub_start_timer(purpose);
		node->send_request(&g_hub_port_request);
	}
	else
		node->hub_reset_done(USB_NO_SUCH_PORT, device);
}

// Closes the control endpoint of a hub, the last one. Also what follows when its interrupt endpoint is closed.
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

// The halt of the interrupt endpoint is cleared: waits for changes again. If that has failed, the hub is reset.
// @retail 0x40e1cd
void __stdcall usb_hub_halt_cleared(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & HUB_REMOVED)
	{
		usb_hub_close(node);
		return;
	}
	if (request->status < 0)
	{
		hub->flags |= HUB_FAILED;
		node->reset_device();
		return;
	}
	SET_STATE(request, hub->endpoint, ENDPOINT_STATE_DATA0);
	node->send_request(request);
	SET_TRANSFER(request, hub->endpoint, &hub->status, hub->packet_size, DIRECTION_IN, 1, usb_hub_changes_read, node);
	node->send_request(request);
}

// A request for a status has failed: sends it again; the fourth error in a row resets the hub. usb_hub_change_cleared uses it as well,
// for a request without data and buffer. The length does not fit there: a mistake of the original.
__forceinline void retry_status_request(c_node *node, s_hub *hub, s_request *request)
{
	hub->errors++;
	if (hub->errors > HUB_ERRORS_MOST)
	{
		hub->flags |= HUB_FAILED;
		node->reset_device();
	}
	else
	{
		request->length = sizeof(hub->status);
		node->send_request(request);
	}
}

// The status of a port has arrived. After an error it is asked for again; after the fourth error in a row the hub is reset.
// @retail 0x40e25e
void __stdcall usb_hub_port_status_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & HUB_REMOVED)
		usb_hub_close(node);
	else if (request->status >= 0)
	{
		hub->errors = 0;
		usb_hub_handle_port_changes(node);
	}
	else
	{
		retry_status_request(node, hub, request);
	}
}

// A change of the hub itself is cleared: goes on with the ports. After an error it is tried again, at most three times.
// @retail 0x40e2b9
void __stdcall usb_hub_change_cleared(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & HUB_REMOVED)
		usb_hub_close(node);
	else if (request->status < 0)
	{
		retry_status_request(node, hub, request);
	}
	else
	{
		hub->errors = 0;
		usb_hub_ask_next_port(node);
	}
}

// Driver detach: the hub is gone, and with it all devices behind it. Its endpoints are closed when the request under way ends, which it
// does with an error; after HUB_FAILED there is none, so they are closed here.
// @retail 0x40e314
void __stdcall usb_hub_detach(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	hub->flags |= HUB_REMOVED;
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
	if (hub->flags & HUB_FAILED)
		usb_hub_close(node);
}

// The hub reports what has changed: bit 0 the hub itself, bit n port n. (Not as in s_hub::connected, where port 1 has bit 0.) After an
// error the halt of the endpoint is cleared; after the fourth in a row the hub is reset.
// @retail 0x40e364
void __stdcall usb_hub_changes_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & HUB_REMOVED)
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
		if (hub->errors > HUB_ERRORS_MOST)
		{
			hub->flags |= HUB_FAILED;
			node->reset_device();
		}
		else
		{
			SET_CONTROL(request, 0, 0, 0, 0, usb_hub_halt_cleared, node, SETUP_ENDPOINT, CLEAR_FEATURE, FEATURE_ENDPOINT_HALT, hub->number, 0);
			node->send_request(request);
		}
	}
}

// The status of the hub itself has arrived: clears one change of it, or goes on with the ports if there is none. After an error it is
// asked for again; after the fourth in a row the hub is reset.
// @retail 0x40e430
void __stdcall usb_hub_status_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & HUB_REMOVED)
	{
		usb_hub_close(node);
		return;
	}
	if (request->status < 0)
	{
		retry_status_request(node, hub, request);
		return;
	}
	word feature;
	hub->errors = 0;
	if (hub->status.changed & HUB_POWER_CHANGED)
	{
		feature = FEATURE_HUB_POWER_CHANGED;
		hub->status.changed &= ~HUB_POWER_CHANGED;
	}
	else if (hub->status.changed & HUB_OVERCURRENT_CHANGED)
	{
		feature = FEATURE_HUB_OVERCURRENT_CHANGED;
		hub->status.changed &= ~HUB_OVERCURRENT_CHANGED;
	}
	else
	{
		usb_hub_ask_next_port(node);
		return;
	}
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_change_cleared, node, SETUP_TO_HUB, CLEAR_FEATURE, feature, 0, 0);
	node->send_request(&hub->request);
}

// A port has power, or has failed to get it: goes on with the next one, then waits for changes.
// @retail 0x40e4f0
void __stdcall usb_hub_port_powered(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->port == hub->port_count)
	{
		hub->port = 0;
		SET_TRANSFER(&hub->request, hub->endpoint, &hub->status, hub->packet_size, DIRECTION_IN, 1, usb_hub_changes_read, node);
	}
	else
	{
		hub->port++;
		request->setup.index = hub->port;
	}
	node->send_request(&hub->request);
}

// Asks for the status of the next port with a change, or of the hub itself, which counts as port 0; waits for new changes if there is
// none left.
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
		SET_TRANSFER(&hub->request, hub->endpoint, &hub->status, hub->packet_size, DIRECTION_IN, 1, usb_hub_changes_read, node);
		usb_hub_set_active(hub, 0);
	}
	else if (hub->port == 0)
		SET_CONTROL(&hub->request, &hub->status, sizeof(hub->status), DIRECTION_IN, 0, usb_hub_status_read, node,
			SETUP_IN | SETUP_TO_HUB, GET_STATUS, 0, 0, sizeof(hub->status));
	else
		SET_CONTROL(&hub->request, &hub->status, sizeof(hub->status), DIRECTION_IN, 0, usb_hub_port_status_read, node,
			SETUP_IN | SETUP_TO_PORT, GET_STATUS, 0, hub->port, sizeof(hub->status));
	node->send_request(&hub->request);
}

// A change of a port was cleared, or that has failed: goes on with its next change, or with the next port.
// @retail 0x40e62e
void __stdcall usb_hub_port_change_cleared(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & HUB_REMOVED)
		usb_hub_close(node);
	else if (hub->status.changed != 0)
		usb_hub_handle_port_changes(node);
	else
		usb_hub_ask_next_port(node);
}

// A port has a new device and is disabled: hands the device to the enumeration and clears the change of the connection.
// @retail 0x40e65e
void __stdcall usb_hub_device_connected(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	hub->status.changed &= ~PORT_CONNECTED;
	byte mask = 1 << (hub->port - 1);
	node->device_connected(hub->port, ENUMERATION_TRIES);
	hub->connected |= mask;
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_port_change_cleared, node, SETUP_TO_PORT, CLEAR_FEATURE, FEATURE_CONNECTION_CHANGED, hub->port, 0);
	node->send_request(&hub->request);
}

// The hub has told its number of ports: the attachment is done, and the ports get power, port 1 first. After an error the hub is closed.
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
	if (hub->port_count > HUB_PORTS_MOST)
		hub->port_count = HUB_PORTS_MOST;
	usb_hub_start_timer(HUB_TIMER_NEW_HUB);
	g_new_hub = hub;
	usb_hub_set_active(hub, 1);
	node->attach_done(0);
	hub->port = 1;
	SET_CONTROL(&hub->request, 0, 0, 0, 0, usb_hub_port_powered, node, SETUP_TO_PORT, SET_FEATURE, FEATURE_PORT_POWER, 1, 0);
	node->send_request(&hub->request);
}

// The hub is configured: asks for its hub descriptor. After an error the hub is closed.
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
	SET_CONTROL(request, &g_hub_descriptors, HUB_DESCRIPTOR_ASKED, DIRECTION_IN, 1, usb_hub_descriptor_read, node,
		SETUP_IN | SETUP_TO_HUB, GET_DESCRIPTOR, DESCRIPTOR_VALUE(DESCRIPTOR_HUB), 0, HUB_DESCRIPTOR_ASKED);
	usb_hub_start_timer(HUB_TIMER_REQUEST);
	node->send_request(request);
}

// The configuration of the hub has arrived: opens its interrupt endpoint and selects the configuration. If it is too long, has no
// endpoint, or the endpoint cannot be opened, the hub is closed.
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
			while (descriptor[1] != DESCRIPTOR_ENDPOINT);
			s_endpoint_descriptor *endpoint = (s_endpoint_descriptor *)descriptor;
			if (endpoint->packet_size <= sizeof(hub->status))
				hub->packet_size = (byte)endpoint->packet_size;
			else
				hub->packet_size = sizeof(hub->status);
			hub->number = endpoint->address;
			SET_OPEN(request, endpoint->address, endpoint->attributes & ENDPOINT_TYPE_MASK, HUB_POLLING_INTERVAL, hub->packet_size);
			if (node->send_request(request) >= 0)
			{
				hub->endpoint = request->endpoint;
				SET_CONTROL(request, 0, 0, 0, 0, usb_hub_configured, node, 0, SET_CONFIGURATION, g_hub_descriptors.configuration.value, 0, 0);
				usb_hub_start_timer(HUB_TIMER_REQUEST);
				node->send_request(request);
				return;
			}
		}
	}
failed:
	usb_hub_close_control(request, node);
}

// Driver attach: takes a free hub and asks for the configuration. Refuses the device if all hubs are in use.
// @retail 0x40e92b
void __stdcall usb_hub_attach(c_node *node)
{
	dword i = 0;
	if (g_hubs_used < g_hub_count)
	{
		while (g_hubs[i].flags & HUB_USED)
			i++;
		g_hubs_used++;
		s_hub *hub = &g_hubs[i];
		node->set_extension(hub);
		hub->flags = hub->flags & ~(HUB_REMOVED | HUB_FAILED) | HUB_USED;
		hub->connected = 0;
		hub->errors = 0;
		SET_OPEN_CONTROL(&hub->request);
		node->send_request(&hub->request);
		SET_CONTROL(&hub->request, &g_hub_descriptors, sizeof(g_hub_descriptors), DIRECTION_IN, 1, usb_hub_configuration_read, node,
			SETUP_IN, GET_DESCRIPTOR, DESCRIPTOR_VALUE(DESCRIPTOR_CONFIGURATION), 0, sizeof(g_hub_descriptors));
		KeInitializeDpc(&g_hub_timer_dpc, usb_hub_timed_out, node);
		usb_hub_start_timer(HUB_TIMER_REQUEST);
		node->send_request(&hub->request);
	}
	else
		node->attach_done(USB_NO_MEMORY);
}
