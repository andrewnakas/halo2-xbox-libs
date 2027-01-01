// The programs of the runs. Each uses the network as a game does, by the public functions (network_functions.h), and notes what it sees; the test looks at these
// notes. native/xnet/tests/test_xnet.py has a run of the same name for most of them, which says what is on the cable around it; only `voices` is for the runs of
// the voice engine. In a run with two consoles both have the same program, and first() tells them apart.
//
//   programs.cpp           what they share, and the list of all. Begin there, with run_program
//   address_programs.cpp   a console looks for its address, and for names
//   datagram_programs.cpp  datagrams, all ways to wait for them, and the options of a socket
//   stream_programs.cpp    streams
//   channel_programs.cpp   protected channels between two consoles
//   online.cpp             those that need the made-up online service
//   leftovers.cpp          three programs for the few calls that no other one makes
//   trouble_programs.cpp   those that meet servers which refuse or say nothing, and calls that have to fail
//   calculations.cpp       the program that calls each function that only computes many times
//   cipher_examples.cpp    the program that tries the ciphers of the console
//   more_programs.cpp      the place for the programs of native/xonline, which has a file with the same name
#pragma once
#include "console.h"

// ---- programs.cpp, where a comment says what each does

// The addresses, all from the three networks that are set apart for examples (RFC 5737)
const dword k_first_console = ADDRESS(192, 0, 2, 1);
const dword k_second_console = ADDRESS(192, 0, 2, 2), k_far_console = ADDRESS(198, 51, 100, 2);         // the second one, and where it is behind a router
const dword k_router = ADDRESS(192, 0, 2, 254), k_far_router = ADDRESS(198, 51, 100, 254);
const dword k_name_server = ADDRESS(192, 0, 2, 53);

enum e_protection { _protected, _plain };    // whether a socket talks through channels, or to anybody

dword own_place();
dword other_place();
s_socket_address place(dword address, word port);
long result_of(const char *call, long result, long failure = SOCKET_ERROR);
s_settings fixed_address(dword address, dword router, dword name_server, dword second_name_server);
void start_with(const s_settings *settings, dword flags);
void start_here();
void start_network(byte flags);
void wait_for_address();
dword open_socket(long type, word port, e_protection protection);
void set_option(dword handle, long option, long value);
void send_text(dword handle, const char *text, dword address, word port);
long receive_text(dword handle, s_socket_address *from);

// ---- stream_programs.cpp, for a stream through a channel, too

const dword k_short_stream = 10000;          // bytes each way: they fit into the window at once
bool exchange(dword handle, dword bytes);
void end_stream(dword handle, bool close_first);
dword make_stream(e_protection protection, dword address, dword receive_size = 0);

// ---- the programs

// address_programs.cpp
void address();
void lease();
void lease_ends();
void names();
void ppp();
void ppp_offers();
void tested_address();
void informed();
void redirect();
// datagram_programs.cpp
void datagrams();
void router();
void broadcast();
void options();
void waits();
// stream_programs.cpp
void stream();
void stream_ended_by_first();
void long_stream();
void one_way_stream();
void connects_in_vain();
void cable();
// channel_programs.cpp
void secure();
void voices();
void secure_stream();
void split();
void many_packets();
void shut_down();
void match();
void back_again();
void probes();
void search();
// calculations.cpp
void calculations();
// cipher_examples.cpp
void cipher_examples();
// leftovers.cpp
void leftovers();
void rare_moments();
void lost_piece();
// trouble_programs.cpp
void address_from_a_server();
void lease_with_a_name();
void impossible_settings();
void impossible_leases();
void ppp_chosen();
void calls_too_early();
void network_without_memory();
void full_tables();
void probes_in_vain();
// online.cpp
void online();
void router_tests();
void online_probes();
void direct_server();
