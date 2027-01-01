// A made-up USB controller in C with room for a gamepad at each of its four ports, for a program that has the gamepads of a PC and wants to keep the USB library
// (native/gamepads). The driver of the library talks to it through its registers and through lists in memory, as the public standard OHCI (Open Host
// Controller Interface) says. What a player plugs in is two devices for it: a small hub, and behind that the gamepad itself.
//
// Begin with usb_chip_frame, which does what the chip does in a millisecond. Whoever has the chip tells it with usb_gamepad_plug that a gamepad was put in
// or taken out, and with usb_gamepad_press what the player does; how fast the motors shall run is in s_usb_gamepad.
//
// native/xpp/tests/usb_chip.py is the same chip in Python. It also has memory units and headsets, and writes down what goes over the bus: the library is
// compared with the original on that one. This one has no devices for sound and stops at a ready endpoint for sound.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define k_usb_registers_at 0xfed00000          // where the driver looks for the registers
#define k_usb_register_space 0x1000            // bytes from there on that belong to them
#define k_usb_ports 4
#define k_usb_gamepad_data 18                  // bytes: two with a bit for each digital button, eight analog buttons, the two sticks with x and y

// What a device has for the control endpoint, through which it gets its orders: an order of eight bytes, its data, and an empty packet the other way.
typedef struct s_usb_device
{
	uint32_t address, new_address;             // the new one counts from the end of the order on
	uint8_t order[8];
	uint8_t answer[64], received[16];
	uint32_t answer_size, answer_sent, received_size;
	uint32_t halted;                           // it does not understand the order
	// USB marks the packets of an endpoint DATA0 and DATA1 in turn, so that one that comes twice is noticed. Which has to come next: a bit for each endpoint,
	// those to the console 16 higher
	uint32_t marks;
} s_usb_device;

typedef struct s_usb_gamepad
{
	// These are for whoever has the chip.
	uint8_t data[k_usb_gamepad_data];          // what the player does; usb_gamepad_press sets it
	uint16_t motors[2];                        // left and right, from 0 to 65535, as the program has set them last
	uint32_t reports, orders;                  // reports that the console has fetched, and settings of the motors that have come

	// The rest is the gamepad's own.
	uint32_t is_there, has_news;               // it is plugged in; the console has not fetched the newest report yet
	uint32_t port, port_reset;                 // how the port of its hub is, behind which the gamepad itself sits, and milliseconds that a reset takes
	s_usb_device hub, pad;
} s_usb_gamepad;

typedef struct s_usb_chip
{
	// Whoever makes a chip fills this in, and calls usb_chip_start.
	uint8_t *(*memory)(uint32_t address);      // where the processor finds what the chip knows by a physical address

	// These are for whoever wants to know.
	const char *trouble;                       // the driver has done something that the chip cannot make sense of: what, else 0. From then on it stands still
	uint32_t frames;                           // milliseconds since the start
	s_usb_gamepad gamepads[k_usb_ports];

	// The rest is the chip's own.
	uint32_t registers[25];
	uint32_t resets[k_usb_ports];              // milliseconds that the reset of a port still takes
	uint32_t wait_for_done;                    // frames until the finished descriptors are handed over
} s_usb_chip;

void usb_chip_start(s_usb_chip *chip);         // as it is after the power was switched on, with nothing plugged in

// The driver reads or writes a register, four bytes at a place that counts from k_usb_registers_at.
uint32_t usb_chip_read(s_usb_chip *chip, uint32_t place);
void usb_chip_write(s_usb_chip *chip, uint32_t place, uint32_t value);

void usb_chip_frame(s_usb_chip *chip);         // a millisecond goes by
uint32_t usb_chip_interrupts(const s_usb_chip *chip);         // whether it wants to be heard by the processor

// `port`: 0 to 3. The library calls the ports of the console by other numbers: USB_PORT_OF_SLOT
#define USB_PORT_OF_SLOT(slot) ((slot) ^ 2)
void usb_gamepad_plug(s_usb_chip *chip, uint32_t port, uint32_t is_there);
void usb_gamepad_press(s_usb_chip *chip, uint32_t port, const uint8_t data[k_usb_gamepad_data]);

// ---- usb_gamepads.c, for usb_chip.c: what a device says to a packet, if not how many bytes it has sent

enum { k_usb_not_ready = -1, k_usb_halt = -2, k_usb_silence = -3 };           // ask again later (NAK); not understood (STALL); nobody is there

void usb_gamepad_reset(s_usb_gamepad *gamepad);               // the reset of the port at the console is over: everything begins anew
void usb_gamepad_pass_time(s_usb_gamepad *gamepad);           // a millisecond goes by
int usb_gamepad_packet(s_usb_gamepad *gamepad, uint32_t address, uint32_t endpoint, uint32_t direction, uint32_t mark, uint8_t *data, uint32_t size);

#ifdef __cplusplus
}
#endif
