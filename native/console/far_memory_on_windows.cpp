// Memory that lies far from the program and from all other memory, for a console with 64 bits: kernel.h says what for.
#include "kernel.h"

#if __SIZEOF_POINTER__ == 8
// Declared here, because the types of the console, which come with kernel.h, have the names of those of windows.h
extern "C" __attribute__((dllimport)) void *VirtualAlloc(void *place, size_t size, unsigned long how, unsigned long access);

// The place does not begin at a multiple of 4 gigabytes, because there the lower half of an address would be as good as its distance from the start.
byte *far_memory(dword number, dword size)
{
	const dword k_reserve_and_commit = 0x3000, k_read_and_write = 4;       // MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE
	void *place = (void *)(((size_t)number << 44) + 0x12340000);

	if (VirtualAlloc(place, size, k_reserve_and_commit, k_read_and_write) != place)
		__builtin_trap();
	return (byte *)place;
}
#endif
