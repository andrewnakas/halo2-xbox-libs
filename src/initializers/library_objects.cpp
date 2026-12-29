// Constructs and destroys objects of two libraries: the exception that operator new of the C library throws, and three objects of the heap
// library (src/other). Its header, other_lib.h, explains the words area and page table; the shared table below is the page table that heaps
// share, a c_find. The exception and the guard of the shared table are made by other files when they are first needed; here are only their
// destructors.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "other_lib.h"
#include "layout_checks.h"

struct c_bad_alloc                      // std::bad_alloc, as src/libcmt/exception_objects.cpp makes it
{
	const t_method *methods;        // 0x0
	const char *text;               // 0x4: what the exception says
	int owns_text;                  // 0x8: not 0 if the text goes with the exception
	~c_bad_alloc();
};
CHECK_SIZE(c_bad_alloc, 0xc);
// @symbol ??1c_bad_alloc@@QAE@XZ 0x3202df
extern c_bad_alloc g_no_memory_exception;

extern const t_method g_heap_area_source_methods[];      // the virtual functions of c_area_source, src/other/heap_areas.cpp
extern s_virtual_object g_heap_area_source;              // a c_area_source, of which only the pointer to them matters here
extern c_spinlock g_heap_table_lock;
extern c_thread_safe g_heap_table_guard;

// Destroys the exception for "no memory" of operator new. The function that throws it for the first time makes it and registers this
// (std::_Nomemory in src/libcmt/exception_objects.cpp).
// @retail 0x379bfa
void destroy_no_memory_exception()
{
	g_no_memory_exception.~c_bad_alloc();
}

// Destroys the area source: that only sets the pointer to its virtual functions once more.
// @retail 0x379c10
void destroy_heap_area_source()
{
	g_heap_area_source.methods = g_heap_area_source_methods;
}

// Registers the destructor of an area source of the plain kind, which takes memory from the kernel. The compiler has filled in the object,
// and nothing else in the executable refers to it.
// @retail 0x379600
void construct_heap_area_source()
{
	atexit(destroy_heap_area_source);
}

// Destroys the lock: closes its semaphore, if a thread ever had to wait.
// @retail 0x379c20
void destroy_heap_table_lock()
{
	g_heap_table_lock.~c_spinlock();
}

// Constructs the lock for making and destroying the shared table, in which heaps look up the page of an address. The first heap that uses
// the table makes it and the last one destroys it; this lock also protects the count of these heaps. What is in the table is protected by
// two locks of its own, and g_heap_table_guard says whether they must be claimed. The semaphore on which threads wait counts up to 0x100.
// The other number, how often a thread may try before it waits, is stored but never used.
// @retail 0x379610
void construct_heap_table_lock()
{
	new (&g_heap_table_lock) c_spinlock(k_usual_spins, k_maximum_threads);
	atexit(destroy_heap_table_lock);
}

// Destroys the guard, which says that the shared table must claim its locks. The first heap that uses the table makes it and registers this
// (src/other/heap_front_end.cpp).
// @retail 0x379c30
void destroy_heap_table_guard()
{
	g_heap_table_guard.~c_thread_safe();
}
