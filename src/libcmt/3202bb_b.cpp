// C runtime: operator new and operator delete.
// @flags /O1
#include "crt_lib.h"

namespace std { void __cdecl _Nomemory(); }

void *__cdecl operator new(size_t size)
{
	void *memory;
	while ((memory = malloc(size)) == 0)
		if (_callnewh(size) == 0)
			std::_Nomemory();
	return memory;
}

void __cdecl operator delete(void *memory)
{
	free(memory);
}
