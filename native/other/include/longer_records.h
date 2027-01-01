// Stands for native/include/longer_records.h in the heap for the network code of the game: its records that are longer with 64 bits, because they keep whole
// addresses. The others hold only numbers. At one of those that grows layout_checks.h stops the compiler.
#pragma once

#include "list_of_longer_records.h"

LONGER(c_front_end);
LONGER(c_heap);
LONGER(c_area_source);
// pages, and what each knows of its pieces
LONGER(c_page);
LONGER(c_list);
LONGER(c_bucket_link);
LONGER(c_new_page_link);
LONGER(c_find_link);
LONGER(c_shared_find_link);
LONGER(s_allocation);
LONGER(c_bucket);
LONGER(c_new_pages);
LONGER(c_find);
// caches
LONGER(c_cache);
LONGER(c_connections);
LONGER(s_deleted);
// locks, which have the handles of semaphores
LONGER(c_spinlock);
LONGER(c_sharelock);
LONGER(c_thread_safe);
// the default filter of the physics library: objects with a table of functions, one with five
LONGER(c_allocator);
LONGER(c_referenced);
LONGER(c_body_pair_filter);
LONGER(c_child_filter);
LONGER(c_ray_child_filter);
LONGER(c_ray_filter);
LONGER(c_default_filter);
// from initializers_lib.h, for the one object that the start of the game makes
LONGER(s_virtual_object);
