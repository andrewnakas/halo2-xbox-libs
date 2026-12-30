// `delete` for the programs for Windows, which go without the library of C++. The compiler puts a call of it into each virtual destructor; no program here
// deletes an object of the heap in this way.
#include <stdlib.h>

void operator delete(void *memory) noexcept { free(memory); }
