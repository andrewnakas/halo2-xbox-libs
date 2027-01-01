// What the sound library asks of the console besides the kernel of native/console: the sound setting, and one file. And what that kernel asks of the
// console: how its memory lies, and when the sound chip has something to do. Begin with system_start.
#include "system.h"
#include "win32_values.h"
#include <string.h>

const int64 k_start_of_time = 127444320000000000LL;    // the system time at the start: a day in 2004, in units of 100 ns since 1601

s_system g_system;

void stop_with(const char *why, dword value)
{
#ifndef k_around_the_original                     // around the original there is nowhere to print to: the emulator tells the address
	fprintf(stderr, "%s %x\n", why, (unsigned int)value);
#endif
	__builtin_trap();
}

// The memory of the console is that of the chip: pages at its beginning, and then the pool.
void system_start()
{
	const s_console_memory memory = { g_chip.memory, k_chip_pool, g_chip.memory + k_chip_pool, k_chip_memory_size - k_chip_pool };

	memset(&g_system, 0, sizeof(g_system));
	chip_reset();
	kernel_start(&memory, k_start_of_time, 0);
}

// ---- what the kernel asks of the chips of a console

// With 32 bits all memory of the program, because the chip reads it (chip.h).
s_stretch memory_with_numbers()
{
#if __SIZEOF_POINTER__ == 4
	return { 0, 0xffffffff, 0 };
#else
	return { (const byte *)&g_chip, sizeof(g_chip), PAGE_SIZE };
#endif
}
dword physical_address(const void *address) { return CHIP_PHYSICAL((dword)((const byte *)address - g_chip.memory)); }
void devices_work() { chip_go_to(kernel_time()); }
int64 devices_next_time() { return CHIP_FRAME_TIME(g_chip.frames + 1); }
dword devices_interrupt() { return chip_interrupts(); }

// ---- the settings of the console

extern "C" { ULONG HalBootSMCVideoMode; }         // the kind of video cable

extern "C" NTSTATUS NTAPI ExQueryNonVolatileSetting(ULONG, PULONG type, PVOID value, ULONG size, PULONG)
{
	*type = 4;                                    // a number
	memcpy(value, &g_system.speakers, size);
	return STATUS_SUCCESS;
}

extern "C" ULONG CDECL DbgPrint(const char *, ...) { return 0; }
