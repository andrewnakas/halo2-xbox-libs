// The made-up USB controller: usb_chip.h says how it is used. Begin with usb_chip_frame.
//
// A list is a chain of endpoints: one for each way to a device that is open. Each endpoint has a chain of descriptors, and each descriptor asks for one packet.
// What the chip is done with it takes out of the chain of the endpoint and puts in front of the list of finished descriptors, which the driver gets with an
// interrupt.
#include <string.h>
#include "usb_chip.h"

enum
{
	// the registers, in the order of the standard
	CONTROL = 0x04, COMMAND = 0x08, STATUS = 0x0c, ENABLE = 0x10, DISABLE = 0x14, SHARED = 0x18, PERIOD_CURRENT = 0x1c, CONTROL_HEAD = 0x20, BULK_HEAD = 0x28,
	DONE_HEAD = 0x30, FRAME_INTERVAL = 0x34, FRAME_REMAINING = 0x38, FRAME_NUMBER = 0x3c, ROOT_A = 0x48, ROOT_STATUS = 0x50, ROOT_PORT = 0x54,
	k_registers_end = ROOT_PORT + 4 * k_usb_ports,
	// bits of CONTROL: which lists are served, and the state of the chip
	k_periodic_list = 4, k_control_list = 0x10, k_bulk_list = 0x20, k_state = 0xc0, k_operational = 0x80, k_firmware_has_it = 0x100,
	// of COMMAND
	k_reset = 1, k_control_filled = 2, k_bulk_filled = 4, k_take_over = 8,
	// of STATUS and ENABLE
	k_done = 2, k_frame_begins = 4, k_number_turns = 0x20, k_ports_changed = 0x40, k_interrupts = 0x7f,
	// of a port; the same bits 16 higher: what has changed
	k_connected = 1, k_enabled = 2, k_resetting = 0x10, k_disable_port = 1,
	k_first_interval = 0x2edf,                 // 12,000 bit times less one, a millisecond
	k_reset_time = 10,                         // milliseconds that the reset of a port takes
	// places in the memory that the chip shares with the driver: behind the lists of 32 frames
	k_shared_lists = 32, k_shared_number = 0x80, k_shared_done = 0x84,
	// of an endpoint and of the head of its chain
	k_is_sound = 0x8000, k_left_out = 0x4000, k_halted = 1, k_next_mark = 2, k_place_bits = 0xf,
	// of a descriptor: a packet that is too short is no error; the mark is in the next bit and not in the endpoint
	k_may_be_short = 0x40000, k_has_mark = 0x2000000,
	k_no_hurry = 7,                            // frames until finished descriptors are handed over: this number stands for never
	k_good = 0, k_stall = 4, k_no_answer = 5, k_too_much = 8, k_too_little = 9,               // how a descriptor has ended
	k_most_endpoints = 200,                    // in a list: so many are never there
	k_most_rounds = 64,                        // of the lists besides the periodic one in a frame
};
#define k_all_interrupts 0x80000000u

#define REGISTER(place) chip->registers[(place) / 4]

// The records in memory, as the driver has written them: 32 bits each, the lowest byte first.
typedef struct s_endpoint_words { uint32_t control, tail, head, next; } s_endpoint_words;
typedef struct s_descriptor_words { uint32_t control, buffer, next, end; } s_descriptor_words;

static void give_up(s_usb_chip *chip, const char *why)
{
	if (chip->trouble == 0)
		chip->trouble = why;
}

void usb_chip_start(s_usb_chip *chip)
{
	uint8_t *(*memory)(uint32_t) = chip->memory;

	memset(chip, 0, sizeof(*chip));
	chip->memory = memory;
	chip->wait_for_done = k_no_hurry;
	chip->registers[0] = 0x10;                 // the version of the standard, 1.0
	REGISTER(FRAME_INTERVAL) = k_first_interval;
	REGISTER(ROOT_A) = 0x1000200 | k_usb_ports;
}

// ---- the registers

uint32_t usb_chip_read(s_usb_chip *chip, uint32_t place)
{
	if (place & 3 || place >= k_registers_end)
	{
		give_up(chip, "the driver reads a register that is not there");
		return 0;
	}
	return REGISTER(place == DISABLE ? ENABLE : place);
}

// The driver writes to the register of a port: takes back what has changed, switches the port off or resets it.
static void order_port(s_usb_chip *chip, uint32_t port, uint32_t value)
{
	uint32_t *now = &REGISTER(ROOT_PORT + 4 * port);

	*now &= ~(value & 0xffff0000);
	if (value & k_disable_port)
		*now &= ~k_enabled;
	if (value & k_resetting && *now & k_connected)
	{
		*now |= k_resetting;
		chip->resets[port] = k_reset_time;
	}
}

void usb_chip_write(s_usb_chip *chip, uint32_t place, uint32_t value)
{
	if (place & 3 || place >= k_registers_end)
	{
		give_up(chip, "the driver writes to a register that is not there");
		return;
	}
	switch (place)
	{
	case COMMAND:
		REGISTER(COMMAND) |= value & (k_control_filled | k_bulk_filled);
		if (value & k_reset)
		{
			REGISTER(CONTROL) = REGISTER(STATUS) = REGISTER(ENABLE) = REGISTER(COMMAND) = 0;
			REGISTER(FRAME_INTERVAL) = k_first_interval;
		}
		if (value & k_take_over)
			REGISTER(CONTROL) &= ~k_firmware_has_it;
		break;
	case STATUS: REGISTER(STATUS) &= ~value; break;                               // a 1 takes the interrupt away
	case ENABLE: REGISTER(ENABLE) |= value; break;
	case DISABLE: REGISTER(ENABLE) &= ~value; break;
	case ROOT_STATUS: REGISTER(ROOT_STATUS) &= ~(value & 0xffff0000); break;
	case 0: case FRAME_REMAINING: case FRAME_NUMBER: case PERIOD_CURRENT: break;  // these are only read
	default:
		if (place >= ROOT_PORT)
			// with an order to a port the driver leaves to chance what is in the high half
			order_port(chip, (place - ROOT_PORT) / 4, value & 0xffff ? value & 0xffff : value);
		else
			REGISTER(place) = value;
	}
}

uint32_t usb_chip_interrupts(const s_usb_chip *chip)
{
	return REGISTER(ENABLE) & k_all_interrupts && REGISTER(ENABLE) & REGISTER(STATUS) & k_interrupts;
}

// ---- the ports

// A port has these bits from now on. changed: which of them the driver is told of.
static void port_changes(s_usb_chip *chip, uint32_t port, uint32_t bits, uint32_t changed)
{
	REGISTER(ROOT_PORT + 4 * port) = (REGISTER(ROOT_PORT + 4 * port) & 0xffff0000) | bits | changed << 16;
	REGISTER(STATUS) |= k_ports_changed;
}

void usb_gamepad_plug(s_usb_chip *chip, uint32_t port, uint32_t is_there)
{
	s_usb_gamepad *gamepad = &chip->gamepads[port];

	if (gamepad->is_there == (is_there != 0))
		return;
	memset(gamepad, 0, sizeof(*gamepad));
	gamepad->is_there = is_there != 0;
	chip->resets[port] = 0;
	port_changes(chip, port, is_there ? k_connected : 0, k_connected);
}

void usb_gamepad_press(s_usb_chip *chip, uint32_t port, const uint8_t data[k_usb_gamepad_data])
{
	s_usb_gamepad *gamepad = &chip->gamepads[port];

	if (memcmp(gamepad->data, data, k_usb_gamepad_data) == 0)
		return;                                // a gamepad only reports what is new
	memcpy(gamepad->data, data, k_usb_gamepad_data);
	gamepad->has_news = 1;
}

// The resets of ports come to their end, and the gamepads notice the time.
static void pass_time_at_ports(s_usb_chip *chip)
{
	uint32_t port;

	for (port = 0; port < k_usb_ports; port++)
	{
		if (chip->resets[port] != 0 && --chip->resets[port] == 0)
		{
			usb_gamepad_reset(&chip->gamepads[port]);
			port_changes(chip, port, k_connected | k_enabled, k_resetting);
		}
		usb_gamepad_pass_time(&chip->gamepads[port]);
	}
}

// ---- packets

static s_descriptor_words *descriptor_at(s_usb_chip *chip, uint32_t address) { return (s_descriptor_words *)chip->memory(address & ~k_place_bits); }

// Copies the first bytes of a packet from or to its buffer, which lies in at most two pages: the first one is that of the first byte, the second one that of
// the last byte.
static void copy_buffer(s_usb_chip *chip, const s_descriptor_words *descriptor, uint8_t *packet, uint32_t size, int to_memory)
{
	uint32_t i, place = descriptor->buffer;

	for (i = 0; i < size; i++, place++)
	{
		uint8_t *at;

		if (i != 0 && (place & 0xfff) == 0)
			place = descriptor->end & ~0xfffu;
		at = chip->memory(place);
		if (to_memory)
			*at = packet[i];
		else
			packet[i] = *at;
	}
}

static uint32_t buffer_size(const s_descriptor_words *descriptor)
{
	if (descriptor->buffer == 0)
		return 0;
	if ((descriptor->buffer ^ descriptor->end) & ~0xfffu)
		return 0x1000 - (descriptor->buffer & 0xfff) + (descriptor->end & 0xfff) + 1;
	return descriptor->end - descriptor->buffer + 1;
}

// The chip is done with the first descriptor of an endpoint. After an error the endpoint is halted. mark: the next one, DATA0 or DATA1.
static void finish(s_usb_chip *chip, s_endpoint_words *endpoint, uint32_t condition, uint32_t mark)
{
	const uint32_t address = endpoint->head & ~k_place_bits;
	s_descriptor_words *descriptor = descriptor_at(chip, address);
	const uint32_t delay = condition == k_good ? descriptor->control >> 21 & 7 : 0;           // how many frames the driver can wait for it

	endpoint->head = (descriptor->next & ~k_place_bits) | (condition != k_good ? k_halted : 0) | (mark ? k_next_mark : 0);
	descriptor->control = (descriptor->control & 0x0fffffff) | condition << 28;
	descriptor->next = REGISTER(DONE_HEAD);
	REGISTER(DONE_HEAD) = address;
	if (delay < chip->wait_for_done)
		chip->wait_for_done = delay;
}

// Sends a packet to whichever device has the address, or fetches one from it. Returns what usb_gamepad_packet does.
static int ask_devices(s_usb_chip *chip, uint32_t address, uint32_t endpoint, uint32_t direction, uint32_t mark, uint8_t *data, uint32_t size)
{
	uint32_t port;

	for (port = 0; port < k_usb_ports; port++)
		if (REGISTER(ROOT_PORT + 4 * port) & k_enabled)
		{
			int moved = usb_gamepad_packet(&chip->gamepads[port], address, endpoint, direction, mark, data, size);
			if (moved != k_usb_silence)
				return moved;
		}
	return k_usb_silence;
}

static int is_ready(const s_endpoint_words *endpoint)
{
	return !(endpoint->control & k_left_out) && !(endpoint->head & k_halted) && (endpoint->head & ~k_place_bits) != (endpoint->tail & ~k_place_bits);
}

// Moves the packet of the first descriptor of an endpoint. Returns whether anything was done: not if the device was not ready.
static int move_packet(s_usb_chip *chip, s_endpoint_words *endpoint)
{
	s_descriptor_words *descriptor = descriptor_at(chip, endpoint->head);
	const uint32_t of_endpoint = endpoint->control >> 11 & 3, control = descriptor->control, size = buffer_size(descriptor);
	const uint32_t direction = of_endpoint == 1 || of_endpoint == 2 ? of_endpoint : control >> 19 & 3;           // else each descriptor says it
	const uint32_t mark = control & k_has_mark ? control >> 24 & 1 : (endpoint->head & k_next_mark) != 0;
	uint32_t condition = k_good;
	uint8_t packet[0x800];
	int moved;

	if (size > (endpoint->control >> 16 & 0x7ff))
	{
		give_up(chip, "a descriptor asks for more than a packet has");
		return 0;
	}
	if (direction != 2)
		copy_buffer(chip, descriptor, packet, size, 0);
	moved = ask_devices(chip, endpoint->control & 0x7f, endpoint->control >> 7 & 0xf, direction, mark, packet, direction == 2 ? sizeof(packet) : size);
	if (moved == k_usb_not_ready)
		return 0;
	if (moved < 0)
	{
		finish(chip, endpoint, moved == k_usb_halt ? k_stall : k_no_answer, mark);
		return 1;
	}
	if (direction == 2)
	{
		copy_buffer(chip, descriptor, packet, (uint32_t)moved < size ? (uint32_t)moved : size, 1);
		if ((uint32_t)moved > size)
			condition = k_too_much;
		else if ((uint32_t)moved < size && !(control & k_may_be_short))
			condition = k_too_little;
	}
	// where the rest would go, 0 = all is there
	if ((uint32_t)moved >= size)
		descriptor->buffer = 0;
	else if ((descriptor->buffer & 0xfff) + moved > 0xfff)
		descriptor->buffer = (descriptor->end & ~0xfffu) + ((descriptor->buffer + moved) & 0xfff);
	else
		descriptor->buffer += moved;
	finish(chip, endpoint, condition, !mark);
	return 1;
}

// One packet of each endpoint of a list that has one. Returns whether anything was done. *waits: whether an endpoint has something left to do.
static int serve_list(s_usb_chip *chip, uint32_t address, int *waits)
{
	uint32_t count = 0;
	int done = 0;

	*waits = 0;
	while (address != 0 && chip->trouble == 0)
	{
		s_endpoint_words *endpoint = (s_endpoint_words *)chip->memory(address & ~k_place_bits);

		if (++count > k_most_endpoints)
			give_up(chip, "a list of endpoints has no end");
		else if (is_ready(endpoint) && endpoint->control & k_is_sound)
			give_up(chip, "this chip has no devices for sound");
		else if (is_ready(endpoint))
			done |= move_packet(chip, endpoint);
		*waits |= is_ready(endpoint);
		address = endpoint->next;
	}
	return done;
}

// ---- a frame

// The control endpoints and the bulk endpoints get what is left of the frame.
static void serve_others(s_usb_chip *chip)
{
	static const struct { uint32_t list, filled, head; } k_lists[2] = { { k_control_list, k_control_filled, CONTROL_HEAD }, { k_bulk_list, k_bulk_filled, BULK_HEAD } };
	uint32_t round, i;
	int done = 1, waits;

	for (round = 0; done && round < k_most_rounds; round++)
		for (i = done = 0; i < 2; i++)
			if (REGISTER(CONTROL) & k_lists[i].list && REGISTER(COMMAND) & k_lists[i].filled)
			{
				done |= serve_list(chip, REGISTER(k_lists[i].head), &waits);
				if (!waits)
					REGISTER(COMMAND) &= ~k_lists[i].filled;
			}
}

// Gives the driver the list of finished descriptors, if it is time for that and the driver is done with the last one.
static void hand_over_done(s_usb_chip *chip, uint8_t *shared)
{
	if (REGISTER(DONE_HEAD) != 0 && chip->wait_for_done == 0 && !(REGISTER(STATUS) & k_done))
	{
		// the lowest bit tells that something else has happened, too
		*(uint32_t *)(shared + k_shared_done) = REGISTER(DONE_HEAD) | ((REGISTER(STATUS) & REGISTER(ENABLE) & k_interrupts & ~k_done) != 0);
		REGISTER(DONE_HEAD) = 0;
		chip->wait_for_done = k_no_hurry;
		REGISTER(STATUS) |= k_done;
	}
	else if (chip->wait_for_done != 0 && chip->wait_for_done != k_no_hurry)
		chip->wait_for_done--;
}

void usb_chip_frame(s_usb_chip *chip)
{
	uint8_t *shared;
	uint32_t number;
	int waits;

	if (chip->trouble != 0)
		return;
	chip->frames++;
	pass_time_at_ports(chip);
	if ((REGISTER(CONTROL) & k_state) != k_operational)
		return;
	shared = chip->memory(REGISTER(SHARED));
	number = (REGISTER(FRAME_NUMBER) + 1) & 0xffff;
	if ((number ^ REGISTER(FRAME_NUMBER)) & 0x8000)
		REGISTER(STATUS) |= k_number_turns;
	REGISTER(FRAME_NUMBER) = number;
	*(uint16_t *)(shared + k_shared_number) = (uint16_t)number;
	REGISTER(STATUS) |= k_frame_begins;
	hand_over_done(chip, shared);
	// first the endpoints that have a fixed share of this frame: the reports of the gamepads
	if (REGISTER(CONTROL) & k_periodic_list)
		serve_list(chip, ((const uint32_t *)shared)[number % k_shared_lists], &waits);
	serve_others(chip);
}
