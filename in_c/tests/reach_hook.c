// Marks the start of each block that runs in the range set by Reach in original.py.
// Skip functions that the test replaces.
#include <stdint.h>

// Both have a byte for each address from 0 on. left_out: not 0 where the test stands in for a function of the original, which does not run then.
struct s_reach { uint8_t *marks; const uint8_t *left_out; };

// The form of this function is that of Unicorn for its hooks.
void mark_block(void *emulator, uint64_t address, uint32_t size, struct s_reach *reach)
{
	if (!reach->left_out[address])
		reach->marks[address] = 1;
}
