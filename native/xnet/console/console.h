// The console of the tests: what the network library runs on. It has no real network and no real clock: the test (native/xnet/tests/world.py)
// moves the clock on, gives the console the packets that come in, and takes those that go out.
//
//   basics.h           what every program may use
//   system.cpp         what the library asks for besides the kernel of native/console: settings, disk, a few functions of Win32
//   devices.cpp        the memory, the cable, and which chip there is: what the kernel wants to know of a console
//   ciphers.cpp        digests, ciphers and the arithmetic of the key exchange
//   cable_driver.cpp   the driver in the place of the network chip: the end of the cable
//   made_up_chip.cpp   or a chip in software, for the library's own driver
//   listen_and_accept.cpp   two calls of Windows Sockets that the game does not have
//   online_client.cpp  stands for the online library
//   main.cpp           takes the orders of the test and gives the answers
//   notes.cpp          texts for the test
//   kept_memory.cpp    what the libraries have in their memory, for the test
//
// The programs that run on it are in native/xnet/programs.
// The same files are built a second time around the original library, for the emulator (native/xnet/tests/original_console.py). So they use
// nothing of the system but in main.cpp.
#pragma once
#include "xnet.h"
#include "basics.h"
#include "kernel.h"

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
	dword memory_refused;         // the online library gets no memory the time with this number, 0 = it always gets some
	dword disk_delay;             // so many milliseconds longer than usual the hard disk takes for a transfer
	dword disk_refused;           // the hard disk of the online library refuses the request with this number, 0 = none
	dword pad_4c;
};
CHECK_SIZE(s_console_setup, 0x50);

// ---- main.cpp

void frame_goes_out(const void *data, dword size);     // a packet leaves on the cable
#define k_most_from_test 64
long take_from_test(void *to);                         // the next piece that the test has given to the program, up to k_most_from_test bytes; returns its
                                                       // size, -1 = there is none
void tell(char kind, const void *data, dword size);    // an entry for the test, see there

// ---- kept_memory.cpp

void keep_memory_in_sight(const void *pool);           // from now on the test hears of each change in the blocks of this pool
void tell_kept_memory();                               // of all since the last time

// ---- system.cpp

extern s_console_setup g_setup;
extern s_processor g_processor;                        // the record of the processor, which has the driver of the network
extern s_executable g_executable;                      // the header of the program, with its title, version and region
void system_start(const s_console_setup *setup);        // switches the console on

// ---- devices.cpp

void devices_start(const s_console_setup *setup);       // the memory, the clock, and the chip or the driver
void cable_changes(long connected);
bool cable_is_in();
void frame_comes_in(const void *data, dword size);     // to the driver or to the chip

// ---- ciphers.cpp

enum { k_des, k_triple_des };                          // how the kernel numbers its ciphers

// ---- cable_driver.cpp

const dword k_bits_per_100ns = 10;                     // 100 megabits a second
s_driver *cable_driver();
void cable_driver_receives(const void *data, dword size);
// What the library tells a driver that asks for the addresses of the console. Returns false if there is a chip instead of the driver.
bool cable_driver_asks_address(dword *state, dword *address, s_mac *mac);

// ---- made_up_chip.cpp

enum { k_chip_register_count = 0x400 / sizeof(dword) };
bool network_chip_start();                             // puts the registers at their address; false if something else is there
void network_chip_receives(const void *data, dword size);
void network_chip_cable_changes();
void network_chip_work();
int64 network_chip_next_time();
dword network_chip_interrupt();
dword network_chip_read(dword address);
void network_chip_written(dword address, dword value);

// ---- listen_and_accept.cpp

long stream_listen(dword handle, byte most);
dword stream_accept(dword handle, s_socket_address *address);

// ---- programs.cpp and online_client.cpp

const dword k_first_server = ADDRESS(203, 0, 113, 11);
const dword k_second_server = ADDRESS(203, 0, 113, 12);
extern c_client *g_client_object;                      // the object that the network library asks for tickets
#define g_client (*g_client_object)
void run_program(void *);
