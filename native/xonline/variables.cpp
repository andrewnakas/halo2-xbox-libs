// The tables of the unpacker, which src/xonline only declares. They follow from the public description of LZX, the method of cabinet files.
#include "xonline_lib.h"

// A distance is written as the number of a slot and some bits behind it: none for the first four slots, then one more for every second slot, up to 17.
// There are 50 slots for the largest window, 2 MB, and fewer for a smaller one.
#define FROM_EACH_NUMBER(X) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15) X(16)
#define TWO_SLOTS(bits) bits, bits,
extern const byte g_lzx_distance_bits[50] = { 0, 0, 0, 0, FROM_EACH_NUMBER(TWO_SLOTS) 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17 };

// So each slot begins where the one before it ends. The numbers here are less by 2, because the slots 0 to 2 stand for the last three distances.
#define FIRST_OF_TWO(bits) (2 << (bits)) - 2, (3 << (bits)) - 2,
#define FIRST_WITH_17(slot) ((slot) - 34 << 17) - 2
extern const dword g_lzx_first_distances[50] =
{
	0, 0, 0, 1, FROM_EACH_NUMBER(FIRST_OF_TWO)
	FIRST_WITH_17(36), FIRST_WITH_17(37), FIRST_WITH_17(38), FIRST_WITH_17(39), FIRST_WITH_17(40), FIRST_WITH_17(41), FIRST_WITH_17(42),
	FIRST_WITH_17(43), FIRST_WITH_17(44), FIRST_WITH_17(45), FIRST_WITH_17(46), FIRST_WITH_17(47), FIRST_WITH_17(48), FIRST_WITH_17(49),
};

// The rest of a division by 17 for the numbers from -17 to 16: the length of a code is written as the difference from the one before
#define NUMBERS_TO_16 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
extern const byte g_lzx_modulo_17[34] = { NUMBERS_TO_16, NUMBERS_TO_16 };
