// Marks each address at which the original begins a piece of code without jumps, and so each function that is called: Original.note_reach in original.py. In
// Python this would take a hundred times as long.
#include <stdint.h>

// The form of this function is that of Unicorn for its hooks. marks: a byte for each address from 0 on.
void mark_block(void *emulator, uint64_t address, uint32_t size, uint8_t *marks)
{
	marks[address] = 1;
}
