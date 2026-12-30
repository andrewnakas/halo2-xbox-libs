// What every program may use.
#pragma once
#include "xl.h"

// ---- main.cpp: what the test gets to see

void note(const char *format, ...);                    // a line of text. %s text, %u and %d numbers, %x hexadecimal, %a an IP address
void note_bytes(const char *what, const void *data, dword size);          // the same for bytes, in hexadecimal digits
void stop_with(const char *why, dword value);          // the library has broken a rule: ends the console

// ---- programs.cpp

#define ADDRESS(a, b, c, d) ((dword)(a) | (dword)(b) << 8 | (dword)(c) << 16 | (dword)(d) << 24)    // in network order
void start_at(dword address, dword router, dword name_server, dword second_name_server, dword flags = 0);
void start_with_a_lease();                             // the same with an address that a DHCP server lends
void stop_network();
bool first();                                          // whether this is the first console of its run
