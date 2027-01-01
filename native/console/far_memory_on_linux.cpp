// Memory that lies far from the program and from all other memory, for a console with 64 bits: kernel.h says what for.
#include "kernel.h"

#if __SIZEOF_POINTER__ == 8
#include "linux_functions.h"

// The place does not begin at a multiple of 4 gigabytes, because there the lower half of an address would be as good as its distance from the start.
byte *far_memory(dword number, dword size)
{
	void *place = (void *)(((size_t)number << 44) + 0x12340000);

	if (mmap(place, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != place)
		__builtin_trap();
	return (byte *)place;
}
#endif
