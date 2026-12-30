// Stand-in for the compiler's own header: the size of a block, and memory from the stack.
#pragma once
#include <stdlib.h>
#define _alloca __builtin_alloca
#ifdef __cplusplus
extern "C" {
#endif
size_t __cdecl _msize(void *);
#ifdef __cplusplus
}
#endif
