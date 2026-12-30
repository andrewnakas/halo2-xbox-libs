// Puts the library's sources together. The game and the library were built in one link with link-time code generation: the compiler saw all
// functions at once, and chose registers and calling conventions by who calls whom and in which order it met them. So the order of the files
// below, and that of the declarations and functions in them, must stay. docs/files/d3d8.txt says what is in which file.
//
// The marks are for tools/ltcg.py, which makes the link: @ltcg asks for one, each @with adds a file to it, and @nopin allows all functions to get
// their arguments in registers, also those that the game calls.
// @flags /O2 /Ob1 /Gz
// @ltcg
// @nopin
// @with inlined.cpp
// @with small_functions.cpp
// @with render_states.cpp
// @with shaders_and_targets.cpp
// @with textures_and_viewport.cpp
// @with swap_and_clear.cpp
// @with push_buffer.cpp
// @with device.cpp
// @with math.cpp
// @with formats.cpp
// @with miniport.cpp
// @with interrupts.cpp
// @with video_mode.cpp
// @with state_changes.cpp
// @with texture_matrices.cpp
// @with film.cpp
// @with chip_setup.cpp
// @with patches.cpp
// @with combiners.cpp
// @with palette.cpp
#include "d3d8_lib.h"
