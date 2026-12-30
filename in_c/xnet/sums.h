// The C versions of the network library's two sums: of words of 16 bits for packets, and of 32 bits for the settings on the disk.
#ifndef IN_C_XNET_SUMS_H
#define IN_C_XNET_SUMS_H

#include <stdint.h>

uint32_t checksum_add(uint32_t start, const void *data, uint32_t size);      // checksum.c
uint32_t sum_dwords(const void *data, uint32_t byte_count);                  // settings_disk.c

#endif
