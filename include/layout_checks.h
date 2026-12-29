// Checks of record sizes, in the form of halo2-decompiled: compilation stops if a record is not as large as in the executable's code.
// tools/layout.py writes them and compares the offsets in the comments with the compiler's.
#pragma once
#include <stddef.h>      // offsetof, for the sources that need it

// Each check that is met declares the same type once more.
#define CHECK_LAYOUT(condition) typedef char layout_check[(condition) ? 1 : -1]
#define CHECK_SIZE(type, size) CHECK_LAYOUT(sizeof(type) == (size))
