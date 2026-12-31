// The variables that src/d3d8 only declares, and that begin empty. The tables come from the executable, see from_executable.cpp.
#include "d3d8_lib.h"
#include "d3d8_miniport.h"
#include "values.h"

// render_states.cpp, device.cpp and push_buffer.cpp
s_device g_device;
s_device *g_current_device;
dword g_segment_size, g_changes;
dword g_render_states[k_rs_count], g_stage_states[k_stage_count][k_ts_count];
s_registers *g_chip_registers;
dword g_push_buffer_size, g_stop_after_kick;
struct s_stopped_channel { dword put, get; } g_stopped_channel;           // the same as in push_buffer.cpp, which has it for itself
struct s_private_data;
s_private_data *g_private_data;

// shaders_and_targets.cpp, state_changes.cpp and inlined.cpp
s_shader g_format_shader, g_direct_shader;
dword g_shader_constants[k_vertex_constant_count][4];
s_stream_source g_stream_sources[k_stream_count];
dword g_index_data;
float g_unused_table[24];

// textures_and_viewport.cpp, video_mode.cpp and interrupts.cpp
dword g_soft_display_filter, g_soft_display_filter_known, g_flicker_filter, g_flicker_filter_known, g_video_settings, g_shown_picture;

// film.cpp
void *g_film_file;
dword g_film_frame_size, g_film_question, g_film_order_flags, g_film_order_last, g_film_saved_interval, g_film_options;
IO_STATUS_BLOCK g_film_status;
int64 g_film_last_time, g_film_interval;
long g_film_frame_count;
LARGE_INTEGER g_film_position;

// ---- math.cpp: the matrix that changes nothing

float filled_identity_matrix[16] LINKED_AS(g_identity_matrix) = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
CALCULATED(float, g_identity_matrix, filled_identity_matrix, 16, 0x403a98)
