// Stands for native/include/longer_records.h in the graphics library: its records that are longer with 64 bits, because they keep whole addresses. These may
// be so, since only the library and its program read them, and both are built with the same headers. What the chip reads must not grow: its commands, its
// buffers, textures and vertices have addresses of 32 bits (include/short_addresses.h).
#pragma once

#include "list_of_longer_records.h"

// what a program hands over or gets
LONGER(s_surface);
LONGER(s_stream);
LONGER(s_parameters);
LONGER(s_locked);
LONGER(s_locked_box);
LONGER(s_private_data);
LONGER(s_patch);
// the library itself
LONGER(s_fence);
LONGER(s_stream_source);
LONGER(s_pixel_shader);
LONGER(s_saved_state);
LONGER(s_unknown);
LONGER(s_debug_data);
LONGER(s_device);
// the driver, with records of the kernel
LONGER(s_list);
LONGER(s_event);
LONGER(s_miniport);
// from a header of the base library: the head of the running program and the kernel's record of the processor
LONGER(s_tls_directory);
LONGER(s_executable);
LONGER(s_debug_monitor);
LONGER(s_processor);
