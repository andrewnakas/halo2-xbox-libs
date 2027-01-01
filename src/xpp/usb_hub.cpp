// The driver of external hubs. Begin with usb_hub_attach. The attachment goes on through usb_hub_configuration_read and
// usb_hub_configured to usb_hub_descriptor_read, which tells the enumeration that the hub is attached and switches on the power
// of the first port; usb_hub_port_powered does that for the others. From then on the driver waits for reports of the hub:
//   usb_hub_changes_read         the hub tells which ports have changed
//   usb_hub_ask_next_port        asks for the status of these ports, one after the other
//   usb_hub_handle_port_changes  acts on a change and clears it at the hub; new devices are handed to the enumeration
// The enumeration in turn calls usb_hub_set_port to have a port reset or disabled.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

struct s_hub_descriptor { byte length, type, port_count; };     // the beginning of it (USB)
CHECK_SIZE(s_hub_descriptor, 0x3);
struct s_hub_configuration { byte length, type; word total_length; byte interface_count, value; byte rest[0x2a]; };    // as s_configuration
CHECK_SIZE(s_hub_configuration, 0x30);

extern union u_hub_descriptors
{
	byte bytes[0x30];
	s_hub_configuration configuration;
	s_hub_descriptor hub;
} g_hub_descriptors;                      // of the hub that is being attached: the descriptor of its configuration, later of the hub
extern s_request g_hub_port_request;      // resets or disables a port
extern c_node *g_hub_port_device;         // the device behind that port
extern KDPC g_hub_timer_dpc;              // for g_hub_timer; there is one timer for all hubs,
extern dword g_hub_timer_purpose;         // and this is what it waits for:

#define k_hub_timer_request 0             // a request while a hub is being attached
#define k_hub_timer_reset 1               // the reset of a port
#define k_hub_timer_disable 2             // the disabling of a port
#define k_hub_timer_new_hub 3             // the first report of a new hub

#define k_hubs_most 14                    // records for external hubs, with g_more_hubs,
#define k_hubs_usual 6                    // and without
#define k_hub_ports_most 7                // further ones are not used
#define k_hub_polling_interval 0x10       // frames
#define k_hub_errors_most 3               // in a row; one more, and the hub is reset
#define k_hub_descriptor_asked 8          // how many bytes of the hub descriptor are asked for

#define k_setup_to_hub k_setup_class                    // s_setup::type of what a hub is asked and told
#define k_setup_to_port (k_setup_class | k_setup_port)

// Features of a port and of the hub itself (USB), for k_set_feature and k_clear_feature. To clear one that ends in `changed` tells the hub
// that we have seen the change.
#define k_feature_port_enable 1
#define k_feature_port_reset 4
#define k_feature_port_power 8
#define k_feature_connection_changed 16
#define k_feature_enable_changed 17
#define k_feature_suspend_changed 18
#define k_feature_overcurrent_changed 19
#define k_feature_reset_changed 20
#define k_feature_hub_power_changed 0
#define k_feature_hub_overcurrent_changed 1

#define k_hub_power_changed 1             // bits of u_port_status::changed when it is the status of the hub itself
#define k_hub_overcurrent_changed 2

// Fills a request for the next report of the hub, which arrives in hub->status when something has changed; then
// usb_hub_changes_read goes on.
#define SET_WAIT_FOR_CHANGES(r, hub, node) \
	SET_TRANSFER(r, (hub)->endpoint, &(hub)->status, (hub)->packet_size, k_direction_in, k_may_be_short, usb_hub_changes_read, node)

void __stdcall usb_hub_device_connected(s_request *request, void *context);
void __stdcall usb_hub_changes_read(s_request *request, void *context);

// Allocates the records for as many as there may be and sets up their timer (driver start of the external hubs). The needs of the
// hubs are not reported here, because c_needs::sum_needs knows them.
// @retail 0x409347
void __stdcall usb_hub_start(c_needs *)
{
	g_hub_count = g_more_hubs ? k_hubs_most : k_hubs_usual;
	g_hubs_used = 0;
	g_hubs = (s_hub *)usb_allocate_at_start(g_hub_count * sizeof(s_hub), k_pool_tag_hubs);
	memset(g_hubs, 0, g_hub_count * sizeof(s_hub));
	KeInitializeTimerEx(&g_hub_timer, NotificationTimer);
	g_new_hub = 0;
}

// Takes the answer to the order to reset a port. If the hub has taken the order there is nothing to do yet: the end of the reset
// comes later, as a change of the port (usb_hub_handle_port_changes). If not, the enumeration is told that the reset has failed.
// @retail 0x40dd2a
void __stdcall usb_hub_reset_sent(s_request *request, void *context)
{
	if (request->status < 0)
	{
		KeCancelTimer(&g_hub_timer);
		((c_node *)context)->hub_reset_done(request->status, g_hub_port_device);
	}
}

// Tells the enumeration that a port is disabled, or that this has failed.
// @retail 0x40dd56
void __stdcall usb_hub_port_disabled(s_request *request, void *context)
{
	KeCancelTimer(&g_hub_timer);
	((c_node *)context)->port_disabled(request->status, g_hub_port_device);
}

// Disables the port of a new device; the reset by the enumeration enables it again. Then usb_hub_device_connected goes on,
// whether this has worked or not.
// @retail 0x40dd7a
void __stdcall usb_hub_disable_before_enumeration(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	SET_CONTROL_NO_DATA(&hub->request, usb_hub_device_connected, node, k_setup_to_port, k_clear_feature, k_feature_port_enable, hub->port);
	node->send_request(&hub->request);
}

// Notes whether a hub is active, and counts the hubs that are. A hub is active while it is new, and from each report until all
// its changes are handled.
// @retail 0x40ddd7
void __stdcall usb_hub_set_active(s_hub *hub, dword active)
{
	if (hub->active && !active)
	{
		usb_hub_count_idle();
		hub->active = 0;
	}
	else if (!hub->active && active)
	{
		usb_hub_count_active();
		hub->active = 1;
	}
}

// Acts when the timer of the hubs has run out:
//   a request of the attachment has taken too long     cancels it
//   a port was not reset or disabled in time           tells the enumeration that this has failed
//   a new hub has not reported anything                no longer counts it as active
// Only the first of these cancels what is under way. As in the original the order to reset or disable a port is not canceled when
// its time has run out: if the hub answers it later anyway, usb_hub_port_disabled, or usb_hub_reset_sent after an error, tells
// the enumeration a second time.
// @retail 0x40de0d
extern "C" void __stdcall usb_hub_timed_out(KDPC *, void *context, void *, void *)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	switch (g_hub_timer_purpose)
	{
	case k_hub_timer_request:
		node->cancel_request(&hub->request);
		break;
	case k_hub_timer_reset:
		node->hub_reset_done(k_usb_failed, g_hub_port_device);
		break;
	case k_hub_timer_disable:
		node->port_disabled(k_usb_failed, g_hub_port_device);
		break;
	case k_hub_timer_new_hub:
		if (g_new_hub != 0)
		{
			usb_hub_set_active(g_new_hub, 0);
			g_new_hub = 0;
		}
		break;
	}
}

// Starts the timer of the hubs: 10 s for a request of an attachment, 75 ms for the first report of a new hub, 500 ms to reset
// or disable a port. If it was running for a new hub, that one no longer counts as active.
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
	if (purpose == k_hub_timer_request)
		due.QuadPart = -MILLISECONDS(10000);
	else if (purpose == k_hub_timer_new_hub)
		due.QuadPart = -MILLISECONDS(75);
	else
		due.QuadPart = -MILLISECONDS(500);
	g_hub_timer_purpose = purpose;
	KeSetTimer(&g_hub_timer, due, &g_hub_timer_dpc);
}

// Acts on one change of the port that was asked and clears it at the hub. Then usb_hub_port_change_cleared calls this again for
// the next one.
//   reset        tells the enumeration the result, if it waits for a reset. Which hub and port it waits for is not compared
//   connection   removes the old device; if there is a new one, usb_hub_disable_before_enumeration goes on with it
//   the others   are only cleared
// @retail 0x40dee1
void __stdcall usb_hub_handle_port_changes(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	word feature;
	// each branch handles one change and chooses the feature that clears it at the hub
	if (hub->status.changed & k_port_resetting)
	{
		if (g_hub_timer_purpose == k_hub_timer_reset && g_hub_port_device != 0)
		{
			long status = 0;
			KeCancelTimer(&g_hub_timer);
			if (hub->status.current & k_port_enabled && !(hub->status.current & k_port_resetting))
			{
				if (hub->status.current & k_port_low_speed)
					status = k_usb_reset_low_speed;
			}
			else
				status = k_usb_failed;
			c_node *device = g_hub_port_device;
			g_hub_port_device = 0;
			node->hub_reset_done(status, device);
		}
		hub->status.changed &= ~k_port_resetting;
		feature = k_feature_reset_changed;
	}
	else if (hub->status.changed & k_port_connected)
	{
		byte port = hub->port;
		byte mask = 1 << (port - 1);
		if (hub->status.current & k_port_connected)
		{
			if (hub->connected & mask)            // another device was there, which was never reported as gone
				node->device_removed(port);
			usb_hub_disable_before_enumeration(node);
			return;
		}
		if (hub->connected & mask)
		{
			hub->connected &= ~mask;
			node->device_removed(port);
		}
		hub->status.changed &= ~k_port_connected;
		feature = k_feature_connection_changed;
	}
	else if (hub->status.changed & k_port_enabled)
	{
		hub->status.changed &= ~k_port_enabled;
		feature = k_feature_enable_changed;
	}
	else if (hub->status.changed & k_port_suspended)
	{
		hub->status.changed &= ~k_port_suspended;
		feature = k_feature_suspend_changed;
	}
	else if (hub->status.changed & k_port_overcurrent)
	{
		hub->status.changed &= ~k_port_overcurrent;
		feature = k_feature_overcurrent_changed;
	}
	else
	{
		hub->status.changed = 0;
		usb_hub_port_change_cleared(&hub->request, node);
		return;
	}
	// clear the change at the hub
	SET_CONTROL_NO_DATA(&hub->request, usb_hub_port_change_cleared, node, k_setup_to_port, k_clear_feature, feature, hub->port);
	node->send_request(&hub->request);
}

// Frees the record of a hub whose endpoints are closed. If the hub was taken out, this ends its removal. Otherwise its
// attachment has failed; the enumeration gets k_usb_no_memory, whatever the reason was.
// @retail 0x40e02f
void __stdcall usb_hub_closed(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	node->set_extension(0);
	hub->flags &= ~k_hub_used;
	g_hubs_used--;
	if (hub->flags & k_hub_removed)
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
		node->attach_done(k_usb_no_memory);
}

// Tells the hub `node` to reset one of its ports, or to disable it if `disable` is not 0. `device` is the device behind the port,
// which is being enumerated. The end is reported with hub_reset_done or port_disabled. As in the original a hub that is gone or
// has no such port is reported with hub_reset_done in both cases: after an order to disable the port that leads back here, again
// and again, unless the device was taken out, too.
// @retail 0x40e092
void __stdcall usb_hub_set_port(c_node *node, byte port, c_node *device, byte disable)
{
	s_hub *hub = (s_hub *)node->get_extension();
	byte code = k_set_feature;
	word feature = k_feature_port_reset;
	dword purpose = k_hub_timer_reset;
	request_callback done = usb_hub_reset_sent;
	if (hub != 0 && hub->port_count >= port)
	{
		g_hub_port_device = device;
		if (disable)
		{
			code = k_clear_feature;
			feature = k_feature_port_enable;
			done = usb_hub_port_disabled;
			purpose = k_hub_timer_disable;
		}
		SET_CONTROL_NO_DATA(&g_hub_port_request, done, node, k_setup_to_port, code, feature, port);
		usb_hub_start_timer(purpose);
		node->send_request(&g_hub_port_request);
	}
	else
		node->hub_reset_done(k_usb_no_such_port, device);
}

// Closes the control endpoint of a hub, the last one to be closed, and the only one if the interrupt endpoint could not be opened.
// Then usb_hub_closed goes on.
// @retail 0x40e179
void __stdcall usb_hub_close_control(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	SET_CLOSE_CONTROL(request, usb_hub_closed, node);
	node->send_request(request);
}

// Closes the endpoints of a hub. This closes the interrupt endpoint; then usb_hub_close_control goes on.
// @retail 0x40e19b
void __stdcall usb_hub_close(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	SET_CLOSE(&hub->request, hub->endpoint, usb_hub_close_control, node);
	node->send_request(&hub->request);
}

// Gives a hub up after an error that does not go away: resets it, as if it had been taken out and put back in.
__forceinline void reset_failed_hub(c_node *node, s_hub *hub)
{
	hub->flags |= k_hub_failed;
	node->reset_device();
}

// Goes on after the hub was told to clear the halt of its interrupt endpoint: clears it on our side, too, and waits for the next
// report. If the hub has not cleared it, the hub is reset.
// @retail 0x40e1cd
void __stdcall usb_hub_halt_cleared(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & k_hub_removed)
	{
		usb_hub_close(node);
		return;
	}
	if (request->status < 0)
	{
		reset_failed_hub(node, hub);
		return;
	}
	SET_STATE(request, hub->endpoint, k_endpoint_state_data0);
	node->send_request(request);
	SET_WAIT_FOR_CHANGES(request, hub, node);
	node->send_request(request);
}

// Sends a request for a status again after an error; the fourth error in a row resets the hub. The request goes out with the length of a
// status, four bytes, whatever it was; for usb_hub_change_cleared, whose request has no data, that is wrong.
__forceinline void retry_status_request(c_node *node, s_hub *hub, s_request *request)
{
	hub->errors++;
	if (hub->errors > k_hub_errors_most)
		reset_failed_hub(node, hub);
	else
	{
		request->length = sizeof(hub->status);
		node->send_request(request);
	}
}

// Handles the changes of a port whose status has arrived in hub->status. On error it retries up to k_hub_errors_most times.
// @retail 0x40e25e
void __stdcall usb_hub_port_status_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & k_hub_removed)
		usb_hub_close(node);
	else if (request->status >= 0)
	{
		hub->errors = 0;
		usb_hub_handle_port_changes(node);
	}
	else
		retry_status_request(node, hub, request);
}

// Goes on with the ports after a change of the hub itself was cleared. A fourth error in a row resets the hub. As in
// the original the order is sent again by retry_status_request, which is made for reading a status: it has neither data nor a
// buffer, but now goes out with four bytes of data at a null pointer.
// @retail 0x40e2b9
void __stdcall usb_hub_change_cleared(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & k_hub_removed)
		usb_hub_close(node);
	else if (request->status < 0)
		retry_status_request(node, hub, request);
	else
	{
		hub->errors = 0;
		usb_hub_ask_next_port(node);
	}
}

// Takes back a hub that was taken out, and removes all devices behind it (driver detach). The endpoints of the hub are closed by
// one of the next callbacks, which look at k_hub_removed for that. After k_hub_failed no request is under way and no callback
// comes anymore, so the endpoints are closed here. As in the original usb_hub_device_connected does not look at k_hub_removed: if a new
// device is just on its way to it, that device is still added afterward, and nothing removes it.
// @retail 0x40e314
void __stdcall usb_hub_detach(c_node *node)
{
	s_hub *hub = (s_hub *)node->get_extension();
	hub->flags |= k_hub_removed;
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
	if (hub->flags & k_hub_failed)
		usb_hub_close(node);
}

// Notes what a hub has reported as changed, and begins to ask about it. In the report bit 0 is the hub itself and bit n port n.
// (In s_hub::connected port 1 has bit 0.) After an error it asks the hub to clear the halt. A failed request or a fourth
// error in a row resets the hub.
// @retail 0x40e364
void __stdcall usb_hub_changes_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & k_hub_removed)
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
		if (hub->errors > k_hub_errors_most)
			reset_failed_hub(node, hub);
		else
		{
			SET_CONTROL_NO_DATA(request, usb_hub_halt_cleared, node, k_setup_endpoint, k_clear_feature, k_feature_endpoint_halt, hub->endpoint_address);
			node->send_request(request);
		}
	}
}

// Clears one change of the hub itself, whose status has arrived in hub->status, or goes on with the ports if there is none.
// After an error the hub is asked again, up to k_hub_errors_most times.
// @retail 0x40e430
void __stdcall usb_hub_status_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & k_hub_removed)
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
	if (hub->status.changed & k_hub_power_changed)
	{
		feature = k_feature_hub_power_changed;
		hub->status.changed &= ~k_hub_power_changed;
	}
	else if (hub->status.changed & k_hub_overcurrent_changed)
	{
		feature = k_feature_hub_overcurrent_changed;
		hub->status.changed &= ~k_hub_overcurrent_changed;
	}
	else
	{
		usb_hub_ask_next_port(node);
		return;
	}
	SET_CONTROL_NO_DATA(&hub->request, usb_hub_change_cleared, node, k_setup_to_hub, k_clear_feature, feature, 0);
	node->send_request(&hub->request);
}

// Switches on the power of the next port, whether that has worked for the one before or not. After the last port it waits for the
// first report of the hub. That the hub was taken out is only seen when that request ends.
// @retail 0x40e4f0
void __stdcall usb_hub_port_powered(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->port == hub->port_count)
	{
		hub->port = 0;
		SET_WAIT_FOR_CHANGES(&hub->request, hub, node);
	}
	else
	{
		hub->port++;
		request->setup.index = hub->port;
	}
	node->send_request(&hub->request);
}

// Asks for the status of the next port that has changed, or of the hub itself, which counts as port 0. If none is left, this
// waits for the next report.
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
		SET_WAIT_FOR_CHANGES(&hub->request, hub, node);
		usb_hub_set_active(hub, 0);
	}
	else if (hub->port == 0)
		SET_CONTROL(&hub->request, &hub->status, sizeof(hub->status), k_direction_in, k_all_or_error, usb_hub_status_read, node,
			k_setup_in | k_setup_to_hub, k_get_status, 0, 0, sizeof(hub->status));
	else
		SET_CONTROL(&hub->request, &hub->status, sizeof(hub->status), k_direction_in, k_all_or_error, usb_hub_port_status_read, node,
			k_setup_in | k_setup_to_port, k_get_status, 0, hub->port, sizeof(hub->status));
	node->send_request(&hub->request);
}

// Handles the next change of the port, or asks for the next port if there is none. Whether the hub has cleared the change before
// makes no difference.
// @retail 0x40e62e
void __stdcall usb_hub_port_change_cleared(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	if (hub->flags & k_hub_removed)
		usb_hub_close(node);
	else if (hub->status.changed != 0)
		usb_hub_handle_port_changes(node);
	else
		usb_hub_ask_next_port(node);
}

// Hands a new device to the enumeration and clears the change of the connection at the hub. The port is disabled by now, unless
// that has failed.
// @retail 0x40e65e
void __stdcall usb_hub_device_connected(s_request *, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	hub->status.changed &= ~k_port_connected;
	byte mask = 1 << (hub->port - 1);
	node->device_connected(hub->port, k_enumeration_retries);
	hub->connected |= mask;
	SET_CONTROL_NO_DATA(&hub->request, usb_hub_port_change_cleared, node, k_setup_to_port, k_clear_feature, k_feature_connection_changed, hub->port);
	node->send_request(&hub->request);
}

// Takes the port count from the hub descriptor, up to k_hub_ports_most, and reports the attachment. Then it
// switches on the power of port 1. After an error the hub is closed.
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
	// the end of the attachment
	hub->port_count = g_hub_descriptors.hub.port_count;
	if (hub->port_count > k_hub_ports_most)
		hub->port_count = k_hub_ports_most;
	usb_hub_start_timer(k_hub_timer_new_hub);
	g_new_hub = hub;
	usb_hub_set_active(hub, 1);
	node->attach_done(0);
	// the power of the first port
	hub->port = 1;
	SET_CONTROL_NO_DATA(&hub->request, usb_hub_port_powered, node, k_setup_to_port, k_set_feature, k_feature_port_power, 1);
	node->send_request(&hub->request);
}

// Asks the hub for its hub descriptor, after its configuration was selected. After an error the hub is closed.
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
	SET_CONTROL(request, &g_hub_descriptors, k_hub_descriptor_asked, k_direction_in, k_may_be_short, usb_hub_descriptor_read, node,
		k_setup_in | k_setup_to_hub, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_hub), 0, k_hub_descriptor_asked);
	usb_hub_start_timer(k_hub_timer_request);
	node->send_request(request);
}

// Opens the interrupt endpoint, which it finds in the descriptor of the hub's configuration, and selects the configuration. The
// hub is closed if the descriptor has not come, is longer than our room for it or has no endpoint, or if the endpoint cannot be
// opened.
// @retail 0x40e805
void __stdcall usb_hub_configuration_read(s_request *request, void *context)
{
	c_node *node = (c_node *)context;
	s_hub *hub = (s_hub *)node->get_extension();
	KeCancelTimer(&g_hub_timer);
	if (request->status >= 0)
	{
		// looks for the first endpoint after the descriptor of the configuration; a hub has only this one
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
			while (descriptor[1] != k_descriptor_endpoint);
			s_endpoint_descriptor *endpoint = (s_endpoint_descriptor *)descriptor;
			if (endpoint->packet_size <= sizeof(hub->status))
				hub->packet_size = (byte)endpoint->packet_size;
			else
				hub->packet_size = sizeof(hub->status);
			hub->endpoint_address = endpoint->address;
			SET_OPEN(request, endpoint->address, endpoint->attributes & k_endpoint_type_mask, k_hub_polling_interval, hub->packet_size);
			if (node->send_request(request) >= 0)
			{
				hub->endpoint = request->endpoint;
				SET_CONTROL_NO_DATA(request, usb_hub_configured, node, 0, k_set_configuration, g_hub_descriptors.configuration.value, 0);
				usb_hub_start_timer(k_hub_timer_request);
				node->send_request(request);
				return;
			}
		}
	}
failed:
	usb_hub_close_control(request, node);
}

// Takes a free record for a new hub and asks for the descriptor of its configuration (driver attach). Refuses the hub if all
// records are used.
// @retail 0x40e92b
void __stdcall usb_hub_attach(c_node *node)
{
	dword i = 0;
	if (g_hubs_used < g_hub_count)
	{
		while (g_hubs[i].flags & k_hub_used)
			i++;
		g_hubs_used++;
		s_hub *hub = &g_hubs[i];
		node->set_extension(hub);
		hub->flags = hub->flags & ~(k_hub_removed | k_hub_failed) | k_hub_used;
		hub->connected = 0;
		hub->errors = 0;
		SET_OPEN_CONTROL(&hub->request);
		node->send_request(&hub->request);
		SET_CONTROL(&hub->request, &g_hub_descriptors, sizeof(g_hub_descriptors), k_direction_in, k_may_be_short,
			usb_hub_configuration_read, node,
			k_setup_in, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_configuration), 0, sizeof(g_hub_descriptors));
		// From now on usb_hub_timed_out gets this hub, also when the timer runs for a port of another one. That does no harm: only for a request
		// of the attachment does it need the hub; for a port it takes the device from g_hub_port_device.
		KeInitializeDpc(&g_hub_timer_dpc, usb_hub_timed_out, node);
		usb_hub_start_timer(k_hub_timer_request);
		node->send_request(&hub->request);
	}
	else
		node->attach_done(k_usb_no_memory);
}
