//== in front
#include "chip_registers.h"
// Where the chip shows its registers on the console. The memories of the signal processors, which the library also reads and writes with memcpy, are
// an array here: that is what APU_BASE is for in the sources, which keep the addresses in it in 32 bits.
#define k_apu_base 0xfe800000
//== #define APU_BASE
#define APU_BASE SHORT_ADDRESS(g_chip.window)
//== #define APU_AT
#define APU_AT(offset) s_chip_register<dword>(k_apu_base + (offset))
//== #define CODEC
#define CODEC(offset) s_chip_register<dword>(k_codec_base + (offset))
//== #define CODEC_WORD
#define CODEC_WORD(offset) s_chip_register<word>(k_codec_base + (offset))
//== #define CODEC_BYTE
#define CODEC_BYTE(offset) s_chip_register<byte>(k_codec_base + (offset))
