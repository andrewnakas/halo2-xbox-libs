// The records that the network library (src/xnet) shares with those who use it: the title and the online library (src/xonline). Each stands only here, so
// that all have the same form of it, however long an address is. The functions that take them are in network_functions.h. The checks of their sizes stand at
// the end of xnet.h and of xonline_lib.h, because the number of declarations in front of a class counts (docs/STEERED.md, G).
#pragma once
#include "xl.h"
#include "network_values.h"
#include "cipher_sizes.h"
#include "overlapped.h"

// Addresses of machines and the ports beside them are in network order, the high byte first: 192.0.2.1 is 0x10200c0.

struct s_buffer { dword size; byte *data; };         // size in bytes, used on send and available on receive
struct s_socket_address { short family; word port; dword address; byte zero[8]; };   // family is AF_INET

// ---- timers

struct __single_inheritance c_stack;
struct s_timer;
typedef void (c_stack::*timer_callback)(s_timer *);

// calls back at `time`; kept in a list sorted by time
struct s_timer
{
	s_timer *next;                // null while the timer is off the list
	s_timer *previous;            // 0x4
	dword time;                   // 0x8: deadline in stack ticks of 200 ms, or k_never to stop the timer
	timer_callback callback;      // 0xc

	void initialize(timer_callback function)
	{
		time = k_never;
		next = 0;
		callback = function;
	}
};

struct s_event_timer : s_timer    // sets an event when it is due; the online library keeps these
{
	void *event;                  // 0x10
};

// ---- other machines

#pragma pack(push, 1)
struct s_mac { byte bytes[6]; };          // a hardware address
#pragma pack(pop)

struct s_console_address          // 0x24 bytes: how to reach another console
{
	dword address;                // in the network to which it is connected; 0 while it has none
	dword online_address;         // 0x4: under which the online service sees it; 0 without a logon
	word online_port;             // 0x8
	s_mac mac;                    // 0xa
	byte online_id[k_online_id_size];    // 0x10: by which the online service knows it
};

enum { k_lookup_address_count = 8 };
struct s_lookup_result            // the answer to a question to the name servers, see network_start_lookup; it fills itself
{
	dword status;                 // WSAEINPROGRESS, 0 or an error
	dword count;                  // 0x4: number of addresses on success, at most k_lookup_address_count
	dword addresses[k_lookup_address_count];    // 0x8
};

struct s_service_session          // what the online library has for a channel to the servers of a service, without the ticket
{
	byte private_number[k_exchange_size];    // for the key exchange
	byte public_number[k_exchange_size];    // 0x60
	byte key[k_key_size];         // 0xc0
	dword ticket_index;           // 0xd0: one ticket may be good for several services; they share a channel
	dword ticket_size;            // 0xd4: of the ticket and what goes with it when it is sent: the most that network_make_request writes
	dword user_bits;              // 0xd8: a byte for each user: guest number and other flags, 0x20 = here, upper two bits = place in the ticket
};

// ---- the state of the network

struct s_version                  // 0x190 bytes: what WSAStartup tells about the library (WSADATA)
{
	word version;                 // version requested, low byte first for the major number
	word highest_version;
	char description[257];        // 0x4
	char status[129];             // 0x105
	word max_sockets;             // 0x186: WSAStartup returns 0 here and in max_datagram
	word max_datagram;            // 0x188
	char *vendor;                 // 0x18c
};

struct s_ppp_offer;                                  // xnet.h
enum { k_most_routers = 4, k_most_name_servers = 4 };    // that a connection knows
#pragma pack(push, 2)
struct s_network_state            // 0x3a bytes: what the network library has found out
{
	dword link_state;             // what has happened in the search for an address: bits, see k_link_settled in xnet.h
	union { dword address; byte address_bytes[4]; };    // 0x4: of this console
	dword mask;                   // 0x8
	dword routers[k_most_routers];    // 0xc
	dword name_servers[k_most_name_servers];    // 0x1c
	dword offer_count;            // 0x2c: these two are for connections with PPP over Ethernet
	s_ppp_offer *offers;          // 0x30: belongs to the stack until address_reset or address_stop
	long port_is_wanted;          // 0x34: the router should be asked to pass a port on to this console
	word port;                    // 0x38: which one, as an ordinary number
};
#pragma pack(pop)
