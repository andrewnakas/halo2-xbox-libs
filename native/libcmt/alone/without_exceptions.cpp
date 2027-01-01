// The end of a program that has asked for an exception in place of a wrong result, with _controlfp. The base library, `xapilib`, has a better one: so this stands in
// a file of its own, and comes last for the linker as without_files.cpp does.
#include <stdlib.h>

extern "C" void RaiseException(unsigned long, unsigned long, unsigned long, const void *) { abort(); }
