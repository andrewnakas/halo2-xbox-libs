// What the files with programs share: starting and stopping, and sockets. The functions are in programs.cpp, where a comment says what each does.
#pragma once
#include "console.h"

enum e_protection { _protected, _plain };    // whether a socket talks through channels, or to anybody

void start_network(byte flags);
void start_at(dword address, dword router, dword name_server, dword second_name_server, dword flags = 0);
void wait_for_address();
void stop_network();
dword open_socket(long type, word port, e_protection protection);
void set_option(dword handle, long option, long value);
void send_text(dword handle, const char *text, dword address, word port);
long receive_text(dword handle, s_socket_address *from);

// calculations.cpp
void calculations();
// cipher_examples.cpp
void cipher_examples();
// leftovers.cpp
void leftovers();
// online.cpp
void online();
void online_probes();
void direct_server();
