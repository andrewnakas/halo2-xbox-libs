// The checksum of the settings on the disk.
//
// The C version of the assembly in src/xnet/settings_disk.cpp.
#include "sums.h"

// Returns the sum of all numbers of 32 bits in the data, the lowest byte first, with the carries added again. What is left of `byte_count` beyond a
// multiple of 4 does not count. The checksum of a sector is the complement of this sum, made while its place in the sector is 0.
// Stands for sum_dwords (0x3cf9ac).
uint32_t sum_dwords(const void *data, uint32_t byte_count)
{
	const uint8_t *bytes = (const uint8_t *)data;
	uint64_t sum = 0;
	uint32_t i;

	for (i = 0; i < byte_count / 4; i++, bytes += 4)
	{
		sum += bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
	}
	sum = (sum & 0xffffffff) + (sum >> 32);
	return (uint32_t)(sum + (sum >> 32));
}
