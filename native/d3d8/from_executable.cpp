// The tables of the graphics library that come from the executable of the game: see native/values/values.h. src/d3d8 and d3d8_lib.h say what each holds.
#include <xboxkrnl/xboxkrnl.h>
#include "values.h"

// formats.cpp and inlined.cpp
NUMBERS(uint32_t, g_tile_pitches, 26, 0x4039e8)
NUMBERS(uint8_t, g_format_properties, 66, 0x403a50)
NUMBERS(uint32_t, g_palette_sizes, 4, 0x404050)

// push_buffer.cpp: how the chip is set at the start
NUMBERS(uint8_t, g_first_stage_states, 32, 0x404060)
NUMBERS(uint32_t, g_first_render_states, 109, 0x404080)

// render_states.cpp: the command for each render state, and what else is out of date after a change
NUMBERS(float, g_detail_biases, 7, 0x403ad8)
NUMBERS(uint32_t, g_changes_of_stage_states, 22, 0x43e5e8)
NUMBERS(uint32_t, g_changes_of_render_states, 44, 0x43e640)
NUMBERS(uint32_t, g_render_state_headers, 92, 0x43e6f0)

// shaders_and_targets.cpp: constants and programs for vertices that are in screen coordinates already
NUMBERS(uint32_t, g_whole_viewport, 6, 0x403b88)
NUMBERS(float, g_fixed_pipeline_constants, 12, 0x403ca0)
NUMBERS(uint32_t, g_pass_through_program, 48, 0x403cd0)
NUMBERS(uint32_t, g_pass_through_program_affine, 44, 0x403d90)
NUMBERS(uint32_t, g_pass_through_program_vertex_fog, 48, 0x403e40)
NUMBERS(uint32_t, g_coordinate_counts, 4, 0x403f00)

// state_changes.cpp
NUMBERS(uint32_t, g_minification_filters, 6, 0x4039d0)
NUMBERS(uint8_t, g_vertex_elements, 32, 0x475cb4)

// textures_and_viewport.cpp: the states and the program with which a picture is drawn over the screen
NUMBERS(uint32_t, g_changes_of_matrices, 10, 0x403f10)
NUMBERS(uint32_t, g_picture_stage_states, 22, 0x403f38)
NUMBERS(uint32_t, g_picture_render_states, 40, 0x403f90)
NUMBERS(uint32_t, g_picture_program, 8, 0x404030)

// math.cpp: a curve for highlights, as pieces of straight lines
NUMBERS(float, g_specular_slopes, 32, 0x404238)
NUMBERS(float, g_specular_offsets, 32, 0x4042b8)

// video_mode.cpp
NUMBERS(uint32_t, g_video_modes, 555, 0x4043e0)

// interrupts.cpp and film.cpp: messages, and the file in which the pictures of a film are kept
NUMBERS(char, g_text_error_details, 67, 0x404338)
NUMBERS(char, g_text_chip_error, 91, 0x404380)
NUMBERS(char, g_text_new_line, 2, 0x4536c4)
WRITABLE(OBJECT_STRING, g_film_file_name, 1);
RECORDS(g_film_file_name, 1, 0x475d78, "wwt")
