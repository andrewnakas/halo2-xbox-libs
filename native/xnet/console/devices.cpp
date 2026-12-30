// The memory of the network console, its cable, and the chip or the driver at the end of it: what the kernel (native/console/kernel.h) and the network library
// want to know of the devices of a console. Begin with devices_start.
#include "console.h"
#include "registers.h"

// The memory: a pool, and pages for the lists of the chip. Both begin at a page, because the driver of the chip takes two blocks for a packet that crosses
// into another page: so the same packets do in every build.
enum { k_pool_size = 0x100000, k_pages_size = 0x10000 };
static byte g_pool[k_pool_size] __attribute__((aligned(PAGE_SIZE))), g_pages[k_pages_size] __attribute__((aligned(PAGE_SIZE)));

dword physical_address(const void *address) { return (dword)address; }     // the chip has the same addresses as the library

void devices_start(const s_console_setup *setup)
{
	const s_console_memory memory = { g_pages, sizeof(g_pages), g_pool, sizeof(g_pool) };
	kernel_start(&memory, setup->date, setup->first_tick);
	if (!setup->chip)
		g_processor.network_driver = cable_driver();
	else if (!network_chip_start())
		stop_with("the registers of the chip cannot be put at their address", 0);
}

// ---- the chip. Without one the driver of cable_driver.cpp sends at once and has nothing to do later

void devices_work() { network_chip_work(); }
int64 devices_next_time() { return network_chip_next_time(); }
dword devices_interrupt() { return network_chip_interrupt(); }

dword register_read(dword address, dword) { return network_chip_read(address); }
void register_written(dword address, dword, dword value) { network_chip_written(address, value); }
void memory_looked_at(dword) {}                   // this chip does not care

// ---- the cable

static long g_cable;
bool cable_is_in() { return g_cable != 0; }

void cable_changes(long connected)
{
	g_cable = connected;
	if (g_setup.chip)
		network_chip_cable_changes();             // a driver of ours needs no notice
}

void frame_comes_in(const void *data, dword size)
{
	if (g_setup.chip)
		network_chip_receives(data, size);
	else
		cable_driver_receives(data, size);
}

extern "C" DWORD NTAPI PhyGetLinkState(BOOLEAN)
{
	return g_cable ? XNET_ETHERNET_LINK_ACTIVE | XNET_ETHERNET_LINK_100MBPS | XNET_ETHERNET_LINK_FULL_DUPLEX : 0;
}
