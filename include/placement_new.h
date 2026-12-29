// Placement new: `new (address) type(..)` runs a constructor on memory that is there already. For the two sources with the objects of the
// physics library (src/initializers/havok_*.cpp); other_lib.h has the same for the heap library.
#pragma once

inline void *__cdecl operator new(unsigned int, void *address) { return address; }
