// The devices of a console on a PC: its memory, and the end of the network cable (native/xnet/console/cable_driver.cpp), which leads to a second program on
// this PC. Begin with devices_work, which the kernel calls whenever something is due.
//
// A program that has all functions of this file itself has other devices. Here would go in: the chips for sound, for pictures and for USB, see
// docs/NATIVE_PC.md.
#include "parts.h"
#include "console.h"              // native/xnet/console

s_console_setup g_setup;          // what the cable's driver wants to know of this console

// ---- the memory, which the chips see, too. They know a place by its distance from the beginning, the physical address

const dword k_memory_size = 64 * 0x100000, k_pool_size = 16 * 0x100000;       // of a console, and what of that the kernel's pool has
static byte g_memory[k_memory_size] __attribute__((aligned(PAGE_SIZE)));

void devices_start()
{
	const s_console_memory memory = { g_memory, k_memory_size - k_pool_size, g_memory + k_memory_size - k_pool_size, k_pool_size,
		pages_are_left };
	const word k_first_port = 47000;                    // of the PC. Console 1 has the next one, console 2 the one after that

	memory_start(&memory);
	ExQueryNonVolatileSetting(XC_FACTORY_ETHERNET_ADDR, 0, g_setup.mac, sizeof(g_setup.mac), 0);
	g_setup.role = g_console_number;
	g_processor.network_driver = cable_driver();
	if (g_console_number != 0 && !system_cable_open(k_first_port + g_console_number, k_first_port + 3 - g_console_number))
		stop_with("another program has the end of the cable of this console, number", g_console_number);
}

s_stretch memory_with_numbers()
{
	const s_stretch memory = { g_memory, k_memory_size };
	return memory;
}

dword physical_address(const void *address)
{
	const size_t place = (const byte *)address - g_memory;
	if (place >= k_memory_size)
		stop_with("a chip shall use memory that it cannot see: XPhysicalAlloc gives such memory, not", LOWER_HALF(address));
	return (dword)place;
}

// ---- the cable: each packet is a datagram of the PC. The driver has sent it when it hands it over

bool cable_is_in() { return g_console_number != 0; }
void frame_goes_out(const void *data, dword size) { system_cable_send(data, size); }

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
	byte packet[1518];                                  // the longest one that Ethernet allows

	while (dword size = cable_is_in() ? system_cable_take(packet, sizeof(packet)) : 0)
		cable_driver_receives(packet, size);
}

int64 devices_next_time() { return cable_is_in() ? kernel_time() + k_100ns_per_millisecond : k_no_time; }          // nobody says when a packet comes
dword devices_interrupt() { return 0; }                 // none has a line of its own
