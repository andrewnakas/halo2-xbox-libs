// The devices of a console on a PC: the sound chip (native/dsound/include/chip.h), whose sound goes to sound_goes_out, and the end of the network cable
// (native/xnet/console/cable_driver.cpp), which leads to a second program on this PC. Begin with devices_work, which the kernel calls whenever something is
// due.
//
// A program that has all functions of this file itself has other devices. Here would go in: the chips for pictures and for USB, see docs/NATIVE_PC.md.
#include "parts.h"
#include "console.h"              // native/xnet/console
#include "chip.h"

s_console_setup g_setup;          // what the cable's driver wants to know of this console

// ---- the memory, which the chips see, too. They know a place by its distance from the beginning, the physical address

void devices_start()
{
	const s_console_memory memory = { g_chip.memory, k_chip_pool, g_chip.memory + k_chip_pool, k_chip_memory_size - k_chip_pool, pages_are_left };
	const word k_first_port = 47000;                    // of the PC. Console 1 has the next one, console 2 the one after that

	chip_reset();
	g_chip.mixes = 1;
	memory_start(&memory);
	ExQueryNonVolatileSetting(XC_FACTORY_ETHERNET_ADDR, 0, g_setup.mac, sizeof(g_setup.mac), 0);
	g_setup.role = g_console_number;
	g_processor.network_driver = cable_driver();
	if (g_console_number != 0 && !system_cable_open(k_first_port + g_console_number, k_first_port + 3 - g_console_number))
		stop_with("another program has the end of the cable of this console, number", g_console_number);
}

// The memory of the console, and behind it the registers and memories of the sound chip.
s_stretch memory_of_devices()
{
	const s_stretch chip = { (const byte *)&g_chip, sizeof(g_chip) };
	return chip;
}

// The same for the kernel's functions for pages, native/console/memory.cpp: they take no address outside of it.
s_stretch memory_with_numbers() { return memory_of_devices(); }

dword physical_address(const void *address)
{
	const dword place = (const byte *)address - g_chip.memory;
	if (place >= k_chip_memory_size)
		stop_with("a chip cannot see this memory; it has to come from XPhysicalAlloc, or from XMemAlloc with k_attribute_physical", LOWER_HALF(address));
	return CHIP_PHYSICAL(place);
}

// ---- the sound chip. Its clock lasts for seven minutes, because it counts in 32 bits. So this one goes back from time to time, by a number of frames after
// which all that counts them comes round again: g_chip.sound and the marks of the chip itself

const dword k_frames_at_once = 8;                       // of 32 samples: the chip is looked after every 5 milliseconds
const dword k_round = 3 * k_chip_sound * 1000;          // frames, two minutes: a multiple of 3 lasts a whole number of time units
static int64 g_sound_start;                             // when the chip's clock was 0
static dword g_heard;                                   // frames that sound_goes_out has got

static bool sound_is_used() { return g_chip.log_count != 0; }          // the library has written to the chip

static void sound_work()
{
	if (!sound_is_used())
	{
		g_sound_start = kernel_time();
		return;
	}
	// The chip keeps the last k_chip_sound frames, 43 milliseconds. If the PC has let the program wait for longer, the chip goes on in pieces of so many, and none
	// is lost
	const dword now = (dword)(kernel_time() - g_sound_start);
	do
	{
		chip_go_to(MIN(now, CHIP_FRAME_TIME(g_heard + k_chip_sound)));
		for (; g_heard < g_chip.frames; g_heard++)
			sound_goes_out(g_chip.sound[(g_heard + 1) % k_chip_sound][0], k_chip_frame);
	}
	while (g_chip.time < now);
	if (g_chip.frames >= 2 * k_round)
	{
		g_chip.frames -= k_round;
		g_heard -= k_round;
		g_chip.time -= CHIP_FRAME_TIME(k_round);
		g_sound_start += CHIP_FRAME_TIME(k_round);
	}
}

// ---- the cable: each packet is a datagram of the PC. The driver has sent it when it hands it over

bool cable_is_in() { return g_console_number != 0; }
void frame_goes_out(const void *data, dword size) { system_cable_send(data, size); }

static void cable_work()
{
	byte packet[1518];                                  // the longest one that Ethernet allows

	while (dword size = cable_is_in() ? system_cable_take(packet, sizeof(packet)) : 0)
		cable_driver_receives(packet, size);
}

// Tells whether the cable is connected, how fast it is, and that both ends can send at the same time. 0 = it is not connected.
extern "C" DWORD NTAPI PhyGetLinkState(BOOLEAN)
{
	return cable_is_in() ? XNET_ETHERNET_LINK_ACTIVE | XNET_ETHERNET_LINK_100MBPS | XNET_ETHERNET_LINK_FULL_DUPLEX : 0;
}

// Has the chip find out how fast the cable is. Here that is known.
extern "C" NTSTATUS NTAPI PhyInitialize(BOOLEAN, PVOID) { return STATUS_SUCCESS; }

// ---- what the kernel asks of the devices

void devices_work()
{
	sound_work();
	cable_work();
}

int64 devices_next_time()
{
	const int64 sound = sound_is_used() ? g_sound_start + CHIP_FRAME_TIME(g_chip.frames + k_frames_at_once) : k_no_time;
	const int64 cable = cable_is_in() ? kernel_time() + k_100ns_per_millisecond : k_no_time;          // nobody says when a packet comes
	return MIN(sound, cable);
}

dword devices_interrupt() { return sound_is_used() ? chip_interrupts() : 0; }
