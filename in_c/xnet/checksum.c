// The checksum of the protocols of the internet.
//
// The C version of src/xnet/checksum.asm.
#include "sums.h"

// Adds up data as 16-bit words, the lower byte first: the sum that the protocols of the internet use as a checksum (RFC 1071), where carries are
// added again. The sum begins with the low half of `start`, so that data in several pieces can be added up: each call gets the result of the one
// before. All pieces but the last must then have an even number of bytes, because each call begins with a new word. The result is the bare sum: a
// packet gets its complement, and the sum over a packet with a good checksum in it is ffffh.
// Stands for checksum_add_3dfe90 (0x3dfe90) and checksum_exits_3dfe80 (0x3dfe80), the jumps by which that one ends early for a short piece.
//
// The original adds 32 bits at a time and folds the sum in the end. That gives the same, because both are the sum modulo ffffh.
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
	while (sum > 0xffff)
	{
		sum = (sum & 0xffff) + (sum >> 16);
	}
	sum += start & 0xffff;
	return (uint32_t)((sum & 0xffff) + (sum >> 16));
}
