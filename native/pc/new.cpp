// `new` and `delete` for a program that has none from elsewhere: they take memory from the heap of the console, as those of a title do (src/libcmt/heap.cpp).
// Only the threads of the console may use it. So a program that has other threads links the library of C++ in front of this one, and gets all four from there:
// the linker takes a file out of a library only for what is still missing. That is why nothing else stands in this file. docs/NATIVE_PC.md says how.
#include <stddef.h>

extern "C" void *crt_new(size_t size);
extern "C" void crt_delete(void *memory);

void *operator new(size_t size) { return crt_new(size); }
void *operator new[](size_t size) { return crt_new(size); }
void operator delete(void *memory) noexcept { crt_delete(memory); }
void operator delete[](void *memory) noexcept { crt_delete(memory); }
