// Objects of two libraries: the exception that operator new throws, and three objects of the heap library (src/other, include/other_lib.h).
// @flags /O2 /arch:SSE
#include "initializers_lib.h"

#include "other_lib.h"
#include "layout_checks.h"

struct c_bad_alloc { long unknown_0[3]; ~c_bad_alloc(); };     // std::bad_alloc
CHECK_SIZE(c_bad_alloc, 0xc);
// @symbol ??1c_bad_alloc@@QAE@XZ 0x3202df
extern c_bad_alloc g_no_memory_exception;
extern s_virtual_object g_heap_area_source;
extern const t_method g_heap_area_source_methods[];
extern c_spinlock g_heap_table_lock;
extern c_thread_safe g_heap_table_guard;

// The exception for "no memory" of operator new. The function that throws it first makes it, and registers this
// (src/libcmt/exception_objects.cpp).
// @retail 0x379bfa
void destroy_no_memory_exception()
{
	g_no_memory_exception.~c_bad_alloc();
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379c10
void destroy_heap_area_source()
{
	g_heap_area_source.methods = g_heap_area_source_methods;
}

// A source of memory of the plain kind (c_area_source). It is finished at compile time; only its destructor is registered.
// Nothing else in the executable refers to it.
// @retail 0x379600
void construct_heap_area_source()
{
	atexit(destroy_heap_area_source);
}

// Closes the semaphore of the lock, if threads ever had to wait for it.
// @retail 0x379c20
void destroy_heap_table_lock()
{
	g_heap_table_lock.~c_spinlock();
}

// The lock around the table that all heaps share: at most 0x1000 turns, and 0x100 waiting threads.
// @retail 0x379610
void construct_heap_table_lock()
{
	new (&g_heap_table_lock) c_spinlock(0x1000, 0x100);
	atexit(destroy_heap_table_lock);
}

// The guard inside that table. The first heap makes it, and registers this (src/other/heap_front_end.cpp).
// @retail 0x379c30
void destroy_heap_table_guard()
{
	g_heap_table_guard.~c_thread_safe();
}
