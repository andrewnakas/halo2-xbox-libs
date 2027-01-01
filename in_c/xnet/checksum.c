// The checksum of the protocols of the internet.
//
// The C version of src/xnet/checksum.asm.
#include "sums.h"

// Returns the sum for the Internet checksum before complementing it (RFC 1071). Add little-endian 16-bit words and fold carries back into the low half.
// To continue, pass the previous sum in the low 16 bits of `start`. Only the final piece may have an odd byte count.
// Store the complement in the packet. Including it in the sum gives 0xffff.
// Stands for checksum_add_3dfe90 (0x3dfe90) and checksum_exits_3dfe80 (0x3dfe80), the jumps by which that one ends early for a short piece.
uint32_t checksum_add(uint32_t start, const void *data, uint32_t size)
{
	const uint8_t *bytes = (const uint8_t *)data;
	uint64_t sum = 0;
	uint32_t i;

	for (i = 0; i + 1 < size; i += 2)
	{
		sum += bytes[i] | (uint32_t)bytes[i + 1] << 8;
	}
	if (size & 1)
	{
		sum += bytes[size - 1];        // as if a 0 came after it
	}
	// Fold until only one word remains. Adding the starting word can then produce just one more carry.
	while (sum > 0xffff)
	{
		sum = (sum & 0xffff) + (sum >> 16);
	}
	sum += start & 0xffff;
	return (uint32_t)((sum & 0xffff) + (sum >> 16));
}
