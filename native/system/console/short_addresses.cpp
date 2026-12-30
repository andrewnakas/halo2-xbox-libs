// The numbers with 32 bits that stand for addresses where these have 64: native/include/short_addresses.h. The memory of the console has the numbers that the
// test knows, see console.h. Besides it only the functions that stand for those of the game have some.
#include "console.h"
#include "short_addresses.h"

#if __SIZEOF_POINTER__ == 8
unsigned int short_address(const volatile void *pointer)
{
	size_t distance = (const volatile byte *)pointer - memory_at(0);
	dword callback;

	if (pointer == 0)
		return 0;
	if (distance <= 0xffffffff)
		return (dword)distance;
	if (find_callback(pointer, &callback))
		return k_callback_address + 16 * callback;
	stop_with("an address outside of the memory of the console was to get a number of 32 bits:", (size_t)pointer);
	return 0;
}

void *from_short_address(unsigned int number)
{
	if (number - k_callback_address < 16 * k_callback_count)
		return callback_at((number - k_callback_address) / 16);
	return number != 0 ? memory_at(number) : 0;
}
#endif
