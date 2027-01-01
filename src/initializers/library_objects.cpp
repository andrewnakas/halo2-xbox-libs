// Registers the destructor of one object of the heap library (src/other), an area source. The other objects of the libraries are defined
// where they are used, and the compiler makes their functions there: the lock and the guard of the page table that heaps share in
// src/other/heap_front_end.cpp, the exception of operator new in src/libcmt/exception_objects.cpp.
// _cinit (src/xapilib/startup.cpp) calls these functions before the game starts, but not the destroy_ ones, see initializers_lib.h.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "other_lib.h"

extern const t_method g_heap_area_source_methods[];      // the virtual functions of c_area_source, src/other/heap_areas.cpp
extern s_virtual_object g_heap_area_source;              // a c_area_source, of which only the pointer to them matters here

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
