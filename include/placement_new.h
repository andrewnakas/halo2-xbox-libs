// Placement new: `new (address) type(..)` runs a constructor on memory that is there already. The physics library and the heap library make their
// objects that way (src/initializers, src/other).
#pragma once

inline void *__cdecl operator new(unsigned int, void *address) { return address; }
// The compiler calls this in place of the usual one if the constructor throws an exception; it does nothing.
// @symbol ??3@YAXPAX0@Z 0x175f40
void __cdecl operator delete(void *, void *);
