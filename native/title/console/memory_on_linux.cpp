// Puts the memory of the title's console at its addresses, on Linux, before anything else runs. In the emulator the test does that. Begin with place_memory.
#include <stdio.h>
#include "linux_functions.h"
#include "memory_places.h"
#include "chip.h"

static void map(byte *place, dword size, int file)
{
	int flags = ((size_t)place <= 0xffffffff ? k_place_of_a_chip : MAP_FIXED_NOREPLACE) | (file < 0 ? MAP_PRIVATE | MAP_ANONYMOUS : MAP_SHARED);
	if (mmap(place, size, PROT_READ | PROT_WRITE, flags, file, 0) == place)
		return;
	fprintf(stderr, "the memory at %p is not free\n", (void *)place);
	_exit(2);
}

// The record of the sound chip lies at memory_at(k_memory) (`symbols` and k_chip_has_a_place in native/build.py): it begins with the memory of
// the console, which so is in both chips. What the sound chip has besides follows behind that.
__attribute__((constructor)) static void place_memory()
{
	// Linux puts its own things at addresses that change from run to run, now and then where the console has its memory. With 32 bits the program tries
	// to restart without address randomization. With 64 bits it asks for a fixed address without replacing an existing mapping.
	int old = personality(0xffffffff);
	if (sizeof(void *) == 4 && !(old & ADDR_NO_RANDOMIZE) && personality(old | ADDR_NO_RANDOMIZE) != -1)
	{
		char *const arguments[] = { (char *)"title", 0 };
		execv("/proc/self/exe", arguments);
	}
	int file = memfd_create("memory of a console", 0);
	if (file < 0 || ftruncate(file, k_chip_memory_size) != 0)
		_exit(2);
	map(memory_at(k_memory), k_chip_memory_size, file);
	map(memory_at(k_memory_again), k_chip_memory_size, file);
	map(memory_at(k_memory) + k_chip_memory_size, sizeof(s_chip) - k_chip_memory_size, -1);
	map((byte *)(size_t)k_instance_memory, k_instance_size, -1);
	close(file);
}
