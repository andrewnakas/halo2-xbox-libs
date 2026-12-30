// The kernel of a made-up console on which whole programs run: here those that try out the network library. Each function does what the one of the
// console's kernel with the same public name does, as far as the libraries use it, and stops the console if one of them breaks a rule. A few functions are
// there for other libraries: the locks, and what tells about blocks and pages of memory.
// include/xboxkrnl/xboxkrnl.h declares those functions; here is what a console and the programs on it need besides. Begin with kernel_run.
//
//   kernel.cpp           the clock, and what happens while it goes on; looking at it; what a program calls at the start and the end of the console
//   threads.cpp          threads that take turns, events, locks, the last error
//   deferred_calls.cpp   the interrupt level, deferred calls, timers
//   interrupts.cpp       what a chip calls when it wants to be heard
//   memory.cpp           memory in blocks, and memory in whole pages, which a chip can read
//   without_system.cpp   what compilers ask of the C library, for the console around the original
//   registers.cpp        notices when a library touches the registers of a chip (registers.h), with registers_on_linux.cpp or registers_on_windows.cpp
//
// A deferred call is a function that an interrupt or a timer leaves for a moment at which nothing more urgent runs; the sources of the libraries say
// deferred procedure. The other made-up kernel is native/system: there the test is the kernel, because each call of it is compared. Of this folder it takes
// only registers.cpp with its files for the systems.
#pragma once
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>

const int64 k_no_time = 0x7fffffffffffffffLL;
const dword k_100ns_per_millisecond = 10000;

// ---- what each console has itself

void stop_with(const char *why, dword value);          // the library has broken a rule: ends the program
void devices_work();                                   // its chips do what is due now, at kernel_time()
int64 devices_next_time();                             // when one of them has something to do by itself, k_no_time = never
dword devices_interrupt();                             // a bit for each interrupt line on which a chip wants to be heard
dword physical_address(const void *address);           // the number by which the chips know a place in the memory

// ---- kernel.cpp

// The memory of a console: pages for MmAllocateContiguousMemoryEx, which a chip can read, and a pool for blocks of any size. Both begin at a page.
struct s_console_memory { byte *pages; dword pages_size; byte *pool; dword pool_size; };

void kernel_start(const s_console_memory *memory, int64 date, dword first_tick);          // date: KeQuerySystemTime at the start; first_tick: KeTickCount
void kernel_run(int64 until);                          // moves the clock on and does all that is due up to then
void kernel_pass_time(dword units);                    // the same for a program: so many units of 100 ns go by
int64 kernel_next_time();                              // when the next thing is due, k_no_time = never
int64 kernel_time();                                   // since the console was switched on, in units of 100 ns
void look_at_clock(dword milliseconds);                // somebody may be waiting with calls alone, see there
void kernel_shut_down();                               // tells whoever has asked for it that the console shuts down

// ---- threads.cpp

void threads_start();
void kernel_start_thread(void (*function)(void *), void *parameter);
bool run_threads();                                    // each thread that has nothing to wait for; returns whether there was one
int64 threads_next_time();                             // when a thread stops waiting, k_no_time = none does by itself
bool in_thread();                                      // false for a program that runs on the console without one
HANDLE kernel_make_event(EVENT_TYPE type);             // for CreateEvent of a program. Close it with ObfDereferenceObject
dword kernel_count_signals(HANDLE event);              // how often it was set
extern dword g_locks_held;                             // critical sections in which somebody is

// ---- deferred_calls.cpp

// Two variables that the libraries read by themselves (current_irql, in_deferred_call). The original finds them behind fs, so around the original they
// lie there: native/tests/around_the_original.py.
extern byte g_interrupt_level;                         // PASSIVE_LEVEL, DISPATCH_LEVEL, or in an interrupt that of the device
extern dword g_in_deferred_call;                       // not 0 while a deferred call runs
extern int64 g_date;                                   // KeQuerySystemTime at the start

void deferred_calls_start();                           // forgets all calls and timers
void run_deferred_calls();                             // runs those that wait, unless the interrupt level is too high
void run_timers();                                     // queues the deferred calls of all timers that are due
int64 timers_next_time();                              // when the first one is due, k_no_time = none runs
int64 due_time(int64 time);                            // a time as the callers of the kernel give it, on the clock of the console

// ---- interrupts.cpp

void interrupts_start();
void run_interrupts();                                 // calls the library for each chip that wants to be heard, until none does

// ---- memory.cpp

const dword k_program_tag = 0;                         // for ExAllocatePoolWithTag: the memory is for the program, not for a library

void memory_start(const s_console_memory *memory);
extern dword g_allocations_left;                       // after so many the memory is used up: for a test
extern dword g_locked_pages;                           // pages that are locked so that a chip can read them
void kernel_count_memory(dword *blocks, dword *bytes); // blocks of the pool that a library or a program has now
dword kernel_count_pages();                            // whole pages that were given out
void kernel_name_blocks(void (*tell)(const char *name, dword size));       // calls `tell` for each block that is in use, with its tag as a text
