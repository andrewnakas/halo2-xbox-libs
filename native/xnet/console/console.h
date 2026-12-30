// The console of the tests: what the network library runs on. It has no real network and no real clock: the test (native/xnet/tests/world.py)
// moves the clock on, gives the console the packets that come in, and takes those that go out.
//
//   kernel.cpp         the clock, the interrupt level, deferred calls, timers, events, threads, and the memory
//   system.cpp         the other things that the library asks for: settings, disk, the state of the cable, a few functions of Win32
//   ciphers.cpp        digests, ciphers and the arithmetic of the key exchange
//   cable_driver.cpp   the driver in the place of the network chip: the end of the cable
//   made_up_chip.cpp   or a chip in software, for the library's own driver; registers_on_linux.cpp notices when that touches the registers
//   listen_and_accept.cpp   two calls of Windows Sockets that the game does not have
//   online_client.cpp  stands for the online library
//   programs.cpp       the programs that use the network as a game does, one for each run
//   online.cpp         those that need the made-up online service
//   leftovers.cpp      a program for the few calls that no other one makes
//   calculations.cpp   the program that calls each function that only computes many times
//   cipher_examples.cpp   the program that tries ciphers.cpp
//   main.cpp           takes the orders of the test and gives the answers
//
// The same files are built a second time around the original library, for the emulator (native/xnet/tests/original_console.py). So they use
// nothing of the system but in main.cpp.
#pragma once
#include "xnet.h"

struct s_console_setup            // what the test says about a console when it switches it on; setup_record in native_console.py makes it
{
	char run[32];                 // which program runs, see programs.cpp
	int64 date;                   // KeQuerySystemTime at the start
	dword role;                   // which of the consoles of this run it is, from 0 on
	dword first_tick;             // KeTickCount at the start, in milliseconds
	dword noise;                  // makes the random numbers of this console different from those of others
	word cable;                   // 1 = the cable is connected
	word chip;                    // 1 = the library drives a chip itself, 0 = it has the driver of cable_driver.cpp
	byte mac[6];                  // its hardware address
	word pad_3e;
};
CHECK_SIZE(s_console_setup, 0x40);

// ---- main.cpp

void note(const char *format, ...);                    // a line of text for the test. %s text, %u and %d numbers, %x hexadecimal, %a an IP address
void stop_with(const char *why, dword value);          // the library has broken a rule: ends the console
void frame_goes_out(const void *data, dword size);     // a packet leaves on the cable
#define k_most_from_test 64
long take_from_test(void *to);                         // the next piece that the test has given to the program, up to k_most_from_test bytes; returns its
                                                       // size, -1 = there is none

// ---- kernel.cpp

const int64 k_no_time = 0x7fffffffffffffffLL;
const dword k_100ns_per_millisecond = 10000;

void kernel_start(const s_console_setup *setup);
void kernel_run(int64 until);                          // moves the clock on and does all that is due up to then
int64 kernel_next_time();                              // when the next thing is due, k_no_time = never
int64 kernel_time();                                   // since the console was switched on, in units of 100 ns
void kernel_start_thread(void (*function)(void *), void *parameter);
HANDLE kernel_make_event(EVENT_TYPE type);             // for CreateEvent of a program. Close it with NtClose
void kernel_count_memory(dword *blocks, dword *bytes); // what is in use now
void kernel_name_blocks();                             // a note for each block that is in use
extern byte g_interrupt_level;                         // PASSIVE_LEVEL, DISPATCH_LEVEL, or in an interrupt that of the chip

// ---- system.cpp

extern s_console_setup g_setup;
void system_start();
void cable_changes(long connected);
bool cable_is_in();
void frame_comes_in(const void *data, dword size);     // to the driver or to the chip

// ---- cable_driver.cpp

const dword k_bits_per_100ns = 10;                     // 100 megabits a second
s_driver *cable_driver();
void cable_driver_receives(const void *data, dword size);

// ---- made_up_chip.cpp and registers_on_linux.cpp

enum { k_chip_register_count = 0x400 / sizeof(dword) };
void chip_works();
int64 chip_next_time();                                // when it has something to do by itself, k_no_time = never
void chip_receives(const void *data, dword size);
void chip_cable_changes();
bool watch_registers();

// ---- listen_and_accept.cpp

long stream_listen(dword handle, byte most);
dword stream_accept(dword handle, s_socket_address *address);

// ---- programs.cpp and online_client.cpp

#define ADDRESS(a, b, c, d) ((dword)(a) | (dword)(b) << 8 | (dword)(c) << 16 | (dword)(d) << 24)    // in network order
const dword k_first_server = ADDRESS(203, 0, 113, 11);
const dword k_second_server = ADDRESS(203, 0, 113, 12);
extern c_client &g_client;
void run_program(void *);
