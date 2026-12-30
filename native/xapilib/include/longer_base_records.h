// The records of the base library that are longer with 64 bits, because they keep whole addresses: for longer_records.h of this library and of the one for
// signature files, which uses it. At any other record that grows layout_checks.h stops the compiler: it is one of the disk, such as the certificate of a
// program or the header of installed content.
#pragma once

template <class t_record> struct s_longer { enum { yes = 0 }; };
#define LONGER(record) struct record; template <> struct s_longer<record> { enum { yes = 1 }; }
#define IS_LONGER(type) s_longer<type>::yes

// the heap
LONGER(s_heap_parameters);
LONGER(s_heap_block);
LONGER(s_heap_direct);
LONGER(s_heap_notify);
LONGER(s_heap_range);
LONGER(s_heap_range_page);
LONGER(s_heap_segment);
LONGER(s_heap);
// what the library keeps, and what a program hands over
LONGER(s_overlapped);
LONGER(s_memory_status);
LONGER(s_thread_notify);
LONGER(s_loaded_content);
LONGER(s_signature_context);
LONGER(s_find_content);
LONGER(s_find_other);
LONGER(s_find_save);
// what a port has in place of the header of the program and of the kernel's block for the processor
LONGER(s_tls_directory);
LONGER(s_executable);
LONGER(s_debug_monitor);
LONGER(s_processor);
