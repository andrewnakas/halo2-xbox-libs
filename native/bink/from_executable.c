// The tables of the film library that come from the executable of the game: see native/values/values.h. src/bink says beside each declaration what it holds.
#include "values.h"

// lists.c: the sixteen codes for numbers of four bits
NUMBERS(uint8_t, g_codes_0, 16, 0x43baa0)
NUMBERS(uint8_t, g_codes_1, 32, 0x43bab0)
NUMBERS(uint8_t, g_codes_2, 32, 0x43bad0)
NUMBERS(uint8_t, g_codes_3, 32, 0x43baf0)
NUMBERS(uint8_t, g_codes_4, 32, 0x43bb10)
NUMBERS(uint8_t, g_codes_5, 32, 0x43bb30)
NUMBERS(uint8_t, g_codes_6, 32, 0x43bb50)
NUMBERS(uint8_t, g_codes_7, 64, 0x43bb70)
NUMBERS(uint8_t, g_codes_8, 64, 0x43bbb0)
NUMBERS(uint8_t, g_codes_9, 64, 0x43bbf0)
NUMBERS(uint8_t, g_codes_10, 64, 0x43bc30)
NUMBERS(uint8_t, g_codes_11, 64, 0x43bc70)
NUMBERS(uint8_t, g_codes_12, 64, 0x43bcb0)
NUMBERS(uint8_t, g_codes_13, 128, 0x43bcf0)
NUMBERS(uint8_t, g_codes_14, 128, 0x43bd70)
NUMBERS(uint8_t, g_codes_15, 128, 0x43bdf0)

// plane_decoder.c
NUMBERS(uint8_t, g_bit_counts, 129, 0x43bfd8)
NUMBERS(uint8_t, g_pixel_orders, 16 * 64, 0x43e108)

// transform.c: for whole blocks, and for blocks of differences
NUMBERS(int32_t, g_transform_factors, 16 * 64, 0x43c080)
NUMBERS(int32_t, g_transform_factors_moved, 16 * 64, 0x43d0a0)
