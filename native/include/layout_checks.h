// Stands for include/layout_checks.h. The sizes of the records there are those of the console, with addresses of 32 bits; where an address has 64, a record
// with one is longer, if longer_records.h allows it.
#pragma once
#include <stddef.h>      // offsetof, for the sources that need it

#define CHECK_LAYOUT(condition) typedef char layout_check[(condition) ? 1 : -1]
#if __SIZEOF_POINTER__ == 4
#define CHECK_SIZE(type, size) CHECK_LAYOUT(sizeof(type) == (size))
#else
#include "longer_records.h"
#define CHECK_SIZE(type, size) CHECK_LAYOUT(sizeof(type) == (size) || IS_LONGER(type))
#endif
