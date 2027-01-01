// Puts the memory of the title's console at its addresses, on Windows, before anything else runs: what memory_on_linux.cpp does on Linux. Begin with
// place_memory. Addresses above 2 gigabytes are only there for a program that asks for them (--large-address-aware in native/build.py), on a Windows with
// 64 bits.
#include <stdio.h>
#include "memory_places.h"
#include "chip.h"
#include "windows_functions.h"

static void stop_unless(bool good, byte *place)
{
	if (good)
		return;
	fprintf(stderr, "the memory at %p is not free\n", (void *)place);
	_exit(2);
}

static void take(byte *place, dword size) { stop_unless(VirtualAlloc(place, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) == place, place); }

static void show(HANDLE shared, byte *place)
{
	stop_unless(MapViewOfFileEx(shared, FILE_MAP_ALL_ACCESS, 0, 0, k_chip_memory_size, place) == place, place);
}

// The record of the sound chip lies at memory_at(k_memory) (`symbols` and k_chip_has_a_place in native/build.py): it begins with the memory of
// the console, which so is in both chips. What the sound chip has besides follows behind that.
__attribute__((constructor)) static void place_memory()
{
	HANDLE shared = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, k_chip_memory_size, 0);
	show(shared, memory_at(k_memory));
	show(shared, memory_at(k_memory_again));
	take(memory_at(k_memory) + k_chip_memory_size, sizeof(s_chip) - k_chip_memory_size);
	take((byte *)(size_t)k_instance_memory, k_instance_size);
}
