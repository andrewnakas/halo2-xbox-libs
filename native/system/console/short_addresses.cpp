// The numbers with 32 bits that stand for addresses where these have 64: native/include/short_addresses.h. The memory of the console has the numbers that the
// test knows, see console.h. Besides it only a few things of the program have one, and the console of a library says which: with c_known_numbers.
#include "console.h"
#include "short_addresses.h"

#if __SIZEOF_POINTER__ == 8
static const c_known_numbers *g_known_numbers;

c_known_numbers::c_known_numbers(const void *start, dword size, dword number) : start((const byte *)start), size(size), number(number), next(g_known_numbers)
{
	g_known_numbers = this;
}

unsigned int short_address(const volatile void *pointer)
{
	size_t distance = (const volatile byte *)pointer - memory_at(0);
	dword callback;

	if (pointer == 0)
		return 0;
	if (distance <= 0xffffffff)
		return (dword)distance;
	for (const c_known_numbers *known = g_known_numbers; known != 0; known = known->next)
		if ((size_t)((const volatile byte *)pointer - known->start) < known->size)
			return known->number + (dword)((const volatile byte *)pointer - known->start);
	if (find_callback(pointer, &callback))
		return k_callback_address + 16 * callback;
	stop_with("an address outside of the memory of the console was to get a number of 32 bits:", (size_t)pointer);
	return 0;
}

void *from_short_address(unsigned int number)
{
	for (const c_known_numbers *known = g_known_numbers; known != 0; known = known->next)
		if (number - known->number < known->size)
			return (void *)(known->start + (number - known->number));
	if (number - k_callback_address < 16 * k_callback_count)
		return callback_at((number - k_callback_address) / 16);
	return number != 0 ? memory_at(number) : 0;
}
#endif
