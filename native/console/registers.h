// How a console notices that the library reads or writes the registers of a chip, or looks at a piece of memory. registers.cpp does it, with the help of the
// system: registers_on_linux.cpp or registers_on_windows.cpp; and registers_on_arm.cpp knows the instructions of an ARM. In the emulator the tests do this in
// Python.
#pragma once
#include "xl.h"

bool map_registers(dword address, dword size);         // so many bytes at this address are registers from now on; false if something else is there
void watch_memory(size_t address, dword size, bool on); // from now on, or no longer, each look at this memory is told
void notice_on_stack(void *stack, dword size);         // the functions below run on this stack, and not on one that only this file knows

// Each console has these itself. A register is named by its address, a size is in bytes.
dword register_read(dword address, dword size);        // returns what the library gets
void register_written(dword address, dword size, dword value);
void memory_looked_at(size_t address);                 // the library is about to read watched memory

bool page_is_watched(size_t address);                  // whether the page is closed because a part of it is watched
bool is_register(size_t address);                      // whether map_registers has named this place
bool is_watched(size_t address);                       // whether watch_memory has

// ---- between registers.cpp and the file for the system

const dword k_page = 4096;                             // bytes
void begin_to_notice();                                // has the system call the next two functions; it may be told so more than once
// An instruction has touched a page that is closed. Gets ready for it, and opens the page; then the processor does this one instruction and stops.
void page_is_touched(size_t address, bool is_write, const byte *instruction);
void instruction_is_done();                            // the processor has stopped after it
bool reserve_registers(dword address, dword size);     // closed pages at this address; false if something else is there
void open_pages(size_t address, dword size, bool open); // whether these pages may be read and written; they are whole ones

// ---- registers_on_windows.cpp

const dword k_block = 0x10000;                         // bytes: the smallest piece in which Windows gives out addresses
bool take_pages(size_t address, dword size);           // closed pages at this address, also in the middle of a block; false if something else is there
