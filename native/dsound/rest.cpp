// What src/dsound asks for and no source gives that is built here.
#include "dsound_lib.h"
#include "chip_programs.h"

// The places of the programs that chip_programs.h declares. The test driver fills them with made-up words.
dword g_encoder_start[0x320 / 4], g_encoder_program[0x17f], g_encoder_part_0[0x2f2], g_encoder_part_1[0x862], g_encoder_part_2[0x652],
	g_encoder_part_3[0x6d3], g_encoder_part_4[0xbc], g_encoder_part_5[0xc9], g_encoder_settings[0x18];
dword g_default_effects_image[0x5cc / 4];
