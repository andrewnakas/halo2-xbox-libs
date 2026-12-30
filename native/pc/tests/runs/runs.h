// Runs of the base library and of what is built on it, on the kernel for a PC, for each processor. A run says in words what comes of each step, and
// test_pc_runs.py compares these words, and the files that the run leaves, with those of the build for x86 with 32 bits. So no run may say an address, the number
// of a handle, or how much memory is free: these differ. Whether the build with 32 bits is right shows pc_steps.
//
//   main.cpp          chooses the run
//   files.cpp         files, folders, signatures
//   signature_files.cpp   files that say what the bytes of others have to be (src/xonlines)
//   threads.cpp       threads and all that they wait for
//   memory.cpp        memory in pages and for the chips, the heap of the base library
//   network_heap.cpp  the heap for the network code of the game (src/other)
//   cable.cpp         each packet that the network library sends. The run itself is that of the example, native/pc/example/talk.cpp
#pragma once
#include "base_names.h"           // native/xapilib/include: wide characters as L"text" has them
#include "xapi_lib.h"
#include "pc.h"

void say(const char *format, ...);                      // as printf
void step(const char *what, DWORD result);              // says what a call has returned, and the last error. In a line with more calls their order would be open
dword random_number(dword limit);                       // from 0 up to limit - 1: the same row of numbers in each run
void fill(void *memory, dword size, byte with);         // marks a piece of memory, so that is_filled can tell later whether something was written over it
bool is_filled(const void *memory, dword size, byte with);

void files();
void folders();
void signatures();
void signature_files();
void threads();
void mutexes();
void pages();
void heap();
void network_heap();
void cable();
