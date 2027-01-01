// The variables that src/dsound only declares: those that begin empty, and those that point to others. The tables come from the executable, see
// from_executable.c.
#include "dsound_lib.h"
#include "dsound_device.h"
#include "dsound_hardware.h"
#include "dsound_parameters.h"
#include "dsound_registers.h"
#include "chip.h"
#include "critical_sections.h"
#include "values.h"

// ---- what begins empty

// device.cpp, memory.cpp, shared_heap.cpp, page_pool.cpp and effects_cipher.cpp
c_device *g_sound_device;
long g_fpu_saves;
KFLOATING_SAVE g_fpu_state;
dword g_pool_bytes, g_contiguous_bytes, g_heap_bytes, g_heap_used, g_free_pages;
c_shared_heap *g_shared_heap;
qword g_key_stream;

// settings.cpp, effect_parameters.cpp and flat_3d.cpp
s_mixbins g_no_mixbins;
dword g_speaker_configuration, g_prepare_before_conversion, g_3d_functions_installed;
offset_function g_offset_function;
angles_function g_angles_function;
cone_angle_function g_cone_angle_function;
speed_function g_speed_function;
distance_volume_function g_distance_volume_function;
cone_volume_function g_cone_volume_function;
front_and_rear_function g_front_and_rear_function;
center_function g_center_function;
doppler_function g_doppler_function;
head_filter_function g_head_filter_function;

// hardware.cpp, hardware_voice.cpp, processor.cpp, processor_events.cpp and output.cpp
s_shared_memory g_shared_memory[k_shared_count];
dword g_free_voices, g_free_3d_voices, g_forced_ends, g_encoder_restarts, g_sound_shut_down;
extern "C" { dword g_sound_processor_restart_count; }
KINTERRUPT g_processor_interrupt, g_output_interrupt;
c_output *g_output;

// ---- the lock of the library is free from the start; and no title has forced a speaker setting yet

RTL_CRITICAL_SECTION g_sound_lock = FREE_CRITICAL_SECTION(g_sound_lock);
dword g_forced_speaker_configuration = k_speakers_from_console;

// A word of the encoder's program, in the memory of the second signal processor.
dword *g_encoder_guard = FROM_SHORT_ADDRESS(dword, APU_BASE + k_encoder_guard);

double g_two_pi = 2 * 3.14159265358979323846;
CALCULATED(double, g_two_pi, (&g_two_pi), 1, 0x385760)

// ---- which speakers a voice plays into: how many, and how loud each. Voices that are not in space have theirs by the number of channels / 2

#define MIXBINS(name, volumes, address) \
	extern "C" s_mixbin_volume volumes[]; \
	WRITABLE(s_mixbins, name, 1) = { { 0, volumes } }; \
	RECORDS(name, 1, address, "da")
MIXBINS(g_space_voice_mixbins, g_space_voice_mixbin_volumes, 0x38589c)
MIXBINS(g_space_mixbins, g_space_mixbin_volumes, 0x3858a4)
MIXBINS(g_six_channel_mixbins, g_six_channel_volumes, 0x3858ac)
MIXBINS(g_four_channel_mixbins, g_four_channel_volumes, 0x3858b4)
MIXBINS(g_two_channel_mixbins, g_two_channel_volumes, 0x3858bc)

s_mixbins *g_usual_mixbins[4] =
	{ writable_g_two_channel_mixbins, writable_g_two_channel_mixbins, writable_g_four_channel_mixbins, writable_g_six_channel_mixbins };
