// The graphics chip in the title's console: this puts its registers at their addresses, has the display go back to the top 59.94 times a second, and
// connects the chip with the kernel. A port that draws replaces it, with native/d3d8/chip/graphics_chip.c. Begin with graphics_start.
#include "d3d8_lib.h"
#include "devices.h"
#include "graphics_chip.h"
#include "registers.h"

const dword k_registers = 0xfd000000, k_registers_size = 0x700000;            // up to the instance memory,
const dword k_queue_registers = 0xfd800000, k_queue_registers_size = 0x10000;                // and those for the push buffer behind it

static s_gpu g_gpu;
static dword g_retraces;
static int64 g_chip_time;         // how far the clock of the chip was set on

// When retrace n is due, in units of 100 ns: 60,000 of them take 1001 seconds.
static int64 time_of_retrace(dword n) { return (int64)n * 500500 / 3; }

static void set_chip_clock()
{
	gpu_go_on(&g_gpu, (dword)(kernel_time() - g_chip_time) * 100);
	g_chip_time = kernel_time();
}

// The library waits for the chip by looking at a register or at memory again and again, and the chip waits for the display. On a real console the time
// goes by. Here none passes while a library works, so whoever looks so often at the same moment waits: the clock goes just past the next retrace.
// Chips, interrupts and timers run while other threads wait.
void graphics_wait_for_display()
{
	const dword k_looks_of_a_loop = 32;
	static int64 g_moment;
	static dword g_looks;

	if (g_moment != kernel_time())
		g_looks = 0;
	g_moment = kernel_time();
	if (++g_looks > k_looks_of_a_loop)
		KeStallExecutionProcessor((dword)(graphics_next_time() - kernel_time()) / 10 + 1);
}

void graphics_start()
{
	g_gpu.memory = memory_at(k_memory_again);
	g_gpu.instance = (byte *)(size_t)k_instance_memory;
	g_gpu.tell = graphics_log_tell;
	g_gpu.interrupt = run_interrupts;                  // at once: the library may be waiting in a loop
	g_gpu.wait = graphics_wait_for_display;
	gpu_start(&g_gpu);
	if (!map_registers(k_registers, k_registers_size) || !map_registers(k_queue_registers, k_queue_registers_size))
		stop_with("the registers of the graphics chip cannot be put at their address", 0);
}

// A thread that waits for a fence reads the fence's number in memory until the chip has written it (d3d_wait_for_fence in src/d3d8/push_buffer.cpp). That
// is watched as well, so that the chip goes on while somebody looks there. The number is where the library's device says, once there is one.
static void watch_fences()
{
	static size_t g_watched;
	size_t place = (size_t)g_device.gpu_time;

	if (place == g_watched)
		return;
	if (g_watched != 0)
		watch_memory(g_watched, sizeof(dword), false);
	if (place != 0)
		watch_memory(place, sizeof(dword), true);
	g_watched = place;
}

int64 graphics_next_time() { return time_of_retrace(g_retraces + 1); }

void graphics_work()
{
	while (graphics_next_time() <= kernel_time())
	{
		g_retraces++;
		watch_fences();
		set_chip_clock();
		gpu_retrace(&g_gpu);
		devices_tell();
	}
}

bool graphics_wants_processor() { return gpu_interrupts(&g_gpu) != 0; }
bool graphics_shows_second_half() { return (g_retraces & 1) != 0; }

// ---- each access of the library: native/console/registers.h

dword register_read(dword address, dword size)
{
	set_chip_clock();
	return gpu_read(&g_gpu, address - k_registers, size);
}

void register_written(dword address, dword size, dword value) { gpu_write(&g_gpu, address - k_registers, size, value); }
void memory_looked_at(size_t) { gpu_pass_time(&g_gpu); }
