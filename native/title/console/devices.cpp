// The memory of the title's console and its three devices. This file stands in place of native/xnet/console/devices.cpp, whose console has only the network.
// Begin with devices_start, and with devices_work, which the kernel calls whenever something is due (native/console/kernel.h).
#include "console.h"
#include "devices.h"
#include "chip.h"

enum { k_sound_frames_at_once = 8 };                   // of 32 samples: the sound chip is looked after every 5 milliseconds

// Pages for the chips at the beginning, the pool of the kernel behind them, and what the graphics chip keeps at the end.
void devices_start(const s_console_setup *setup)
{
	const s_console_memory memory = { g_chip.memory, k_chip_pool, g_chip.memory + k_chip_pool, k_chip_memory_size - k_chip_pool - k_top_for_graphics };

	chip_reset();
	g_chip.mixes = 1;                                  // so that the sound can be compared, too
	kernel_start(&memory, setup->date, setup->first_tick);
	g_processor.network_driver = cable_driver();
	graphics_start();
}

// The numbers of the memory go on up to the second address at which it can be reached, and behind it.
s_stretch memory_with_numbers() { return { memory_at(k_memory), 0x80000000, k_memory }; }
dword physical_address(const void *address) { return CHIP_PHYSICAL((dword)((const byte *)address - g_chip.memory)); }

// ---- what the kernel wants to know of the devices

void devices_work()
{
	chip_go_to((dword)kernel_time());
	graphics_work();
}

int64 devices_next_time()
{
	int64 sound = CHIP_FRAME_TIME(g_chip.frames + k_sound_frames_at_once);
	return MIN(sound, graphics_next_time());
}

dword devices_interrupt() { return chip_interrupts() | (graphics_wants_processor() ? 1u << k_graphics_line : 0); }

// ---- the cable. The driver sends each packet at once, and so has nothing to do later

static long g_cable;
bool cable_is_in() { return g_cable != 0; }
void cable_changes(long connected) { g_cable = connected; }
void frame_comes_in(const void *data, dword size) { cable_driver_receives(data, size); }

extern "C" DWORD NTAPI PhyGetLinkState(BOOLEAN)
{
	return g_cable ? XNET_ETHERNET_LINK_ACTIVE | XNET_ETHERNET_LINK_100MBPS | XNET_ETHERNET_LINK_FULL_DUPLEX : 0;
}

extern "C" NTSTATUS NTAPI PhyInitialize(BOOLEAN, PVOID) { return STATUS_SUCCESS; }           // only the driver of the network chip asks for it

// ---- for the test

static dword g_told[0x8000];                           // the entry that is being made

static void tell_graphics()
{
	dword size = graphics_log_take(g_told, sizeof(g_told));

	if (size > sizeof(g_told))
		stop_with("the graphics chip was told more than its log can hold", size);
	if (size != 0)
		tell('G', g_told, size);
}

// A check sum (the public FNV-1a, but over dwords) of the sound that was made since the last time.
static dword sum_of_new_sound()
{
	const dword k_start = 2166136261u, k_factor = 16777619u;
	static dword g_summed_frames;                      // the sound up to this frame was in an earlier sum
	dword sum = k_start;

	for (; g_summed_frames < g_chip.frames; g_summed_frames++)
	{
		const dword *sound = (const dword *)g_chip.sound[(g_summed_frames + 1) % k_chip_sound];         // left and right in one dword
		for (dword i = 0; i < k_chip_frame; i++)
			sum = (sum ^ sound[i]) * k_factor;
	}
	return sum;
}

// How far the sound chip is, the sum over its sound, how many registers were written, and for each of them where, how many bytes, and what.
static void tell_sound()
{
	dword count = MIN(g_chip.log_count, k_chip_log_size), words = 0;

	g_told[words++] = g_chip.frames;
	g_told[words++] = sum_of_new_sound();
	g_told[words++] = g_chip.log_count;
	for (dword i = 0; i < count && words + 2 <= sizeof(g_told) / sizeof(g_told[0]); i++)
	{
		g_told[words++] = g_chip.log[i][0] << 3 | g_chip.log[i][1];     // the size is 1, 2 or 4, and the address gets by without its top bits
		g_told[words++] = g_chip.log[i][2];
	}
	g_chip.log_count = 0;
	tell('S', g_told, words * sizeof(dword));
}

void devices_tell()
{
	tell_graphics();
	tell_sound();
}
