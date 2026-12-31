// The programs of the two signal processors and their data. The sources leave them out on purpose, and a port has no use for them: it has no such
// processors. Their places are needed because the library copies them into the memory that it shares with the chip. The sizes are those of
// src/dsound/encoder.cpp and effects.cpp.
#pragma once

extern dword g_encoder_start[0x320 / 4], g_encoder_program[0x17f], g_encoder_part_0[0x2f2], g_encoder_part_1[0x862], g_encoder_part_2[0x652],
	g_encoder_part_3[0x6d3], g_encoder_part_4[0xbc], g_encoder_part_5[0xc9], g_encoder_settings[0x18];
extern dword g_default_effects_image[0x5cc / 4];
