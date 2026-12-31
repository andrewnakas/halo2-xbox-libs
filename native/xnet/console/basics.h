// What every program may use. Those of native/xonline read this and not console.h, because the headers of the two libraries do not go together: both
// have a class c_client.
#pragma once
#include "xl.h"

// ---- main.cpp: what the test gets to see

void note(const char *format, ...);                    // a line of text. %s text, %u and %d numbers, %x hexadecimal, %a an IP address
void note_bytes(const char *what, const void *data, dword size);          // the same for bytes, in hexadecimal digits
void stop_with(const char *why, dword value);          // the library has broken a rule: ends the console

// ---- system.cpp

bool memory_is_refused();                              // asked for each piece of memory: whether this is the one that the test wants to be refused
bool disk_is_refused();                                // the same for each request to the hard disk
dword disk_delay();                                    // how much longer than usual the hard disk takes for a transfer, in milliseconds

// ---- programs.cpp

#define ADDRESS(a, b, c, d) ((dword)(a) | (dword)(b) << 8 | (dword)(c) << 16 | (dword)(d) << 24)    // in network order
void start_at(dword address, dword router, dword name_server, dword second_name_server, dword flags = 0);
void start_with_a_lease();                             // the same with an address that a DHCP server lends
void stop_network();
bool first();                                          // whether this is the first console of its run

struct s_program
{
	const char *name;             // of the run
	void (*function)();
};
extern const s_program g_more_programs[];              // those of native/xonline, with a row of zeros at the end

// Only the online library has files (native/xonline/console/disk.cpp). Both return false if the handle is not that of one.
bool close_file(void *handle);
bool transfer_file(void *handle, void *data, dword size, const int64 *offset, bool write, dword *moved);     // without an offset at the present place
