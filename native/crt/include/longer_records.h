// Stands for native/include/longer_records.h in the part of the C library that needs the system: its records that are longer with 64 bits, because they keep
// whole addresses. At any other record that grows layout_checks.h stops the compiler.
#pragma once

#include "list_of_longer_records.h"

LONGER(s_file_handle);
LONGER(s_locked_stream);
LONGER(s_counted_string);
LONGER(s_float_functions);
LONGER(FrameInfo);
LONGER(s_thread_data);
LONGER(s_kernel_thread);
LONGER(s_numbered_lock);
LONGER(s_fatal_message);
LONGER(s_thread_notify);
LONGER(s_exception_action);
