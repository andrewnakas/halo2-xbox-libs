// The tables of the sound library that come from the executable of the game: see native/values/values.h. src/dsound and its headers say what each holds. The
// programs of the two signal processors are not among them: the sources leave these out on purpose, and the made-up chip has something in their place.
#include "values.h"

// device.cpp and settings.cpp: formats, and the values with which buffers, voices and the listener begin
NUMBERS(uint32_t, g_mixing_format, 5, 0x385748)
NUMBERS(uint32_t, g_silence_format, 5, 0x385784)
NUMBERS(uint32_t, g_adpcm_guid, 4, 0x385798)
NUMBERS(uint32_t, g_pcm_guid, 4, 0x3857a8)
NUMBERS(uint32_t, g_default_reverb, 12, 0x3857b8)
NUMBERS(uint32_t, g_default_listener, 16, 0x3857e8)
NUMBERS(uint32_t, g_default_voice_reverb, 9, 0x385828)
NUMBERS(uint32_t, g_default_voice_3d, 19, 0x385850)

// settings.cpp: which speakers a voice plays into, and how loud; the lists of variables.cpp have them
NUMBERS(uint32_t, g_space_voice_mixbin_volumes, 10, 0x3858c4)
NUMBERS(uint32_t, g_space_mixbin_volumes, 8, 0x3858ec)
NUMBERS(uint32_t, g_six_channel_volumes, 12, 0x38590c)
NUMBERS(uint32_t, g_four_channel_volumes, 8, 0x38593c)
NUMBERS(uint32_t, g_two_channel_volumes, 4, 0x38595c)

// flat_3d.cpp and hardware_voice_sound.cpp: what each ear hears of a sound from some direction, and a filter that changes nothing
NUMBERS(float, g_to_the_right, 3, 0x385a48)
NUMBERS(uint8_t, g_head_filters, 3904, 0x385a58)
NUMBERS(uint8_t, g_plain_head_filter, 32, 0x3869c0)

// reverb.cpp: the first echoes of a room and the later ones
NUMBERS(uint32_t, g_reflections, 20, 0x3869e8)
NUMBERS(float, g_diffusion_signs, 8, 0x386a38)
NUMBERS(float, g_echo_times, 8, 0x386a68)

// hardware.cpp, hardware_voice.cpp and output.cpp: registers of the chip
NUMBERS(uint32_t, g_list_registers, 9, 0x38699c)
NUMBERS(uint32_t, g_ring_sizes, 2, 0x386a90)
NUMBERS(uint32_t, g_channel_registers, 2, 0x386ab4)
NUMBERS(uint32_t, g_channel_interrupts, 2, 0x386ac0)
