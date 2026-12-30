// The programs that use the network as a game does, one for each run of the tests, and what they share: starting and stopping, and sockets.
//
//   programs.cpp       most of them, and the shared functions, where a comment says what each does
//   online.cpp         those that need the made-up online service
//   leftovers.cpp      a program for the few calls that no other one makes
//   calculations.cpp   the program that calls each function that only computes many times
//   cipher_examples.cpp   the program that tries the ciphers of the console
#pragma once
#include "console.h"

enum e_protection { _protected, _plain };    // whether a socket talks through channels, or to anybody

void start_network(byte flags);
void wait_for_address();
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
