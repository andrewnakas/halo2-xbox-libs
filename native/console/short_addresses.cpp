// The numbers with 32 bits that stand for addresses where these have 64: native/include/short_addresses.h. Only the memory of the console and its chips have
// such numbers. The number is the distance from the first byte there, and that of this byte more. It is not 0, because 0 stands for no address.
#include "kernel.h"

#if __SIZEOF_POINTER__ == 8
unsigned int short_address(const volatile void *pointer)
{
	const s_stretch memory = memory_with_numbers();
	size_t distance = (const volatile byte *)pointer - memory.start;

	if (pointer == 0)
		return 0;
	if (distance >= memory.size)
		stop_with("an address outside of the memory of the console was to get a number of 32 bits", 0);
	return (unsigned int)distance + memory.first_number;
}

void *from_short_address(unsigned int number)
{
	const s_stretch memory = memory_with_numbers();

	return number != 0 ? (void *)(memory.start + (number - memory.first_number)) : 0;
}
#endif
