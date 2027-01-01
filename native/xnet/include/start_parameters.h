// The parameters with which the programs of the tests start the network: how long it waits, how often it tries, how much memory it takes. xnet.h
// explains each and gives its unit. A program may set them all when it calls XNetStartup, and where it gives 0 the default of the library counts.
//
// These values are a choice of ours. Where the public description of a protocol recommends one, that is taken, and its number stands beside it.
#pragma once
#include "xnet.h"

static const s_parameters k_start_parameters =
{
	sizeof(s_parameters),
	0,                 // flags
	// memory
	16,                // heap_pages
	16,                // max_receives
	8,                 // max_reassemblies
	16,                // reassembly_units
	32,                // max_sockets
	16,                // receive_kilobytes
	16,                // send_kilobytes
	8,                 // max_security_keys
	16,                // max_channels
	32,                // probe_data_size
	16,                // max_sends
	// neighbors on the local network, and IP
	3,                 // ask_tries
	1,                 // ask_seconds: RFC 1122 allows one question a second
	5,                 // neighbor_minutes
	1,                 // silent_minutes
	60,                // reassembly_seconds: RFC 1122
	0,                 // service_type
	64,                // time_to_live: RFC 1700
	// the address, from a DHCP server
	2,                 // lease_attempts
	4,                 // offer_tries
	2,                 // reboot_tries
	4,                 // request_tries
	3,                 // inform_tries
	4,                 // lease_seconds: RFC 2131, for the first repetition
	1,                 // unused_1e: nothing uses it, and 0 would ask for the default
	60,                // renew_seconds: RFC 2131
	2,                 // min_lease_minutes
	30,                // max_lease_days
	1,                 // min_saved_hours
	7,                 // max_saved_days
	10,                // decline_seconds: RFC 2131
	// the address, by PPP
	2,                 // ppp_attempts
	4,                 // max_ppp_offers
	5,                 // ppp_find_tries
	4,                 // ppp_session_tries
	10,                // ppp_option_tries: RFC 1661
	3,                 // ppp_seconds: RFC 1661
	30,                // ppp_echo_seconds
	10,                // ppp_lost_time
	// an address of our own
	10,                // guess_attempts: RFC 3927
	3,                 // guess_tries: RFC 3927
	5,                 // guess_time: RFC 3927
	10,                // check_time: RFC 3927
	1,                 // unused_31: nothing uses it, and 0 would ask for the default
	// streams
	63,                // max_send_kilobytes: the most that a window can say
	63,                // max_receive_kilobytes
	30,                // wait_seconds
	30,                // start_seconds
	30,                // linger_seconds
	4,                 // repeat_tries
	3,                 // first_repeat_seconds: RFC 2988
	1,                 // min_repeat_seconds: RFC 2988
	16,                // max_repeat_seconds
	5,                 // min_wait_seconds
	// channels, and the names of a name server
	10,                // connect_tries
	1,                 // connect_seconds
	5,                 // server_tries
	2,                 // server_seconds
	3,                 // lookup_tries
	3,                 // lookup_seconds
	5,                 // scan_seconds
	15,                // keep_alive_seconds
	6,                 // lost_time
	// probes
	4,                 // max_replies
	1,                 // unused_46: nothing uses it, and 0 would ask for the default
	64,                // listen_kilobits
	1,                 // reply_seconds
	128,               // probe_kilobits
	2,                 // invite_seconds
	4,                 // invite_tries
	1,                 // probe_seconds
	4,                 // probe_tries
	1,                 // unused_4e: nothing uses it, and 0 would ask for the default
	4,                 // data_tries
};
