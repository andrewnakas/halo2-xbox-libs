// The numbers with 32 bits that stand for addresses where these have 64: native/include/short_addresses.h. Two pieces of memory have such numbers, one behind
// the other: what the devices know, and the ranges that a program takes for its heap. The first page has none, because 0 stands for no address.
#include "parts.h"

#if __SIZEOF_POINTER__ == 8
unsigned int short_address(const volatile void *pointer)
{
	const s_stretch pieces[] = { memory_of_devices(), memory_of_ranges() };
	dword number = PAGE_SIZE;

	if (pointer == 0)
		return 0;
	for (const s_stretch &piece : pieces)
	{
		const size_t distance = (const volatile byte *)pointer - piece.start;
		if (distance < piece.size)
			return number + (dword)distance;
		number += (dword)piece.size;
	}
	stop_with("an address outside of the memory of the console was to get a number of 32 bits", 0);
	return 0;
}

void *from_short_address(unsigned int number)
{
	const s_stretch devices = memory_of_devices();

	if (number == 0)
		return 0;
	const dword place = number - PAGE_SIZE;
	return (void *)(place < devices.size ? devices.start + place : memory_of_ranges().start + (place - devices.size));
}
#endif
