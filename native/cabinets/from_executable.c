// LZX needs only these three tables. The package test fills them from the rules of the cabinet format.
#include "values.h"

NUMBERS(uint32_t, g_lzx_first_distances, 291, 0x56c760)
NUMBERS(uint8_t, g_lzx_distance_bits, 291, 0x56cbf0)
NUMBERS(uint8_t, g_lzx_modulo_17, 34, 0x56cf64)
