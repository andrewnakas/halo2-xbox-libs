// Where the title's console has its memory. This stands apart from devices.h because memory_on_windows.cpp reads it: the types of the console that come with
// devices.h have the names of those of Windows.
#pragma once
#include "xl.h"

// The memory of the console, 64 MB, can be reached at two addresses. The libraries use the first one, and the graphics library also the second one, behind
// which the processor of the console keeps nothing in its cache. With 64 bits these are the short addresses (native/include/short_addresses.h), and memory_at
// says where the memory really lies: far above the program, with the record of the sound chip where build.py says. The memory of the graphics chip lies
// behind its registers, at its own address on both.
const dword k_memory = 0x80000000, k_memory_again = 0xf0000000;
const dword k_instance_memory = 0xfd700000, k_instance_size = 0x100000;       // that of the graphics chip

#if __SIZEOF_POINTER__ == 4
inline byte *memory_at(dword number) { return (byte *)number; }
#else
inline byte *memory_at(dword number) { return (byte *)k_chip_has_a_place - k_memory + number; }
#endif
const dword k_top_for_graphics = k_instance_size + 0x10000;                   // so much at the end of the memory belongs to the graphics chip
