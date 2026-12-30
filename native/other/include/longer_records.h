// Stands for native/include/longer_records.h in the heap for the network code of the game: its records that are longer with 64 bits, because they keep whole
// addresses. The others hold only numbers. At one of those that grows layout_checks.h stops the compiler.
#pragma once

template <class t_record> struct s_longer { enum { yes = 0 }; };
#define LONGER(record) struct record; template <> struct s_longer<record> { enum { yes = 1 }; }
#define IS_LONGER(type) s_longer<type>::yes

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
