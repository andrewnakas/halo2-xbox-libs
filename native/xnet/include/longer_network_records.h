// The records of the network library that are longer with 64 bits, because they keep whole addresses: for longer_records.h of this library and of those that
// use it. These may be so, since only the library and its program read them, and both are built with the same headers. At any other record that grows,
// layout_checks.h stops the compiler: the chip, the disk or the other side of the cable may read it, and then its addresses have to keep 32 bits
// (include/short_addresses.h). If none of these does, it belongs in this list.
#pragma once

template <class t_record> struct s_longer { enum { yes = 0 }; };
#define LONGER(record) struct record; template <> struct s_longer<record> { enum { yes = 1 }; }
#define IS_LONGER(type) s_longer<type>::yes

// packets, and what waits for them
LONGER(s_packet);
LONGER(s_stream_packet);
LONGER(s_short_packet);
LONGER(s_owned_packet);
LONGER(s_packet_list);
LONGER(s_reassembly);
LONGER(s_neighbor);
LONGER(s_route);
LONGER(s_capture);
// sockets
LONGER(s_socket);
LONGER(s_received);
LONGER(s_segment);
LONGER(s_request);
LONGER(s_receive_request);
LONGER(s_send_request);
LONGER(s_select_entry);
// channels, names and probes
LONGER(s_security_key);
LONGER(s_channel);
LONGER(s_challenge);
LONGER(s_user);
LONGER(s_lookup);
LONGER(s_probe_target);
LONGER(s_probe_set);
LONGER(s_reply);
LONGER(s_listener);
// what the program and the library share
LONGER(s_overlapped);
LONGER(s_buffer);
LONGER(s_quality);
LONGER(s_probe_results);
LONGER(s_ppp_offer);
LONGER(s_ppp_offers);
LONGER(s_network_state);
LONGER(s_version);
// the stack itself, and its driver
LONGER(c_stack);
LONGER(s_start);
LONGER(s_noise);
LONGER(s_timer);
LONGER(s_event_timer);
LONGER(s_driver);
LONGER(s_adapter);
// what the console of a port has in place of the header of the program and of the kernel's block for the processor
LONGER(s_tls_directory);
LONGER(s_executable);
LONGER(s_debug_monitor);
LONGER(s_processor);
