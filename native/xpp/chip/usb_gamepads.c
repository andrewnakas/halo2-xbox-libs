// The gamepads at the made-up USB controller (usb_chip.h). A gamepad as it is sold is a hub with three ports: behind the first one sits the gamepad itself, and
// the other two are its sockets, which are empty here. Begin with usb_gamepad_packet, which gets each packet for one of the two.
#include <string.h>
#include "usb_chip.h"

enum
{
	k_order_packet, k_to_device, k_to_console,                    // which way a packet goes
	// whom an order is for: its first byte. k_of_this_console is for the gamepad, too, but no standard has its orders. k_answers: the data goes to the console
	k_for_device = 0, k_for_endpoint = 2, k_for_hub = 0x20, k_for_gamepad = 0x21, k_for_port = 0x23, k_of_this_console = 0x41, k_answers = 0x80,
	// what it asks for: its second byte
	k_get_status = 0, k_clear = 1, k_set = 3, k_set_address = 5, k_get_descriptor = 6, k_get_report = 1, k_set_report = 9, k_set_configuration = 9,
	k_get_capabilities = 1,
	k_of_device = 1, k_of_configuration = 2,                      // which descriptor: its fourth byte
	// a port of the hub: how it is, the same 16 higher for what has changed, and what an order sets there
	k_connected = 1, k_enabled = 2, k_resetting = 0x10, k_powered = 0x100, k_set_enabled = 1, k_set_reset = 4, k_set_power = 8,
	k_hub_ports = 3, k_reset_time = 10,                           // milliseconds
	k_hub_reports = 1, k_pad_reports = 2, k_pad_orders = 2,       // endpoints
	k_report_size = k_usb_gamepad_data + 2, k_order_size = 6,     // of a report, and of the setting of the motors, with a number and the size in front
	k_our_gamepad_kind = 0x21,                                    // a choice of ours, the same as in native/xpp/variables.cpp. A real gamepad says its own number
};

// ---- what the devices say of themselves: the descriptors of the USB standard. Where the library does not look at a number, it is made up

static const uint8_t k_hub[] = { 18, 1, 0x10, 1, 9, 0, 0, 8, 0x34, 0x12, 0x78, 0x56, 0, 1, 0, 0, 0, 1 };                   // of the device: it is a hub
static const uint8_t k_hub_setup[] = {
	9, 2, 25, 0, 1, 1, 0, 0x80, 50,                               // the configuration: 25 bytes in all, one interface,
	9, 4, 0, 0, 1, 9, 0, 0, 0,                                    // of a hub, with one endpoint,
	7, 5, 0x81, 3, 1, 0, 16 };                                    // through which it tells which port has changed
static const uint8_t k_hub_itself[] = { 9, 0x29, k_hub_ports, 0, 0, 50, 0, 0, 0xff };
static const uint8_t k_pad[] = { 18, 1, 0x10, 1, 0, 0, 0, 8, 0x34, 0x12, 0x78, 0x56, 0, 1, 0, 0, 0, 1 };
static const uint8_t k_pad_setup[] = {
	9, 2, 32, 0, 1, 1, 0, 0x80, 50,
	9, 4, 0, 0, 2, 0x58, 0x42, 0, 0,                              // the console's own class for input devices
	7, 5, 0x82, 3, 32, 0, 4,                                      // the reports, asked for every 4 milliseconds
	7, 5, 0x02, 3, 32, 0, 4 };                                    // the settings of the motors
static const uint8_t k_pad_itself[] = { 16, 0x42, 0, 1, k_our_gamepad_kind, 2, k_report_size, k_order_size, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };

// ---- the hub

// A port has these bits from now on besides its power. changed: which of them the console is told of.
static void port_changes(s_usb_gamepad *gamepad, uint32_t bits, uint32_t changed)
{
	gamepad->port = (gamepad->port & (0xffff0000 | k_powered)) | bits | changed << 16;
}

void usb_gamepad_reset(s_usb_gamepad *gamepad)
{
	memset(&gamepad->hub, 0, sizeof(gamepad->hub));
	memset(&gamepad->pad, 0, sizeof(gamepad->pad));
	gamepad->port = gamepad->port_reset = 0;
}

void usb_gamepad_pass_time(s_usb_gamepad *gamepad)
{
	if (gamepad->port_reset != 0 && --gamepad->port_reset == 0)
	{
		memset(&gamepad->pad, 0, sizeof(gamepad->pad));
		port_changes(gamepad, k_connected | k_enabled, k_resetting);
	}
}

// ---- the orders. Each function puts the answer into the device; without one it leaves it empty

static void answer(s_usb_device *device, const void *data, uint32_t size)
{
	memcpy(device->answer, data, size);
	device->answer_size = size;
}

// What every device understands. Returns whether the order was one of these.
static int take_common_order(s_usb_device *device, const uint8_t *setup, uint32_t setup_size, const uint8_t *itself)
{
	const uint32_t who = device->order[0], what = device->order[1], kind = device->order[3];

	if (who == k_for_device && what == k_set_address)
		device->new_address = device->order[2] | 0x100;           // so that 0 is no address here
	else if (who == k_for_device && what == k_set_configuration)
		device->marks = 0;
	else if (who == (k_for_device | k_answers) && what == k_get_descriptor && kind == k_of_device)
		answer(device, itself, itself[0]);
	else if (who == (k_for_device | k_answers) && what == k_get_descriptor && kind == k_of_configuration)
		answer(device, setup, setup_size);
	else if (who == k_for_endpoint && what == k_clear)            // an endpoint is no longer halted: here none ever is
		device->marks &= ~(1u << ((device->order[4] & 0xf) + (device->order[4] & k_answers ? 16 : 0)));
	else
		return 0;
	return 1;
}

static void take_hub_order(s_usb_gamepad *gamepad)
{
	static const uint8_t k_all_is_well[4];
	s_usb_device *hub = &gamepad->hub;
	const uint32_t who = hub->order[0], what = hub->order[1], value = hub->order[2], port = hub->order[4];
	uint32_t empty = k_powered;

	if (take_common_order(hub, k_hub_setup, sizeof(k_hub_setup), k_hub))
		return;
	if (who == (k_for_hub | k_answers) && what == k_get_descriptor)
		answer(hub, k_hub_itself, sizeof(k_hub_itself));
	else if (who == (k_for_hub | k_answers) && what == k_get_status)
		answer(hub, k_all_is_well, sizeof(k_all_is_well));
	else if (who == (k_for_port | k_answers) && what == k_get_status)
		answer(hub, port == 1 ? &gamepad->port : &empty, 4);
	else if (who == k_for_port && what == k_set && port == 1 && value == k_set_power)
	{
		gamepad->port |= k_powered;
		port_changes(gamepad, k_connected, k_connected);
	}
	else if (who == k_for_port && what == k_set && port == 1 && value == k_set_reset)
		gamepad->port_reset = k_reset_time;
	else if (who == k_for_port && what == k_clear && port == 1)   // the port is switched off, or a change was noticed
		gamepad->port &= ~(value == k_set_enabled ? k_enabled : value >= 16 ? 1u << value : 0);
	else if (who != k_for_port && who != k_for_hub)
		hub->halted = 1;
}

static void make_report(const s_usb_gamepad *gamepad, uint8_t *report)
{
	report[0] = 0;
	report[1] = k_report_size;
	memcpy(report + 2, gamepad->data, k_usb_gamepad_data);
}

// The motors get their speeds: a number, the size, and 16 bits for each.
static void set_motors(s_usb_gamepad *gamepad, const uint8_t *order, uint32_t size)
{
	if (size != k_order_size)
		return;
	memcpy(gamepad->motors, order + 2, sizeof(gamepad->motors));
	gamepad->orders++;
}

static void take_pad_order(s_usb_gamepad *gamepad)
{
	s_usb_device *pad = &gamepad->pad;
	const uint32_t who = pad->order[0], what = pad->order[1], kind = pad->order[3];
	uint8_t bytes[k_report_size];

	if (take_common_order(pad, k_pad_setup, sizeof(k_pad_setup), k_pad))
		return;
	if (who == (k_of_this_console | k_answers) && what == k_get_descriptor)
		answer(pad, k_pad_itself, sizeof(k_pad_itself));
	else if (who == (k_of_this_console | k_answers) && what == k_get_capabilities)            // which bits of a report does it use? All of them
	{
		memset(bytes, 0xff, sizeof(bytes));
		bytes[0] = 0;
		bytes[1] = kind == 1 ? k_report_size : k_order_size;
		answer(pad, bytes, bytes[1]);
	}
	else if (who == (k_for_gamepad | k_answers) && what == k_get_report)
	{
		make_report(gamepad, bytes);
		answer(pad, bytes, sizeof(bytes));
	}
	else if (who != k_for_gamepad || what != k_set_report)        // the motors: their speeds come behind the order
		pad->halted = 1;
}

// ---- packets

// A packet for the control endpoint: an order, its data, or the empty packet at the end, which goes the other way.
static int control_packet(s_usb_gamepad *gamepad, s_usb_device *device, uint32_t direction, uint8_t *data, uint32_t size)
{
	const uint32_t wanted = device->order[6] | device->order[7] << 8;
	uint32_t left;

	if (direction == k_order_packet)
	{
		memcpy(device->order, data, sizeof(device->order));
		device->answer_size = device->answer_sent = device->received_size = device->halted = 0;
		if (device == &gamepad->hub)
			take_hub_order(gamepad);
		else
			take_pad_order(gamepad);
		return size;
	}
	if (device->halted)
		return k_usb_halt;
	if (direction == k_to_device)
	{
		if (!(device->order[0] & k_answers) && device->received_size + size <= sizeof(device->received))
		{
			memcpy(device->received + device->received_size, data, size);
			device->received_size += size;
		}
		return size;
	}
	if (device->order[0] & k_answers)
	{
		left = (device->answer_size < wanted ? device->answer_size : wanted) - device->answer_sent;
		if (left > 8)                                             // bytes in a packet of this endpoint
			left = 8;
		memcpy(data, device->answer + device->answer_sent, left);
		device->answer_sent += left;
		return left;
	}
	// the end of an order without an answer: only now it counts
	if (device == &gamepad->pad && device->order[0] == k_for_gamepad)
		set_motors(gamepad, device->received, device->received_size);
	if (device->new_address != 0)
	{
		device->address = device->new_address & 0xff;
		device->new_address = 0;
	}
	return 0;
}

// The gamepad gets a packet of `size` bytes, or is asked for one. direction: 0 an order, 1 data for the device, 2 data for the console. Returns how many bytes
// have moved, or k_usb_silence if neither the hub nor the gamepad behind it has this address.
int usb_gamepad_packet(s_usb_gamepad *gamepad, uint32_t address, uint32_t endpoint, uint32_t direction, uint32_t mark, uint8_t *data, uint32_t size)
{
	s_usb_device *device = &gamepad->hub;
	uint32_t bit = 1u << (endpoint + (direction == k_to_console ? 16 : 0));

	if (!gamepad->is_there)
		return k_usb_silence;
	if (device->address != address)
	{
		device = &gamepad->pad;
		if (!(gamepad->port & k_enabled) || device->address != address)
			return k_usb_silence;
	}
	if (endpoint == 0)
		return control_packet(gamepad, device, direction, data, size);
	if (((device->marks & bit) != 0) != mark)
		return size > 0 && direction == k_to_device ? (int)size : k_usb_not_ready;       // it has had this packet already
	if (device == &gamepad->hub && endpoint == k_hub_reports && direction == k_to_console)
	{
		if (!(gamepad->port >> 16))
			return k_usb_not_ready;
		data[0] = 1 << 1;                                         // the first port has changed
		size = 1;
	}
	else if (device == &gamepad->pad && endpoint == k_pad_reports && direction == k_to_console)
	{
		if (!gamepad->has_news)
			return k_usb_not_ready;
		make_report(gamepad, data);
		gamepad->has_news = 0;
		gamepad->reports++;
		size = k_report_size;
	}
	else if (device == &gamepad->pad && endpoint == k_pad_orders && direction == k_to_device)
		set_motors(gamepad, data, size);
	else
		return k_usb_halt;
	device->marks ^= bit;
	return size;
}
