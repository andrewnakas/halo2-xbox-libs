// Stands for include/layout_checks.h. The sizes of the records there are those of the console, with addresses of 32 bits; where an address
// has 64, a record with one is larger, and nothing is checked.
#pragma once
#include <stddef.h>      // offsetof, for the sources that need it

#define CHECK_LAYOUT(condition) typedef char layout_check[(condition) || sizeof(void *) != 4 ? 1 : -1]
#define CHECK_SIZE(type, size) CHECK_LAYOUT(sizeof(type) == (size))
