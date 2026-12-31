// The tables of the music decoder that come from the executable of the game: see native/values/values.h. src/wmadec and wmadec_lib.h say what each holds.
#include "values.h"

// asf_header.c: the numbers by which a file names its parts
NUMBERS(uint8_t, g_asf_header, 16, 0x39259c)
NUMBERS(uint8_t, g_asf_file_properties, 16, 0x3925ac)
NUMBERS(uint8_t, g_asf_stream_properties, 16, 0x3925bc)
NUMBERS(uint8_t, g_asf_content_description, 16, 0x3925cc)
NUMBERS(uint8_t, g_asf_audio_spread, 16, 0x3925fc)
NUMBERS(uint8_t, g_asf_other_correction, 16, 0x39260c)
NUMBERS(uint8_t, g_asf_audio_media, 16, 0x39261c)
NUMBERS(uint8_t, g_asf_content_encryption, 16, 0x39262c)
NUMBERS(uint8_t, g_asf_extended_description, 16, 0x39263c)
NUMBERS(uint8_t, g_asf_extra, 16, 0x39265c)
NUMBERS(uint8_t, g_asf_other_stream_properties, 16, 0x39266c)

// the code trees of block_header.c
NUMBERS(uint16_t, g_exponent_codes, 226, 0x3929b8)
NUMBERS(uint16_t, g_noise_gain_codes, 76, 0x392b80)

// and those of values.c: a tree, and for each code the zeros in front and the size of the value. The last nine are for a second channel that is a difference
NUMBERS(uint16_t, g_codes_low, 1244, 0x395f70)
NUMBERS(uint16_t, g_runs_low, 664, 0x39ec78)
NUMBERS(uint16_t, g_levels_low, 664, 0x39f1a8)
NUMBERS(uint16_t, g_codes_middle, 2847, 0x3932e8)
NUMBERS(uint16_t, g_runs_middle, 1334, 0x39c6d8)
NUMBERS(uint16_t, g_levels_middle, 1334, 0x39d148)
NUMBERS(uint16_t, g_codes_high, 872, 0x392c18)
NUMBERS(uint16_t, g_runs_high, 474, 0x39b898)
NUMBERS(uint16_t, g_levels_high, 474, 0x39bc50)
NUMBERS(uint16_t, g_difference_codes_low, 1104, 0x396928)
NUMBERS(uint16_t, g_difference_runs_low, 553, 0x39f6d8)
NUMBERS(uint16_t, g_difference_levels_low, 553, 0x39fb30)
NUMBERS(uint16_t, g_difference_codes_middle, 2002, 0x394fc8)
NUMBERS(uint16_t, g_difference_runs_middle, 1070, 0x39dbb8)
NUMBERS(uint16_t, g_difference_levels_middle, 1070, 0x39e418)
NUMBERS(uint16_t, g_difference_codes_high, 848, 0x394928)
NUMBERS(uint16_t, g_difference_runs_high, 433, 0x39c008)
NUMBERS(uint16_t, g_difference_levels_high, 433, 0x39c370)

// spectrum.c. These follow from formulas, too, but some have another last digit than the formula gives
NUMBERS(float, g_exponents_down, 72, 0x39b248)
NUMBERS(float, g_exponents_up, 50, 0x39b368)
NUMBERS(float, g_gain_fractions, 128, 0x39b430)

NUMBERS(uint16_t, g_critical_bands, 25, 0x39b67c)            // codec_setup.c
NUMBERS(float, g_line_spectrum, 160, 0x3a0308)           // filter.c
NUMBERS(uint32_t, g_silence_after_seek, 1, 0x3a05d8)        // audio_file.cpp
