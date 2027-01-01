// XNet, the network stack: one object (c_stack) with everything from the network chip up to the sockets of the program.
// Used by the C++ files of src/xnet. Begin with c_stack in the last third of this file: first the fields, then the functions, sorted by source
// file. The comment above s_packet shows how a protected packet is built. What the words mean:
//   channel          a protected connection to another console or to a server of the online service. Every packet in it is signed, and all
//                    of its data is encrypted but for the part that the program itself wants to be readable. The program and the sockets
//                    know the other side only by a made-up address, 0.n.n.i: i is the place of the channel in the table, n.n a running
//                    number.
//   key              two consoles can open a channel if both have been given the same key. A key has an id of 8 bytes.
//   digest           a short number that is worked out from data (SHA-1, MD5): other data has another one. If a key goes into it, too (HMAC), it
//                    is a signature, since only somebody with the key can make it.
//   nonce            a random number that a side makes for one new channel. The keys of the channel come from it, so that an old recorded
//                    message is of no use for a new one.
//   vector           the start value of the cipher: it is mixed with the first block, so that equal data does not look equal.
//   ticket           what proves to a server who we are. The online library (src/xonline) gets and keeps the tickets.
//   stream           a connection by TCP; its bytes are numbered. A confirmation (an ACK) gives the next number that the side which sends it
//                    expects, so everything in front of that has arrived. The window tells how many more bytes that side can take.
//   probe            a small packet that is sent to measure the way to another console or a server.
//   network order    the high byte first, as numbers are in packets. Addresses are always kept that way: 127.0.0.1 is 0x100007f.
//   lease            an address that a DHCP server lends to this console for a limited time.
//   tick             200 ms, the unit of c_stack::time and of all timers (s_timer). Where a time has another unit, its comment says so.
#pragma once
#include "xl.h"
#include "short_addresses.h"
#include <xboxkrnl/xboxkrnl.h>
#include "win32_values.h"
#include "cipher_sizes.h"
#include "network_values.h"
#include "network_records.h"

// ---- numbers with a meaning

// error codes of Windows Sockets (public names)
#define WSA_IO_INCOMPLETE      996
#define WSA_IO_PENDING         997
#define WSAEACCES              10013
#define WSAEFAULT              10014
#define WSAEINVAL              10022
#define WSAEALREADY            10037
#define WSAENOTSOCK            10038
#define WSAEMSGSIZE            10040
#define WSAENOPROTOOPT         10042
#define WSAEPROTONOSUPPORT     10043
#define WSAESOCKTNOSUPPORT     10044
#define WSAEAFNOSUPPORT        10047
#define WSAEADDRINUSE          10048
#define WSAEISCONN             10056
#define WSAENOTCONN            10057
#define WSAESHUTDOWN           10058
#define WSAECONNREFUSED        10061
#define WSAEHOSTUNREACH        10065
#define WSANOTINITIALISED      10093
#define WSAENOMORE             10102
#define WSAECANCELLED          10103
#define WSASYSCALLFAILURE      10107
#define WSAHOST_NOT_FOUND      11001

// Turns an error code into a status: inside the stack 0 or more is good, below 0 is bad.
#define NET_ERROR(code) ((long)(0x80070000 | (code)))
#define k_status_pending ((dword)NET_ERROR(WSA_IO_PENDING))

// Give times in ticks. Milliseconds are rounded down.
#define SECONDS(n) ((n) * 5)
#define MILLISECONDS(n) (SECONDS(n) / 1000)
#define FIFTHS_OF_SECOND(n) (SECONDS(n) / 5)        // the same number, since a tick is a fifth of a second
#define MINUTES(n) ((n) * 300)
// other times
#define k_minute 60                   // in seconds, as the next two
#define k_hour 3600
#define k_day 86400
#define k_system_time_second 10000000  // of KeQuerySystemTime
#define k_second_microseconds 1000000
#define LEASE_RENEW_TIME(time) ((time) / 2)         // when a lease is to be renewed, and when any server may do it: after this part of its time:
#define LEASE_REBIND_TIME(time) ((time) * 7 / 8)    // the usual values of RFC 2131
#define MILLISECONDS_FROM_NOW(n) ((n) * -10000)     // a waiting time for the kernel: in units of 100 ns, below 0 for "from now on"
enum
{
	k_tick_milliseconds = 200,
	k_first_time = 0x69780,       // c_stack::time begins with one day, so that no time in the past is below 0
};

enum
{
	k_channel_data_limit = 0x518,     // the most data in one packet of a channel
	k_datagram_data_limit = 0x554,    // in a datagram that goes through no channel; in a protected one to everybody with its s_title
	k_default_segment_size = 0x200,   // of a stream, if the other side tells none
	k_least_segment_size = 0x58,      // smaller ones are not believed
	k_same_confirmations_limit = 4,   // this many in a row mean that a packet was lost
};

enum                              // result of XNetGetTitleXnAddr
{
	k_own_no_address = 1,         // there is no stack
	k_own_other = 2,              // no address, or one that we have chosen
	k_own_fixed = 4,              // from the settings
	k_own_dhcp = 8,
	k_own_ppp = 0x10,
	k_own_router = 0x20,          // a router is known
	k_own_name_servers = 0x40,    // a name server is known
	k_own_online = 0x80,          // the server of the logon has told how it sees us
	k_own_failed = 0x8000,        // the search for an address ended with an error
};

enum                              // result of XNetGetConnectStatus
{
	k_connect_state_new = 0,
	k_connect_state_connecting = 1,
	k_connect_state_open = 2,
	k_connect_state_none = 3,     // closed, or unknown
};

// a flag of XNetQosLookup, for servers: each packet of every second try, a pair or a single one, is 1 KB larger, and there is a first
// result when half of the wanted ones have come back
enum { k_probe_large_packets = 0x80000000 };

// addresses and ports, in network order
#define k_address_everybody 0xffffffff    // 255.255.255.255
#define k_address_loopback  0x100007f     // 127.0.0.1
#define k_address_no_ip     0x1000000     // 0.0.0.1: in the packets of consoles on one network, which need no real address
#define k_mask_one_address  0xffffffff    // a mask that leaves only one address
enum { k_loopback_network = 127 };        // the first number of all addresses that stand for this console; only 127.0.0.1 is in use
enum                              // types in the Ethernet header, in network order
{
	k_ethernet_ip = 8,                    // 0x0800
	k_ethernet_arp = 0x608,               // 0x0806
	k_ethernet_pppoe_discovery = 0x6388,  // 0x8863: search for a PPP server
	k_ethernet_pppoe_session = 0x6488,    // 0x8864
	k_ethernet_pppoe_discovery_2 = 0x123c,    // 0x3c12: some servers use these two in place of the official numbers
	k_ethernet_pppoe_session_2 = 0x133c,  // 0x3c13
};
#define NETWORK_ORDER(value) ((word)((value) << 8 | (value) >> 8))    // a constant of 16 bits, turned by the compiler
#define k_dhcp_server_port     NETWORK_ORDER(67)
#define k_dhcp_client_port     NETWORK_ORDER(68)
#define k_dns_port             NETWORK_ORDER(53)
#define k_lookup_port          NETWORK_ORDER(1256)    // our own port for questions to name servers
enum
{
	k_channel_port = 0x20c,       // 3074: protected packets come in here, and also at c_stack::port if a router passes another one on to us
	k_first_free_port = 0x400,    // these two in the machine's own order: the ports for sockets that do not ask for one
	k_last_free_port = 0x4e7,
	k_free_port_count = k_last_free_port - k_first_free_port + 1,
};

enum                              // c_stack::flags: how far the start and the stop have come
{
	k_stack_base_started = 0x20,
	k_stack_timer_made = 0x40,
	k_stack_heap_made = 0x80,
	k_stack_ticks_stopped = 0x100,
	k_stack_base_stopped = 0x200,
	k_stack_chip_started = 0x400,
	k_stack_chip_running = 0x800,         // and the system tells us when it shuts down
	k_stack_receiving = 0x1000,           // packets that come in are looked at
	k_stack_chip_halted = 0x2000,
	k_stack_chip_stopped = 0x4000,
	k_stack_output_started = 0x8000,
	k_stack_output_halted = 0x40000,
	k_stack_output_stopped = 0x80000,
	k_stack_security_started = 0x100000,
	k_stack_disconnected = 0x800000,
	k_stack_security_stopped = 0x1000000,
	k_stack_sockets_started = 0x2000000,
	k_stack_sockets_stopped = 0x20000000,
	k_stack_cable_at_start = 0x80000000,  // the cable was connected at the start
};

// calls and options of Windows Sockets (public names)
#define STATUS_BIOS_FAILED_TO_CONNECT_INTERRUPT 0xc000016e
#define SO_ACCEPTCONN          2
#define SO_REUSEADDR           4
#define SO_EXCLUSIVEADDRUSE    (~SO_REUSEADDR)
#define SO_BROADCAST           0x20
#define SO_LINGER              0x80
#define SO_DONTLINGER          (~SO_LINGER)
#define SO_SNDBUF              0x1001
#define SO_RCVBUF              0x1002
#define SO_SNDTIMEO            0x1005
#define SO_RCVTIMEO            0x1006
#define SO_TYPE                0x1008
#define TCP_NODELAY            1
#define FIONREAD               0x4004667f
#define MSG_PARTIAL            0x8000
#define FD_SETSIZE             64
#define INADDR_NONE            0xffffffff      // inet_addr: this is no address

enum                              // protocols in the IP header
{
	k_protocol_icmp = 1,
	k_protocol_tcp = 6,
	k_protocol_udp = 17,
	k_protocol_split = 0xfe,      // never in a header, only for the call `socket`: UDP with a part that is not encrypted
};

enum                              // s_socket::flags
{
	k_socket_pooled = 1,                  // the memory comes from the stack's own heap
	k_socket_stream = 2,
	k_socket_split = 4,                   // a datagram begins with the size of its encrypted part, unless one comes in that is not split
	k_socket_send_closed = 8,
	k_socket_receive_closed = 0x10,
	k_socket_bound = 0x20,
	k_socket_connected = 0x40,
	k_socket_may_connect_again = 0x80,    // a connect has failed
	k_socket_connect_reported = 0x100,    // k_event_connected was given to the program already
	k_socket_window_closed = 0x200,       // the next packet does not fit into the windows, and nothing is under way: tries again from time to time
	k_socket_recovering = 0x400,          // a lost packet was repeated early
	k_event_readable = 0x800,             // these six: the events that somebody waits for
	k_event_writable = 0x1000,
	k_event_child = 0x2000,               // a listening socket has a new connection
	k_event_connected = 0x4000,
	k_event_finished = 0x8000,            // the other side has nothing more to send
	k_event_failed = 0x10000,
	k_events = 0x1f800,
	k_socket_broadcast = 0x20000,         // options of setsockopt and ioctlsocket
	k_socket_non_blocking = 0x40000,
	k_socket_reuse = 0x80000,
	k_socket_exclusive = 0x100000,
	k_socket_no_delay = 0x200000,
	k_socket_options = 0x3e0000,
	k_socket_held = 0x400000,             // the program has its handle, or a function still uses it: its memory must stay
	k_socket_gone = 0x800000,             // closed; only the memory is left
	k_socket_ending = 0x1000000,          // closed by the program, but the connection still has to end properly
	k_socket_plain = 0x2000000,           // may talk without protection, see k_option_plain in network_values.h
};

enum                              // s_socket::state of a stream: the states of RFC 793
{
	k_state_closed = 0,
	k_state_listen = 1,
	k_state_syn_sent = 2,
	k_state_syn_received = 3,
	k_state_established = 4,      // from here on the connection is established, or was
	k_state_fin_wait_1 = 5,       // we have closed; our FIN is not confirmed yet
	k_state_fin_wait_2 = 6,       // it is confirmed, the other side still sends
	k_state_closing = 7,          // from here on the other side has closed; here we have, too
	k_state_time_wait = 8,        // both have closed: waits for late packets
	k_state_close_wait = 9,       // only the other side has closed
	k_state_last_ack = 10,        // after that we have closed, too; our FIN is not confirmed yet
};
enum { k_confirm_now = 0x20000 };         // added to s_socket::unconfirmed: the confirmation cannot wait for more data

enum                              // s_tcp_fields::flags
{
	k_tcp_fin = 1,                // nothing more will come
	k_tcp_syn = 2,                // begins a connection
	k_tcp_rst = 4,                // breaks it
	k_tcp_psh = 8,                // the end of what the program has sent at once
	k_tcp_ack = 0x10,             // `acknowledge` counts: up to there everything has arrived
	k_tcp_urg = 0x20,
};
enum                              // options of the TCP header
{
	k_tcp_option_end = 0,
	k_tcp_option_none = 1,        // one byte that means nothing
	k_tcp_option_segment_size = 2,    // the most data that the sender wants to get in one packet
	k_segment_size_option_size = 4,   // kind, size of the option, and the number in two bytes
};
enum { k_tcp_max_window = 0xffff };       // the 16 bits of s_tcp_fields::window cannot tell more
#define k_received_header_size OFFSET_OF(s_received, data)    // also of s_segment: what is in front of the data
#define k_packet_header_size OFFSET_OF(s_packet, link)        // the part that every packet has
#define k_datagram_socket_size OFFSET_OF(s_socket, parent)    // a socket for datagrams has only the first part of s_socket

enum                              // s_socket::signature
{
	k_signature_free = 0x2b434f53,        // "SOC+"
	k_signature_in_use = 0x2a434f53,      // "SOC*": a call works with it
	k_signature_closed = 0x2d636f73,      // "soc-"
};

enum                              // s_packet::flags
{
	k_packet_type = 7,                    // these bits hold the type:
	k_packet_other = 0,                   // no IP packet
	k_packet_ip = 1,
	k_packet_tcp = 2,
	k_packet_udp = 3,
	k_packet_message = 4,                 // from here on protected: a message of the stack itself
	k_packet_secure_tcp = 5,
	k_packet_secure_udp = 6,
	k_packet_secure_split = 7,            // UDP with a clear part, which is signed but not encrypted
	k_packet_allocated = 8,
	k_packet_has_size = 0x80,             // a byte in front of the trailer tells the size of the secret part
	k_packet_layout = 0x3fff7,            // all that tells how a protected packet is built: the type, k_packet_has_size, and what the macros
	                                      // below read, but not PACKET_OPTIONS_SIZE
	k_packet_from_heap = 0x40000,         // the memory comes from the stack's own heap
	k_packet_ppp = 0x80000,               // goes through the PPP connection: 8 bytes more in front
	k_packet_options = 0xf00000,          // see PACKET_OPTIONS_SIZE
	k_packet_broadcast = 0x1000000,       // came in for everybody
	k_packet_loopback = 0x2000000,        // comes from this console itself
	k_packet_has_ethernet = 0x4000000,    // the Ethernet header is filled in already
	k_packet_first = 0x8000000,           // goes in front of all others
	k_packet_plain = 0x10000000,          // may go out without protection
	k_packet_two_blocks = 0x20000000,     // takes two blocks of the chip
	k_packet_too_much = 0x80000000,       // more than the send rate allows: to be dropped
};

enum                              // the low 5 bits of the code in a protected packet; the high 3 are the size of the padding
{
	k_code_message = 0,
	k_code_tcp = 1,               // plus the bytes for each port, as in the next ones
	k_code_udp = 4,
	k_code_split = 7,             // with a clear part and a secret one
	k_code_split_clear = 10,      // the secret part is empty
	k_code_split_secret = 13,     // the clear part is empty
	k_code_last = 15,             // the one above with two bytes for each port; no code is larger
	k_code_type_bits = 0x1f,
	k_code_padding_shift = 5,
};
// The ports of a protected packet are packed: none are sent if both are 1000, one byte for each if both are 1000 to 1255, else two bytes.
enum { k_short_port = 1000 };

#define PACKET_PADDING(flags) (((flags) >> 4) & 7)              // bytes that fill the secret part up to a multiple of 8
#define PACKET_SECRET_SIZE(flags) (((flags) >> 5) & 0x7f8)      // size of the secret part, which is encrypted
#define PACKET_PORT_SIZE(flags) (((flags) >> 16) & 3)           // bytes for each port, see port_size
#define PACKET_OPTIONS_SIZE(flags) (((flags) >> 18) & 0x3c)     // size of the options in the IP header
#define PACKET_SET_PADDING(size) ((size) << 4)                  // the other way round, as the next ones: puts a size into the flags
#define PACKET_SET_SECRET_SIZE(size) (((size) & ~7) << 5)
#define PACKET_SET_SECRET_BLOCKS(blocks) ((blocks) << 8)        // the same size, counted in blocks of the cipher
#define PACKET_SET_PORT_SIZE(size) ((size) << 16)
#define PACKET_SET_OPTIONS_SIZE(size) (((size) & ~3) << 18)

// Stores `value` if *destination is `comparand`. Returns what *destination was before, in both cases.
inline dword compare_exchange(volatile dword *destination, dword value, dword comparand)
{
	__asm
	{
		mov eax, comparand
		mov ecx, destination
		mov edx, value
		cmpxchg [ecx], edx
	}
}

#define OFFSET_OF(type, member) ((dword)&((type *)0)->member)
// Gives the structure around one of its members, to which `pointer` leads.
#define AROUND(type, member, pointer) ((type *)((byte *)(pointer) - OFFSET_OF(type, member)))

// Gives 1 if the flag is set, else 0.
#define HAS_FLAG(flags, flag) (((flags) / (flag)) & 1)

// Marks a free socket as in use. Returns what the signature was.
inline dword acquire_signature(dword *signature)
{
	__asm
	{
		mov eax, k_signature_free
		mov ecx, signature
		mov edx, k_signature_in_use
		cmpxchg [ecx], edx
	}
}

// For work that must not be disturbed: raise() remembers the interrupt level of the processor and lifts it to dispatch level, lower() goes
// back to it. At dispatch level no other thread runs, and the kernel makes no deferred procedure calls. In such calls the stack does all that
// no program has asked for: the ticks, and the work after an interrupt of the chip. The interrupts themselves still come.
struct s_irql
{
	KIRQL value;
	void raise() { value = KeRaiseIrqlToDpcLevel(); }
	void lower() { KfLowerIrql(value); }
};

// Lists in a ring, with a head of the same type. Macros, because the original reaches a link inside a structure through the structure, not through a
// pointer to the link.
#define LINK_INITIALIZE(head) ((head)->Flink = (head)->Blink = (head))
#define LINK_REMOVE(entry) \
	{ \
		LIST_ENTRY *next_ = (entry)->Flink; \
		LIST_ENTRY *previous_ = (entry)->Blink; \
		previous_->Flink = next_; \
		next_->Blink = previous_; \
	}
// Does the same, and notes that the entry is in no list.
#define LINK_TAKE_OUT(entry) \
	{ \
		LINK_REMOVE(entry); \
		(entry)->Flink = 0; \
	}
#define LINK_INSERT_FIRST(head, entry) \
	{ \
		LIST_ENTRY *head_ = (head); \
		LIST_ENTRY *next_ = head_->Flink; \
		(entry)->Flink = next_; \
		(entry)->Blink = head_; \
		next_->Blink = (entry); \
		head_->Flink = (entry); \
	}
// Puts an entry into the middle of a list, after `before`. Does the same as LINK_INSERT_FIRST, but it reads the next link twice, as in the
// original.
#define LINK_INSERT_AFTER(before, entry) \
	{ \
		(entry)->Flink = (before)->Flink; \
		(entry)->Blink = (before); \
		(before)->Flink->Blink = (entry); \
		(before)->Flink = (entry); \
	}
#define LINK_INSERT_LAST(head, entry) \
	{ \
		LIST_ENTRY *head_ = (head); \
		LIST_ENTRY *previous_ = head_->Blink; \
		(entry)->Flink = head_; \
		(entry)->Blink = previous_; \
		previous_->Flink = (entry); \
		head_->Blink = (entry); \
	}

struct s_block8 { dword low, high; };     // 8 bytes: an id, a random number, a time or a block of the cipher

struct s_fd_set { dword count; dword sockets[FD_SETSIZE]; };   // select and __WSAFDIsSet read only the low 16 bits of count

struct s_request                  // the start of the next two: a call that may have to wait, for data or for room
{
	KEVENT *event;                // is set at the end: that of the caller's s_overlapped or, if the call itself waits, that of the socket
	s_overlapped *overlapped;     // 0x4: gets the result: the caller's or, if the call itself waits, one of its own; else 0
};

struct s_receive_request          // 0x1c bytes
{
	KEVENT *event;
	s_overlapped *overlapped;     // 0x4
	dword flags;                  // 0x8: caller flags. An immediate stream read keeps them. A datagram sets 0 or MSG_PARTIAL
	dword *bytes;                 // 0xc: gets the number of bytes
	byte *data;                   // 0x10: where the next bytes go
	dword size;                   // 0x14: bytes still available. A stream can set this to 0 to end the read early
	s_socket_address *address;           // 0x18: gets the address of the sender, or 0
};

struct s_send_request             // 0x18 bytes
{
	KEVENT *event;                // kernel event for an overlapped send, taken from the caller's handle
	s_overlapped *overlapped;     // 0x4
	s_buffer *buffers;            // 0x8
	dword buffer_count;           // 0xc
	dword size;                   // 0x10: total bytes requested, then bytes accepted on success
	s_socket_address *address;           // 0x14: where to, or 0 for the address of the socket
};

struct s_settings;
struct s_packet;
typedef void (c_stack::*packet_callback)(s_packet *);

struct s_port
{
	word value;                   // network byte order
	s_port() {}
	s_port(word port) : value(port) {}
};

struct s_socket;
struct s_segment;
struct s_route;

// A protected packet, after its Ethernet and IP headers:
//   UDP header
//   index            the address of the channel at the receiver, 0 for a packet to everybody. The first byte, which is 0 in every such
//                    address, holds a code for the type (k_code_...) and the size of the padding instead. All four bytes are 0 for a
//                    message outside of a channel
//   secret part      encrypted, padded to a multiple of 8 bytes. The padding is zeros, and at its end as much of the fields as there is room
//                    for: the ports, and for TCP the 12 bytes of its header from the sequence number up to the checksum, which does not go
//                    with them
//   rest of fields   what did not fit into the padding, readable for everybody, as all that follows
//   clear part       only in packets of the type k_packet_secure_split
//   size             one byte, the size of the secret part in units of 8 bytes; only if there are both a secret and a clear part
//   s_trailer        the lower half of the packet's number, and the digest
struct s_packet                   // the header of every packet buffer
{
	byte *data;                   // 0x0: start of the current protocol header, advanced as outer headers come off
	word size;                    // 0x4: bytes from data on, excluding any headers before it
	word sequence_high;           // 0x6: of its number in the channel; the trailer has the lower half
	dword flags;                  // 0x8: k_packet_...
	s_packet *next;               // 0xc
	packet_callback release;      // 0x10: called when the packet has left the console, or was dropped
	union
	{
		LIST_ENTRY link;          // 0x14: in s_socket::sending
		byte timer_data[sizeof(s_timer)];    // 0x14: timer while IP fragments are being put together
		struct
		{
			byte link_place[sizeof(LIST_ENTRY)];    // 0x14: here is `link`
			s_socket *socket;     // 0x1c: that sent it
			dword data_size;      // 0x20: payload bytes charged to the sending socket
		};
	};
	long references;              // 0x24: the socket's list and the sender each hold a reference

	__forceinline long has_unsplit_datagram() const { return (flags & k_packet_type) == k_packet_udp || (flags & k_packet_type) == k_packet_secure_udp; }
	__forceinline long has_stream() const { return (flags & k_packet_type) == k_packet_tcp || (flags & k_packet_type) == k_packet_secure_tcp; }
	s_timer *timer() { return (s_timer *)timer_data; }
	// works out the sizes of the parts from the size of the packet and its flags; `fields_inside`: how much of the fields lies in the padding,
	// `clear_size`: with the byte for the size, if there is one. See packets.cpp
	void get_parts(dword *secret_size, dword *padding, dword *fields_inside, dword *fields_size, dword *clear_size, byte *code, byte *units);
	byte *ethernet_header();
	byte *transport_header();
	void set_ports(word source, word destination);
	// The same one, for a caller that passes structures; its code needs this second declaration. Who links these sources by the names alone gives
	// it a body: a call of the one above with the two values.
	void set_ports(s_port source, s_port destination);
	byte *payload();
	byte *clear_payload();
	byte *tcp_fields();
};

struct s_stream_packet : s_packet // 0x38 bytes: in s_socket::sending of a stream
{
	dword sequence;               // 0x28
	dword end_sequence;           // 0x2c: first sequence number after this packet. SYN and FIN each take one
	word tries;                   // 0x30: send attempts, including the first. Used for backoff and the retry limit
	byte stream_flags;            // 0x32: k_tcp_ bits to put in the header
	byte header_size;             // 0x33: TCP header bytes including options
	dword send_time;              // 0x34: stack tick when tcp_send_next tried this packet
};

struct s_packet_list
{
	s_packet *head;
	s_packet *tail;

	void add_first(s_packet *packet);
	void add_last(s_packet *packet);
	s_packet *remove_first();
	void remove(s_packet *packet);
	void add_list_first(s_packet_list *other);
	void release_all(c_stack *stack);
	void free_all(c_stack *stack);
};

#pragma pack(push, 1)
enum { k_mac_group = 1 };                 // in the first byte of an s_mac: the address does not stand for one machine but for a group
// Set an address to all ones, which stands for everybody, and ask for it. Macros, because the original reaches the bytes through the structure
// around them.
#define MAC_SET_EVERYBODY(mac) (*(dword *)&(mac).bytes[0] = 0xffffffff, *(word *)&(mac).bytes[4] = 0xffff)
#define MAC_IS_EVERYBODY(mac) (*(dword *)&(mac).bytes[0] == 0xffffffff && *(word *)&(mac).bytes[4] == 0xffff)
#pragma pack(pop)

enum                              // s_neighbor::state
{
	k_neighbor_unused = 0,
	k_neighbor_known = 1,
	k_neighbor_silent = 2,        // did not answer
	k_neighbor_asked = 3,         // plus the number of tries that are left
};
enum { k_neighbor_count = 64, k_neighbor_places = 5 };    // an address may be at one of five places of the table, see c_stack::neighbors
enum                              // what arp_find does if it does not know the address
{
	k_neighbor_only_find = 0,
	k_neighbor_create = 1,        // makes an entry, for an address that has just come in
	k_neighbor_create_and_ask = 2,    // and asks for its hardware address
};

struct s_neighbor                 // 0x18 bytes: a machine on the local network and its hardware address
{
	dword address;
	dword time;                   // 0x4: stack tick for the next question or expiration, k_never when unused
	s_packet_list waiting;        // 0x8: packets that wait for the hardware address
	s_mac mac;                    // 0x10
	word state;                   // 0x16: unused, known, silent or k_neighbor_asked plus tries left

	__declspec(noinline) s_neighbor() {}
};
// The constructors of s_neighbor and s_ip_address do nothing. They are here because the original calls them for the arrays in c_stack, and marked
// `noinline` because it does call them; both are one function there.

struct s_ip_address               // in network order: the low byte is the first number
{
	dword value;

	__declspec(noinline) s_ip_address() {}
	__forceinline long class_a() const { return (value & 0x80) == 0; }
	__forceinline long class_b() const { return (value & 0xc0) == 0x80; }
	__forceinline long class_c() const { return (value & 0xe0) == 0xc0; }
	__forceinline long multicast() const { return (value & 0xf0) == 0xe0; }
	bool is_made_up() const { return value != 0 && (value & 0xff) == 0; }    // 0.n.n.i: that of a channel
	s_ip_address(dword address) : value(address) {}
	s_ip_address class_mask();
	long is_host();
};
// @symbol ??0s_neighbor@@QAE@XZ 0x3cd272
// @symbol ??0s_ip_address@@QAE@XZ 0x3cd272
// @symbol ??_H@YGXPAXIHP6EPAX0@Z@Z 0x020670

struct c_client                   // the online library
{
	// functions of the online library that the stack calls (src/xonline)
	s_service_session *network_get_session(dword service_id);    // 0 if there is no ticket for the service
	// makes a ticket for a message with this digest; its time comes back, too, and `ticket_size` becomes its size. False if that fails
	long network_make_request(dword service_id, void *time, void *digest, dword digest_size, void *ticket, dword *ticket_size);
	// true if this is the right answer to one of the last tickets; `times` tells when those were made. The digest that the message with the
	// answer must have comes back: the caller has to compare it
	long network_check_reply(dword service_id, const void *times, dword count, void *digest, dword digest_size, const void *answer, dword answer_size);
	// the address of a service, 0 if it has none
	dword network_get_service_address(dword service_id);

	// what the stack does for it: these functions are part of this library (network_entries.cpp, settings_disk.cpp)
	void network_set_client(c_client *client);
	long network_change_users(const qword *ids);
	dword network_get_first_notice(dword user);
	long network_read_notices(dword user, dword *notices, dword count);
	long network_store_notices(dword user, const dword *notices, dword count);
	long network_add_notice_event(dword user, HANDLE event);
	long network_remove_notice_event(dword user, dword number);
	long network_set_presence(dword user, dword state, const qword *session_id, dword size, const void *data, long now);
	void network_set_send_rate(dword rate, dword seconds);
	void network_read_system_time();
	void network_log_off();
	void network_set_timer(s_event_timer *timer, HANDLE event, dword milliseconds);
	void network_hold(long hold);
	dword network_most_channel_data();
	void network_log_on(dword address, const qword *user_ids, HANDLE event);
	dword network_test_router(dword address, dword close);
	dword network_poll_logon(byte *own_id, dword *reason);
	void network_configure_if_idle();
};

struct s_socket                   // 0x60 bytes for datagrams, 0xe8 for a stream
{
	s_socket *next;
	s_socket *previous;           // 0x4
	dword signature;              // 0x8: k_signature_...
	union
	{
		dword flags;              // 0xc: k_socket_ flags and k_event_ bits for events a caller wants
		struct { dword : 24; dword is_ending : 1; };    // the same as k_socket_ending
	};
	KEVENT event;                 // 0x10: for callers that wait
	s_receive_request *receive;   // 0x20: a request that waits for data
	LIST_ENTRY received;          // 0x24: s_received or s_segment, what was not read yet
	dword received_size;          // 0x2c: unread payload bytes. A queued empty datagram adds none
	s_send_request *send;         // 0x30: a request that waits for room
	LIST_ENTRY sending;           // 0x34: packets that are on their way, or of a stream those that are not confirmed
	dword sending_size;           // 0x3c: payload bytes still on the sending list
	NTSTATUS status;              // 0x40: why the connection is broken
	s_ip_address remote_address;  // 0x44
	word remote_port;             // 0x48: in network order
	word port;                    // 0x4a: local port in network order, 0 before binding
	s_route *route;               // 0x4c: to the remote address, 0 until the first packet
	long send_timeout;            // 0x50: in milliseconds, 0 = no limit
	long receive_timeout;         // 0x54: milliseconds, 0 = no limit
	long send_size;               // 0x58: queue limit in bytes. A stream may still take a whole segment
	long receive_size;            // 0x5c: queue limit in bytes. A datagram admitted below it can take the total past it
	// from here on only for streams
	s_socket *parent;             // 0x60: the listening socket that made this one, as long as the program has not accepted it
	LIST_ENTRY children;          // 0x64: the connections that a listening socket has made; in such a connection its link in that list
	s_timer timer;                // 0x6c
	byte state;                   // 0x7c: k_state_...
	byte child_count;             // 0x7d: connections still on the listener's list
	byte child_limit;             // 0x7e
	byte same_confirmations;      // 0x7f: how many confirmations in a row have freed no packet
	union
	{
		dword linger;             // 0x80: SO_LINGER as one word of 32 bits, split below
		struct
		{
			word linger_on;       // 0 uses the stack's linger_seconds. Otherwise linger_time applies
			word linger_time;     // 0x82: seconds that a closed stream may still send
		};
	};
	s_stream_packet *unsent;      // 0x84: the first packet that has not been sent
	dword unconfirmed;            // 0x88: received bytes that we have not confirmed; k_confirm_now is added if that cannot wait
	dword connect_time;           // 0x8c: connection deadline in stack ticks. The next two use the same clock, 0 disables each
	dword repeat_time;            // 0x90: when the first packet is sent again
	dword close_time;             // 0x94: when the closed stream is freed
	dword first_sequence;         // 0x98: our first sequence number
	dword confirmed;              // 0x9c: first sequence number the other side has yet to confirm
	dword send_next;              // 0xa0: the next number to be sent
	dword send_end;               // 0xa4: after everything that waits
	dword window_sequence;        // 0xa8: number and confirmation of the packet that told the window last
	dword window_start;           // 0xac: acknowledgment paired with window_sequence
	dword send_window;            // 0xb0: bytes the other side accepts from window_start
	dword congestion_window;      // 0xb4: bytes the network can take at once, as far as we know (RFC 2581)
	dword slow_start_limit;       // 0xb8: up to here that doubles in each round trip, then it grows slowly
	dword send_segment_size;      // 0xbc: most data in a packet that we send
	dword remote_sequence;        // 0xc0: the first sequence number of the other side
	dword receive_next;           // 0xc4: the next number that we expect
	dword receive_window;         // 0xc8: how much we have told the other side to send at most
	dword receive_segment_size;   // 0xcc: most data in a packet that we want to get
	dword window_step;            // 0xd0: the window is not opened by less
	dword round_trip;             // 0xd4: mean round trip in stack ticks times 8, 0 before the first measurement
	dword round_trip_variation;   // 0xd8: variation in stack ticks times 4
	dword repeat_delay;           // 0xdc: base delay in stack ticks before backoff
	dword measured_sequence;      // 0xe0: the packet whose time is taken now
	dword measured_time;          // 0xe4: stack tick when the timed packet went out, 0 if none

	void change_flags(dword mask, dword bits);
	void remove_child(s_socket *child);
	void insert_segment(s_segment *segment, s_segment *after);
	void add_child(s_socket *child);
	s_socket *first_connected_child();
	__forceinline long closed_status() { return FAILED(status) ? status : NET_ERROR(WSAESHUTDOWN); }

	void set(dword bits) { change_flags(0xffffffff, bits); }
	void clear(dword bits) { change_flags(~bits, 0); }
	void change(dword mask, dword bits) { change_flags(~mask, bits & mask); }
};

enum                              // s_parameters::flags
{
	k_parameters_choose_address = 2,          // do not ask for an address but choose one of 169.254.x.x
	k_parameters_choose_without_dhcp = 4,     // choose one if no server answers
	k_parameters_no_settings = 0x80,          // do not begin to look for an address with the settings on the disk
};

enum { k_reassembly_unit = 256 }; // bytes, for s_parameters::reassembly_units
enum { k_lost_time_unit = 10 };   // seconds, for s_parameters::lost_time and ppp_lost_time
enum { k_old_parameters_size = 12 };      // of an older form of s_parameters that ends before max_sends
struct s_parameters               // 0x4c bytes: how the program wants the stack. The offsets are those in c_stack
{
	byte size;                    // 0x4: pass sizeof(s_parameters) or k_old_parameters_size. Other sizes select all defaults
	byte flags;                   // 0x5: k_parameters_...
	byte heap_pages;              // 0x6: size of the stack's own heap
	byte max_receives;            // 0x7: buffers for packets that come in
	byte max_reassemblies;        // 0x8: packets that are put together at the same time
	byte reassembly_units;        // 0x9: the largest of them, in units of k_reassembly_unit
	byte max_sockets;             // 0xa
	byte receive_kilobytes;       // 0xb: initial receive limit per socket, in units of 1024 bytes
	byte send_kilobytes;          // 0xc: initial send limit per socket, in units of 1024 bytes
	byte max_security_keys;       // 0xd
	byte max_channels;            // 0xe
	byte probe_data_size;         // 0xf: the most that a listener can tell, in units of k_probe_data_unit
	byte max_sends;               // 0x10: blocks of the chip
	byte ask_tries;               // 0x11: for a hardware address
	byte ask_seconds;             // 0x12
	byte neighbor_minutes;        // 0x13: how long the address of a neighbor is kept
	byte silent_minutes;          // 0x14: how long one that did not answer is not asked again
	byte reassembly_seconds;      // 0x15
	byte service_type;            // 0x16: type of service byte for outgoing IP packets
	byte time_to_live;            // 0x17
	byte lease_attempts;          // 0x18: how often a lease is asked for from the start
	byte offer_tries;             // 0x19: attempts to find a DHCP server
	byte reboot_tries;            // 0x1a: with the address of the last time
	byte request_tries;           // 0x1b
	byte inform_tries;            // 0x1c
	byte lease_seconds;           // 0x1d: between the messages for a lease
	byte unknown_1e;              // base_start keeps nonzero values. Zero selects the default. Nothing here uses the result.
	byte renew_seconds;           // 0x1f
	byte min_lease_minutes;       // 0x20
	byte max_lease_days;          // 0x21
	byte min_saved_hours;         // 0x22: a lease that is kept on the disk
	byte max_saved_days;          // 0x23
	byte decline_seconds;         // 0x24
	byte ppp_attempts;            // 0x25
	byte max_ppp_offers;          // 0x26
	byte ppp_find_tries;          // 0x27
	byte ppp_session_tries;       // 0x28
	byte ppp_option_tries;        // 0x29
	byte ppp_seconds;             // 0x2a
	byte ppp_echo_seconds;        // 0x2b
	byte ppp_lost_time;           // 0x2c: after which a silent server counts as lost, in units of k_lost_time_unit
	byte guess_attempts;          // 0x2d: of an address of our own
	byte guess_tries;             // 0x2e
	byte guess_time;              // 0x2f: in fifths of a second, as the next one
	byte check_time;              // 0x30
	byte unknown_31;              // base_start keeps nonzero values. Zero selects the default. Nothing here uses the result.
	byte max_send_kilobytes;      // 0x32
	byte max_receive_kilobytes;   // 0x33
	byte wait_seconds;            // 0x34: half of the time that a closed stream waits for late packets
	byte start_seconds;           // 0x35: the longest time to connect a stream
	byte linger_seconds;          // 0x36: how long a closed stream may still send, if the program says nothing else
	byte repeat_tries;            // 0x37: how often a packet of a stream is sent
	byte first_repeat_seconds;    // 0x38: after which it is repeated, as long as no round trip was measured
	byte min_repeat_seconds;      // 0x39
	byte max_repeat_seconds;      // 0x3a
	byte min_wait_seconds;        // 0x3b: between two tries while the other side has no room
	byte connect_tries;           // 0x3c: of the messages that open a channel to a console
	byte connect_seconds;         // 0x3d
	byte server_tries;            // 0x3e: the same for servers
	byte server_seconds;          // 0x3f
	byte lookup_tries;            // 0x40: of a name
	byte lookup_seconds;          // 0x41
	byte scan_seconds;            // 0x42: time in which all channels are looked at once
	byte keep_alive_seconds;      // 0x43
	byte lost_time;               // 0x44: after which a silent channel counts as lost, in units of k_lost_time_unit
	byte max_replies;             // 0x45: consoles that a listener answers at the same time
	byte unknown_46;              // base_start keeps nonzero values. Zero selects the default. Nothing here uses the result.
	byte listen_kilobits;         // 0x47: thousands of bits per second for answers if the program gives no rate
	byte reply_seconds;           // 0x48: how long a listener waits for the second probe of a pair
	byte probe_kilobits;          // 0x49: thousands of bits per second for probes if the program gives no rate
	byte invite_seconds;          // 0x4a: between two invitations of the same console
	byte invite_tries;            // 0x4b
	byte probe_seconds;           // 0x4c: between two probes for the same target
	byte probe_tries;             // 0x4d: probes without any answer
	byte unknown_4e;              // base_start keeps nonzero values. Zero selects the default. Nothing here uses the result.
	byte data_tries;              // 0x4f: probes for the data only
};

struct s_start                    // what all start functions get
{
	const s_parameters *parameters;    // 0 for the defaults
	void *unused_argument;        // start_stack saves its second argument here. Both callers pass null.
	LARGE_INTEGER counter;        // 0x8: the performance counter
	dword random[5];              // 0x10: from the settings on the disk; new ones for the next start come back
};

#include "md5.h"

struct s_noise                    // where bytes are collected
{
	byte *data;
	dword left;

	void add(const void *from, dword size);
};

struct s_received                 // data waiting in a datagram socket
{
	LIST_ENTRY link;
	dword size;                   // 0x8: bytes in this datagram, even if the reader takes fewer
	dword address;                // 0xc: sender's IP address
	word port;                    // 0x10
	word pad_12;
	byte data[1];                 // 0x14
};

struct s_segment                  // data waiting in a stream socket
{
	LIST_ENTRY link;
	dword size;                   // 0x8: unread bytes in this segment
	dword end_sequence;           // 0xc: first sequence number after the data
	word start;                   // 0x10: byte offset of the first unread byte from the start of this record
	byte flags;                   // 0x12: TCP flags. PSH or URG ends a read
	byte pad_13;
	byte data[1];                 // 0x14
};

struct s_capture                  // a ring that keeps the last packets, for somebody who looks at the memory. Nothing here makes one
{
	dword size;                   // bytes including this header
	byte *first;                  // 0x4: the oldest entry
	byte *end;                    // 0x8: after the newest one
	dword free;                   // 0xc: free bytes; the ring lies after this
};

enum { k_ip_version_4 = 0x40 };       // in s_ip_header::version
#pragma pack(push, 1)
struct s_ip_header
{
	byte version;                 // the version in the high half, the size of this header in dwords in the low one
	byte service_type;            // 0x1
	word size;                    // 0x2: total bytes including the IP header, in network order
	word id;                      // 0x4
	word fragment;                // 0x6: k_ip_more_pieces and a 13-bit offset in units of 8 bytes, in network order
	byte time_to_live;            // 0x8
	byte protocol;                // 0x9: k_protocol_udp, k_protocol_tcp or k_protocol_icmp on receipt
	word checksum;                // 0xa
	s_ip_address source;          // 0xc
	s_ip_address destination;     // 0x10
};
struct s_udp_header { word source, destination, size, checksum; };   // size includes the UDP header, in bytes. All four words are in network order
struct s_secure_header            // UDP, then the index: see s_packet
{
	word source, destination, size, checksum;
	dword index;                  // 0x8: the address of the channel at the receiver, and the code in the low byte
};
struct s_tcp_fields
{
	dword sequence;
	dword acknowledge;            // 0x4
	byte offset;                  // 0x8: size of the whole TCP header in dwords, in the high half
	byte flags;                   // 0x9: k_tcp_ bits
	word window;                  // 0xa: bytes the sender is willing to receive, in network order
	word checksum;                // 0xc
	word urgent;                  // 0xe
};
struct s_tcp_header { s_port source, destination; s_tcp_fields fields; };
// Returns the size of the whole TCP header with its options, in bytes.
__forceinline dword tcp_header_size(const s_tcp_fields *tcp) { return (tcp->offset >> 2) & 0x3c; }
// Gives the other way round what s_tcp_fields::offset gets for a header of this size.
#define TCP_OFFSET(size) ((size) / sizeof(dword) << 4)
enum { k_tcp_fields_sent = 12 };  // a protected packet has only the part of s_tcp_fields in front of the checksum
// what the checksums of UDP and TCP count in front of the packet: a part of the IP header, so that a wrong address is found out, too
struct s_pseudo_header
{
	dword source, destination;
	byte zero, protocol;
	word size;                    // 0xa: of the packet after the IP header, in network order

	__forceinline void fill(dword from, dword to, byte protocol_number, word network_size)
	{
		source = from;
		destination = to;
		zero = 0;
		protocol = protocol_number;
		size = network_size;
	}
};
enum { k_checksum_good = 0xffff };        // checksum_add gives this for data with the right checksum in it
struct s_ethernet_header { s_mac destination, source; word type; };   // k_ethernet_ type or payload length up to 1500 bytes, in network order
enum
{
	k_pppoe_version = 0x11,       // s_pppoe_message::version
	k_pppoe_session_data = 0,     // s_pppoe_message::code of what goes through a session; the other codes are in ppp.cpp
	k_pppoe_head_size = 6,        // of s_pppoe_message without the protocol
	k_ppp_head_size = 8,          // with the protocol
	k_ppp_ip_packet = 0x2100,     // s_pppoe_message::protocol, in network order: the data is an IP packet
};

struct s_pppoe_message            // after the Ethernet header; with a session it is in front of every packet
{
	byte version;
	byte code;                    // 0x1: k_pppoe_session_data or a discovery code from ppp.cpp
	word session;                 // 0x2
	word size;                    // 0x4: bytes after the six-byte header, including protocol for a session, in network order
	word protocol;                // 0x6: PPP protocol for a session. Discovery tags start here otherwise
	byte data[1];                 // 0x8
};

enum { k_wire_overhead = 26 };    // counts for the send rate with each packet: as much as Ethernet has around it (header 14, checksum 4, preamble 8)
#define WIRE_BITS(size) (((size) + k_wire_overhead) * 8)    // of a packet of this size

struct s_open_packet { s_ip_header ip; s_secure_header udp; };    // the headers of a message outside of a channel: the index is 0
enum { k_index_size = sizeof(dword) };    // of that index: such a message is made as a plain UDP packet (k_packet_udp), which has no room for one

enum { k_packet_digest_size = 10 };    // a protected packet has only the first part of its digest
struct s_trailer                  // 0xc bytes: at the end of a protected packet
{
	word sequence;                // low half
	union
	{
		byte digest[k_packet_digest_size];    // 0x2
		struct { word sequence_high; dword index; dword zero; } signed_part;    // instead of the digest while it is computed
	};

	// Fills the place of the digest with the upper half of the packet's number, the index and zeros. Then the digest can be made: over
	// what is after the secret part, with these fields (signed_size in channel_packets.cpp), and then over the secret part. The index comes by
	// reference only for the compiler (docs/STEERED.md)
	__forceinline void begin_digest(dword number, const dword &packet_index)
	{
		signed_part.sequence_high = (word)(number >> 16);
		signed_part.index = packet_index;
		signed_part.zero = 0;
	}
};
struct s_title { dword title_id, version; };    // the clear part of a protected packet to everybody: which program has sent it
#pragma pack(pop)

struct s_attribute                // a part of a message of the stack: this header, then the content
{
	word type;
	word size;                    // 0x2: with this header
};
struct s_driver;
struct s_chip_block;
struct s_lookup;
struct s_probe_set;
struct s_listener;

enum { k_machine_id_offset = 8 };    // in the online id: there stands the id of the machine, 8 bytes

struct s_server_address { dword id; dword address; word port; };

struct s_security_key             // 0xf4 bytes: an entry of c_stack::security_keys
{
	s_block8 id;
	byte key[k_key_size];         // 0x8
	byte cipher_key[k_triple_des_key_size];    // 0x18
	byte private_number[k_exchange_size];    // 0x30
	byte public_number[k_exchange_size];    // 0x90
	s_listener *listener;         // 0xf0: answers the probes for this key, or 0
};

// what protects the packets of a channel in one direction: the key for the digest, that for the cipher, and what packet_vector starts from
struct s_direction_keys { byte hash_key[k_key_size]; byte cipher_key[k_triple_des_key_size]; s_block8 vector; };

enum                              // s_channel::state
{
	k_channel_free = 0,
	k_channel_closed = 1,
	k_channel_new = 2,            // nothing is sent yet
	k_channel_connecting = 3,     // we have asked
	k_channel_answering = 4,      // the other side has asked, and we have answered
	k_channel_challenged = 5,     // the server of the logon wants something first
	k_channel_open = 6,           // the keys are agreed; from here on packets can go
	k_channel_in_use = 7,         // and a good packet has come in
	k_channel_renewing = 8,       // the server gets a new ticket
};

enum                              // s_channel::flags
{
	k_channel_local = 1,          // to a console on the same network
	k_channel_online = 2,         // to a console with a key of the online service
	k_channel_server = 4,         // to a server
	k_channel_closing = 8,        // the other side has been told, or has told us
	k_channel_held = 0x10,        // the program has its address: it stays when the last probe is done
	k_channel_direct = 0x20,      // to a server whose key the program knows
};

enum                              // why a channel is closed; the other side gets it with k_message_close
{
	k_close_by_stack = 0,         // it is lost, or of no use anymore
	k_close_by_program = 1,
	k_close_probes_done = 3,      // only probes have used it
};

enum                              // the high 3 bits in the first byte of a key's id: the kind of the key
{
	k_key_kind = 0xe0,
	k_key_local = 0,              // for consoles on the same network
	k_key_online = 0x80,          // for consoles that both know the online service
	k_key_direct = 0xe0,          // for a server
};
#define KEY_KIND(id) (*(const byte *)(id) & k_key_kind)

// Messages of the stack: an s_attribute with the type and the size, the fields, and mostly some attributes after them.
enum
{
	// outside of a channel: in packets to the port of the channels with the index 0
	k_message_ask_console = 0x5800,       // s_key_message: a console wants a channel
	k_message_answer_console = 0x5801,
	k_message_ask_server = 0x5802,        // s_server_request
	k_message_answer_server = 0x5803,     // s_server_answer
	k_message_invitation = 0x5804,        // s_invite_message: through the server
	k_message_invited = 0x5805,           // the same back, directly
	k_message_probe = 0x5806,             // s_probe_message
	k_message_probe_answer = 0x5807,      // s_reply_message
	k_message_ask_direct = 0x5808,        // s_direct_request
	k_message_answer_direct = 0x5809,     // s_direct_answer
	// their attributes
	k_attribute_number = 0x5880,          // a public number of the key exchange
	k_attribute_digest = 0x5881,          // over everything in front of it
	k_attribute_ticket = 0x5882,          // what the online library has made for the server
	k_attribute_ticket_answer = 0x5883,   // what it has to check
	k_attribute_filler = 0x5886,          // random bytes: fills a request to a server up to k_request_size
	k_attribute_challenge = 0x5887,       // s_challenge
	// in a channel
	k_message_close = 0x5300,             // with a dword, the reason
	k_message_alive = 0x5301,             // empty, only shows that we are still there: from time to time to a console (to a server it is
	                                      // k_message_presence then), and as the first message in a new channel
	k_message_presence = 0x5302,          // see channel_send_presence
	k_message_pass_on = 0x5304,           // to the server: a message for the console whose online id is in front; from the server the same
	k_message_renew = 0x5305,             // s_renewal and a new ticket
	k_message_renewed = 0x5306,
	k_message_channel_probe = 0x5307,     // s_channel_message
	k_message_channel_probe_answer = 0x5308,    // s_channel_reply
	k_message_notices = 0x5309,           // see receive_channel_message
	k_message_challenge_answer = 0x530a,
	k_message_echo = 0x530b,              // empty
	k_message_echo_answer = 0x530c,
};

enum
{
	k_number_attribute_size = sizeof(s_attribute) + k_exchange_size,
	k_digest_attribute_size = sizeof(s_attribute) + k_digest_size,
	k_request_size = 0x534,           // a request to a server is filled up to this size
};
enum { k_pass_on_header_size = sizeof(s_attribute) + k_online_id_size };    // of k_message_pass_on: then follows the message itself

enum                              // c_stack::search_state: the search for an address
{
	k_search_off = 0,             // not begun, or ended without an address

	k_search_fixed = 1,           // the settings have an address
	k_search_fixed_check = 2,     // asks whether somebody else has it
	k_search_fixed_router = 3,    // asks for the router
	k_search_inform = 4,          // asks a DHCP server for name servers
	k_search_fixed_ready = 5,     // the end

	k_search_dhcp = 6,
	k_search_saved_check = 7,     // there is a lease of the last time: asks whether somebody else has the address
	k_search_saved = 8,           // asks for the same lease again
	k_search_discover = 9,        // looks for a DHCP server
	k_search_request = 0xa,       // asks for the lease that it has offered
	k_search_lease_check = 0xb,   // asks whether somebody else has the address
	k_search_lease_ready = 0xc,   // the end, until half of the lease has passed
	k_search_renew = 0xd,         // asks the same server for more time
	k_search_rebind = 0xe,        // asks all servers
	k_search_decline = 0xf,       // somebody else has the address: gives it back

	k_search_ppp = 0x10,
	k_search_ppp_server = 0x11,   // looks for a PPP server
	k_search_ppp_session = 0x12,  // asks it for a session
	k_search_ppp_link = 0x13,     // both sides agree on the options of the link
	k_search_ppp_password = 0x14,
	k_search_ppp_address = 0x15,  // and on the addresses
	k_search_ppp_ready = 0x16,    // the end

	k_search_choose = 0x17,       // nobody gives an address: chooses one of 169.254.x.x (RFC 3927)
	k_search_choose_probe = 0x18, // asks whether somebody has it
	k_search_choose_announce = 0x19,    // tells that it is ours now
	k_search_choose_wait = 0x1a,  // somebody has it: the next one after a while
	k_search_choose_ready = 0x1b, // the end
};

enum { k_fixed_name_servers = 2 };                       // that the settings have room for

enum                              // c_stack::state_flags
{
	k_search_is_test = 1,         // k_configure_test
	k_search_answers_echo = 2,
	k_search_collects_servers = 4,
	k_search_has_news = 8,        // there is a lease or a PPP session that is not saved yet
	k_search_has_lease = 0x10,    // of the last time
	k_search_own_name_servers = 0x40,    // they are in the settings
	k_search_other_types = 0x80,  // PPP with the types 0x3c12 and 0x3c13; nothing here sets this
	k_search_port_is_good = 0x100,    // forwarded_port is that of this connection
};

enum                              // flags of network_configure
{
	k_configure_test = 1,         // only tries the settings: no saved lease is used, and all is checked. The next two count only with this
	k_configure_answer_echo = 2,
	k_configure_collect_servers = 4,    // ends with a list of the PPP servers
};

enum                              // s_settings::ways
{
	k_ways_own_mac = 1,
	k_ways_ppp = 2,
	k_ways_fixed_address = 4,     // without this and the one above: DHCP
	k_ways_fixed_name_servers = 8,
};

enum                              // c_stack::ppp_link and ppp_ip
{
	k_ppp_not_begun = 0,
	k_ppp_asked = 1,              // we have sent our options
	k_ppp_ours_stand = 2,         // the server agrees to them
	k_ppp_theirs_stand = 3,       // we agree to those of the server
	k_ppp_both_stand = 4,
};

enum                              // c_stack::ppp_option_flags
{
	k_ppp_without_magic = 1,      // options that the server refuses: we leave them out
	k_ppp_without_size = 2,
	k_ppp_wants_plain = 4,        // how the server wants the password
	k_ppp_wants_digest = 8,
	k_ppp_without_address = 0x10,
	k_ppp_without_name_server_1 = 0x20,
	k_ppp_without_name_server_2 = 0x40,
	k_ppp_without_name_servers = 0x60,
};

enum                              // c_stack::ppp_logon
{
	k_ppp_logon_not_yet = 0,
	k_ppp_logon_plain = 1,
	k_ppp_logon_digest = 2,
	k_ppp_logon_none = 3,         // the server wants no password
};

// s_network_state::link_state: what has happened in the search, for the program. The middle bits have another meaning for each way
#define k_link_settled              1             // the search has ended
#define k_link_ppp                  2
#define k_link_fixed                4
#define k_link_fixed_name_servers   8
#define k_link_no_cable             0x10
#define k_link_own_mac              0x20
#define k_link_bad_mac              0x40
#define k_link_bad_name_server      0x80
#define k_link_no_answer            0x40000000
#define k_link_failed               0x80000000
// fixed address
#define k_fixed_bad_address         0x100
#define k_fixed_bad_mask            0x200
#define k_fixed_bad_router          0x400
#define k_fixed_address_taken       0x800
#define k_fixed_router_silent       0x1000
// DHCP
#define k_dhcp_long_host_name       0x100
#define k_dhcp_lease_is_over        0x200         // the saved one, or too little of it is left
#define k_dhcp_bad_lease            0x400         // the saved one
#define k_dhcp_uses_saved           0x800         // nobody has answered: the saved lease is used anyway
#define k_dhcp_discover_sent        0x1000
#define k_dhcp_got_offer            0x2000
#define k_dhcp_request_sent         0x4000
#define k_dhcp_got_lease            0x8000        // an acknowledgment: of a lease, or of a fixed address
#define k_dhcp_inform_sent          0x10000
#define k_dhcp_got_refusal          0x20000
#define k_dhcp_decline_sent         0x40000
#define k_dhcp_bad_message          0x80000       // from here on: what was wrong with an answer
#define k_dhcp_no_type              0x100000
#define k_dhcp_no_server            0x200000
#define k_dhcp_bad_address          0x400000
#define k_dhcp_bad_time             0x800000
#define k_dhcp_bad_mask             0x1000000
#define k_dhcp_early_lease          0x2000000     // the state did not ask for it, as in the next two
#define k_dhcp_early_offer          0x4000000
#define k_dhcp_early_refusal        0x8000000
#define k_dhcp_other_lease          0x10000000    // a renewed lease has another address or mask
#define k_dhcp_address_taken        0x20000000
// PPP: the settings, then the phase, and for each phase what has happened in it
#define k_ppp_long_user             0x100
#define k_ppp_long_password         0x200
#define k_ppp_long_server_name      0x400
#define k_ppp_long_service          0x800
#define k_ppp_phase_link            0x1000        // 0 = the search for a server
#define k_ppp_phase_password        0x2000
#define k_ppp_phase_address         0x3000
#define k_ppp_phase_mask            0x0ffff000    // the phase, and all that belongs to it
#define PPP_PHASE(state, phase) (((state) & ~(k_ppp_phase_mask & ~(phase))) | (phase))
#define k_pppoe_search_sent         0x4000        // in the search
#define k_pppoe_got_offer           0x8000
#define k_pppoe_request_sent        0x10000
#define k_pppoe_got_session         0x20000
#define k_pppoe_bad_message         0x40000
#define k_pppoe_no_number           0x80000       // the number that we have sent is missing
#define k_pppoe_no_server_name      0x100000
#define k_pppoe_other_server        0x200000      // not the one that the settings name
#define k_pppoe_other_service       0x400000
#define k_pppoe_bad_session         0x800000
#define k_ppp_options_sent          0x4000        // while both sides agree on options
#define k_ppp_theirs_accepted       0x8000
#define k_ppp_theirs_changed        0x10000
#define k_ppp_theirs_refused        0x20000
#define k_ppp_theirs_got            0x40000
#define k_ppp_ours_accepted         0x80000
#define k_ppp_ours_changed          0x100000
#define k_ppp_ours_refused          0x200000
#define k_ppp_no_address            0x800000
#define k_ppp_no_name_server        0x1000000
#define k_ppp_password_plain        0x4000        // while we log on: how the server wants the password
#define k_ppp_password_digest       0x8000
#define k_ppp_password_refused      0x10000
#define k_ppp_password_bad_message  0x20000
#define k_ppp_session_ended         0x10000000    // the server has ended the session
#define k_ppp_link_ended            0x20000000    // the server has ended the link, or does not understand us

enum                              // c_stack::logon_state, and the result of network_poll_logon
{
	k_logon_none = 0,
	k_logon_failed = 1,           // there is no channel to the server anymore
	k_logon_connecting = 2,
	k_logon_challenged = 3,       // the server has sent a challenge
	k_logon_reading = 4,          // the disc is being read for it
	k_logon_answered = 5,
	k_logon_done = 6,
	k_logon_changing = 7,         // other users: the channels are being renewed
};

enum                              // which part of s_user has changed
{
	k_user_state_changed = 1,
	k_user_session_changed = 2,
	k_user_data_changed = 4,
};
enum { k_user_count = 4 };

#pragma pack(push, 2)
enum { k_lowest_rate = 4000, k_highest_rate = 100000000 };    // limits for the rates that the program gives, in bits per second
enum { k_furthest_number = 0x1000 };  // a packet may be this far ahead of s_channel::received_number
enum { k_received_count = 32 };       // the bits of s_channel::received_bits
enum { k_version_older = 1, k_version_newer = 2 };    // c_stack::version_flags

enum { k_last_tickets = 8 };      // the answer to a ticket names it by its time: this many times are remembered

struct s_channel                  // 0x130 bytes: an entry of c_stack::channels
{
	union
	{
		word flags;
		struct { word is_local : 1; word is_online : 1; word is_server : 1; word is_closing : 1; };    // the first four of them, each by itself
	};
	byte state;                   // 0x2
	byte tries;                   // 0x3
	dword address;                // 0x4: made up; the program names the other side with it
	dword remote_index;           // 0x8: the address that the other side uses
	dword received_number;        // 0xc: packets below this number are too old
	dword received_bits;          // 0x10: which of the 32 from there on have come; none counts twice
	dword sent_count;             // 0x14: the number of the last packet that was sent
	dword receive_time;           // 0x18
	dword send_time;              // 0x1c
	dword keep_alive_time;        // 0x20
	dword keep_alive_delay;       // 0x24
	dword lost_delay;             // 0x28
	s_packet_list waiting;        // 0x2c: packets that wait for the connection
	s_timer timer;                // 0x34
	s_block8 nonce;               // 0x44: of the side that has asked for the channel
	s_block8 answer_nonce;        // 0x4c: of the side that has answered; either may be this console
	s_direction_keys receive;     // 0x54
	word receive_key_size;        // 0x84
	s_direction_keys send;        // 0x86
	word send_key_size;           // 0xb6
	s_ip_address remote_address;  // 0xb8
	word remote_port;             // 0xbc
	word pad_be;
	union
	{
		s_security_key *key;      // 0xc0
		dword service_id;         // 0xc0: for a server
	};
	union
	{
		s_console_address console;    // 0xc4
		struct { byte online_id[k_online_id_size]; dword address; word port; } outside;    // 0xc4: this console, seen by the server
		struct { byte console_place[0x24]; int64 time; } peer;    // 0xe8: behind `console`: the sender's time in its last key message
		struct { byte outside_place[0x1c]; dword count; dword unknown_e4; s_block8 times[k_last_tickets]; } server;    // 0xe0: behind `outside`
	};
	dword probe_count;            // 0x128: targets of probes that use this channel
	const s_security_key *direct_key;    // 0x12c: for a server whose key the program knows
};
#pragma pack(pop)

struct s_key_message              // 0x80 bytes, attributes follow: k_message_ask_console, k_message_answer_console
{
	word type;
	word size;                    // 0x2
	word unused_4;                // 0
	word unused_6;                // 0
	s_block8 key_id;              // 0x8
	dword index;                  // 0x10: address of the channel on the side that asks
	dword remote_index;           // 0x14: on the other side
	s_block8 nonce;               // 0x18: as in s_channel, and the next one, too, which only an answer has
	s_block8 answer_nonce;        // 0x20
	int64 time;                   // 0x28
	s_block8 vector;              // 0x30: with which the cipher begins. Only `consoles` is encrypted; the attributes are readable
	s_console_address consoles[2];    // 0x38: the side that asks first
};

enum { k_invite_channel = 1, k_invite_probe = 2 };    // what the invitation is for
enum { k_invite_signed_size = 0x22 };     // the digest goes over all that is in front of it
enum { k_short_digest_size = 12 };        // this message and those of the probes have only the first part of their digest

#pragma pack(push, 2)
struct s_invite_message           // 0x2e bytes: k_message_invitation goes by way of the server, k_message_invited comes back directly
{
	word type;
	word size;                    // 0x2
	word unused_4;                // 0
	word flags;                   // 0x6: k_invite_...
	s_block8 key_id;              // 0x8
	union
	{
		s_block8 nonce;           // 0x10: of the channel
		s_block8 set_id;          // or of the set of probes
	};
	union
	{
		dword index;              // 0x18: of the channel
		dword target;             // or number of the target in the set
	};
	dword address;                // 0x1c: of the console that invites
	word port;                    // 0x20
	byte digest[k_short_digest_size];    // 0x22
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_probe_message            // 0x4e bytes: from a console that measures the way to another one
{
	s_attribute header;
	word unused_4;                // 0
	s_block8 set_id;              // 0x6: s_probe_set::id, also the vector for the encrypted part
	word target;                  // 0xe: number of the target in the set
	byte probe;                   // 0x10: number of the try, the same in both packets of a pair
	byte flags;                   // 0x11: k_probe_...
	s_block8 key_id;              // 0x12
	s_console_address address;    // 0x1a: of the target; this and the next field are encrypted
	dword zero;                   // 0x3e
	byte digest[k_short_digest_size];    // 0x42
};
enum { k_probe_signed_size = 0x42, k_probe_secret_size = 0x28 };

struct s_reply_message            // the answer
{
	s_attribute header;
	word unused_4;                // 0
	s_block8 set_id;              // 0x6: this and the next two as in the probe
	word target;                  // 0xe
	byte probe;                   // 0x10
	byte flags;                   // 0x11: k_probe_...
	dword delay;                  // 0x12: microseconds from the arrival of the probe to this answer
	dword gap;                    // 0x16: microseconds between the two probes of a pair, when they arrived
	byte padding;                 // 0x1a: how many bytes after the data only fill up the last block of the cipher
	byte digest[k_short_digest_size];    // 0x1b
	byte data[1];                 // 0x27: of the console, encrypted
};
enum { k_reply_signed_size = 0x1b, k_reply_head_size = 0x27 };
#pragma pack(pop)

enum                              // flags of the probes and of their answers, also in a channel
{
	k_probe_second = 1,           // of a pair
	k_probe_single = 2,           // no second one follows: the console wants the data
	k_probe_has_data = 4,         // from here on only in answers: with the data, without times
	k_probe_no_data = 8,          // there is none to ask for
	k_probe_refused = 0x10,       // the console does not want to be measured
};

// The network chip. What its registers are for is public, because Linux has a free driver for it (forcedeth); the names here are ours, and
// a register whose use is not known keeps its number.
enum
{
	k_chip_interrupts = 0x0,          // k_interrupt_...; writing a bit clears it
	k_chip_interrupt_mask = 0x4,
	k_chip_unknown_08 = 0x8,          // chip.cpp writes 0. Nothing here reads it.
	k_chip_duplex = 0x80,             // k_chip_half_duplex
	k_chip_send = 0x84,               // 1 = on
	k_chip_send_status = 0x88,        // k_chip_busy
	k_chip_filter = 0x8c,             // which addresses are taken
	k_chip_largest_packet = 0x90,
	k_chip_receive = 0x94,            // 1 = on
	k_chip_receive_status = 0x98,     // k_chip_busy
	k_chip_random_seed = 0x9c,        // for the wait after a collision
	k_chip_setup_a0 = 0xa0,
	k_chip_setup_a4 = 0xa4,
	k_chip_mac_low = 0xa8,
	k_chip_mac_high = 0xac,
	k_chip_group_low = 0xb0,          // hardware addresses of groups
	k_chip_group_high = 0xb4,
	k_chip_group_mask_low = 0xb8,
	k_chip_group_mask_high = 0xbc,
	k_chip_send_blocks = 0x100,       // physical address of the blocks
	k_chip_receive_blocks = 0x104,
	k_chip_block_counts = 0x108,      // of both, minus one
	k_chip_unknown_10c = 0x10c,       // chip.cpp writes 0. Nothing here reads it.
	k_chip_speed = 0x110,
	k_chip_setup_13c = 0x13c,
	k_chip_setup_140 = 0x140,
	k_chip_command = 0x144,           // k_command_...
	k_chip_cable_change = 0x180,
	k_chip_cable_mask = 0x184,
	k_chip_adapter = 0x188,
	k_chip_cable_clock = 0x18c,
	k_chip_unknown_200 = 0x200,       // chip.cpp writes 0. Nothing here reads it.

	k_chip_busy = 1,                  // in k_chip_send_status and k_chip_receive_status
	k_chip_half_duplex = 2,           // in k_chip_duplex: only one side can send at a time
	k_chip_speed_10 = 1000,           // what the chip wants in k_chip_speed for 10 megabits a second
	k_chip_speed_100 = 100,           // for 100 megabits
	k_chip_speed_forced = 0x10000,    // in k_chip_speed: do not find it out alone

	k_command_send = 1,               // there are new blocks
	k_command_receive = 2,
	k_command_stop = 4,
	k_command_stopped = 8,
	k_command_reset = 0x10,

	k_interrupt_no_buffers = 4,       // a packet was lost because all blocks were full
	k_interrupt_cable = 0x40,
	k_interrupts_wanted = 0x5f,

	k_block_chip = 0x80000000,        // s_chip_block::control: the block belongs to the chip
	k_block_error = 0x40000000,
	k_block_framing_error = 0x20000000,    // the packet has some bits more than whole bytes; it is good anyway
	k_block_errors = 0x3f800000,      // which errors
	k_block_one_less = 0x40000,       // the size counts one byte too many
	k_block_last = 0x10000,           // the last block of a packet
	k_block_size = 0xffff,            // the size of the data; of a packet to be sent, one less
};
#define CHIP(offset) (*(volatile dword *)(0xfef00000 + (offset)))

struct s_chip_block { dword address; dword control; };    // physical address and k_block_ bits. Low 16 bits give bytes, minus one on send or refill

// A driver of other code in the place of our own (s_processor::network_driver in console_records.h). If there is one, the stack does not touch the
// chip but calls these functions, and the driver calls those of s_adapter: packet_received, packet_sent, has_room and get_address. chip.cpp has
// the numbers that `magic` and `more_magic` must have. Nothing here calls function_00 and function_10.
struct s_driver
{
	virtual void function_00();
	// `receives` and `sends`: s_parameters::max_receives and max_sends. `mac` gets the hardware address of the console, `connected` whether there
	// is a cable. Returns 0 or a status below 0
	virtual long start(dword receives, dword sends, s_mac *mac, dword *connected);
	virtual void run(void *adapter);    // the stack is ready: from now on packets may come in. `adapter` is the stack's s_adapter
	virtual void stop();
	virtual void function_10();
	virtual void send(s_packet *packet, void *data, dword size);    // `data`: the packet from its Ethernet header on, `size` bytes
	virtual long send_ready();    // is there room for one more packet? If not, has_room tells when there is
	// `mac` may be 0: then the console's own. `old` is the address that the stack writes into its packets, and the stack leaves it to the driver to put
	// the new one there. Only from version 1 on
	virtual void set_mac(const s_mac *mac, const s_mac *old);
	virtual void flush();         // is to send all that waits. Only from version 2 on
	dword magic;                  // 0x4
	dword more_magic;             // 0x8: only the last two functions need it
	dword version;                // 0xc
};

struct s_wire_name                // a name as it is in a message: size and letters, size and letters, 0
{
	byte labels[256];

	s_wire_name() { labels[0] = 0; }
	long encode(const char *name);
	const byte *decode(const void *message, const byte *end, const byte *from);
	dword size();
	long matches(const byte *other);
};

struct s_lookup                   // 0x48 bytes and the name after it: a question to the name servers
{
	s_lookup *next;
	s_timer timer;                // 0x4
	s_wire_name *name;            // 0x14
	byte tries;                   // 0x18: timeouts so far. Each retry moves to the next name server
	byte waiting;                 // 0x19: 1 until the lookup ends, then late answers are ignored
	word id;                      // 0x1a: DNS question number in network order, echoed by the server
	KEVENT *event;                // 0x1c: set on completion if the caller gave one
	s_lookup_result result;       // 0x20: what the caller sees
};

enum                              // probes
{
	k_probe_data_unit = 4,        // bytes, for s_parameters::probe_data_size
	k_large_probe_extra = 0x400,  // see k_probe_large_packets
	k_most_answers = 64,          // that a program can want from each target
	// sizes of packets with the IP header
	k_probe_packet_size = sizeof(s_open_packet) + sizeof(s_probe_message),
	k_answer_packet_size = sizeof(s_open_packet) + k_reply_head_size,    // without data
	k_channel_message_size = 0x10,        // of s_channel_message (probes.cpp)
	k_channel_probe_size = sizeof(s_open_packet) + k_channel_message_size + sizeof(s_trailer),
	k_channel_reply_head_size = 0x18,     // of s_channel_reply (probe_results.cpp) without its data
	k_channel_answer_size = sizeof(s_open_packet) + k_channel_reply_head_size + sizeof(s_trailer),
	k_invite_padding = 2,         // zeros after s_server_message and s_invite_message
	k_invite_secret_size = 0x48,  // all three
	k_invite_packet_size = sizeof(s_open_packet) + k_invite_secret_size + sizeof(s_trailer),
};

enum                              // s_quality::flags
{
	k_quality_final = 1,
	k_quality_answered = 2,       // at least one pair, or the data
	k_quality_refused = 4,        // the console does not want to be measured
	k_quality_has_data = 8,
	k_quality_half = 0x10,        // half of the pairs have come back: the first result
};

enum { k_time_unknown = 0xffff };

struct s_quality                  // 0x18 bytes: what the caller sees of one target
{
	byte flags;                   // k_quality_...
	byte pad_01;
	word sent;                    // 0x2: tries, each a pair of probes or a single one. For this console itself all count as sent and received
	word received;                // 0x4: complete pairs. Single probes for data add none
	word data_size;               // 0x6: bytes supplied with the answer
	byte *data;                   // 0x8: what the console wants to tell
	word best_time;               // 0xc: there and back, in milliseconds, or k_time_unknown; the next one, too
	word middle_time;             // 0xe: median of nonzero times, rounded to milliseconds
	dword up_rate;                // 0x10: from here to the target, in bits per second
	dword down_rate;              // 0x14: from the target to here, in bits per second
};

struct s_probe_results            // what the caller of XNetQosLookup sees; it fills itself
{
	dword count;
	dword pending;                // 0x4: targets without a final result
	s_quality targets[1];         // 0x8
};

struct s_probe                    // 0x28 bytes: a pair of probes and its answers. The first three are readings of the performance counter
{
	int64 sent_time;              // performance counter, as for the next two times
	int64 first_time;             // 0x8: when the answer to the first probe came; 0 = not yet, as in the next one
	int64 second_time;            // 0x10: the same for the second
	dword times[2];               // 0x18: round trips in microseconds less remote delay. The second also excludes the gaps when known
	dword up_gap;                 // 0x20: microseconds between the two probes when they arrived
	dword down_gap;               // 0x24: the same for the two answers
};

enum                              // s_probe_target::state
{
	k_target_new = 0,
	k_target_trying = 1,          // sends to its online address, perhaps its router lets the packet in
	k_target_inviting = 2,        // it does not: invites the console through the server, too
	k_target_connecting = 3,      // waits for its channel
	k_target_measuring = 4,
	k_target_data = 5,            // the times are there: asks for the data only
	k_target_done = 6,
};

struct s_probe_target             // 0xac bytes
{
	LIST_ENTRY link;              // in s_probe_set::ready or waiting
	dword time;                   // 0x8: stack tick when the target is due again
	byte state;                   // 0xc: k_target_...
	byte tries;                   // 0xd: repeats in this state, 0 on entry
	word port;                    // 0xe
	dword address;                // 0x10
	long in_channel;              // 0x14: the probes go through a channel
	s_block8 key_id;              // 0x18
	byte key[k_key_size];         // 0x20
	byte cipher_key[k_triple_des_key_size];    // 0x30
	union
	{
		s_console_address console;    // 0x48
		struct
		{
			byte addresses[10];   // 0x48: the first three fields of `console`
			s_mac mac;            // 0x52
			byte online_id[k_online_id_size];    // 0x58
		};
	};
	byte secret_address[sizeof(s_console_address)];    // 0x6c: with the next field the encrypted part of s_probe_message, made once
	dword secret_zero;            // 0x90
	s_channel *channel;           // 0x94
	dword unknown_98;             // nothing uses it
	byte *data;                   // 0x9c
	dword sent;                   // 0xa0: tries, each a pair of probes or a single one
	dword received;               // 0xa4: pairs whose two answers arrived in order
	s_probe *probes;              // 0xa8
};

struct s_probe_group { dword value; dword count; qword distance; };   // mean bit rate, sample count and weighted distance to other means

struct s_probe_set                // measures the way to several consoles or services
{
	s_probe_set *next;
	s_block8 id;                  // 0x4
	KEVENT *event;                // 0xc: signaled when results change, or 0
	dword flags;                  // 0x10: k_probe_large_packets
	LIST_ENTRY ready;             // 0x14: targets that want to send
	LIST_ENTRY waiting;           // 0x1c: targets that have sent, sorted by time
	s_timer timer;                // 0x24
	dword bits_per_second;        // 0x34
	dword next_send_milliseconds; // 0x38: when the rate allows the next packet, in milliseconds as KeTickCount
	s_packet *server_packet;      // 0x3c: for invitations
	s_packet *packet;             // 0x40: for the probes
	s_packet *second_packet;      // 0x44
	dword target_count;           // 0x48
	s_probe_target *targets;      // 0x4c
	dword wanted_count;           // 0x50: pairs wanted per target, capped at k_most_answers
	dword probe_count;            // 0x54: the most pairs that go out for that; 0 = only the data is wanted
	dword *sort_room;             // 0x58: for the times or the rates of one target
	s_probe_group *groups;        // 0x5c
	s_probe_results results;      // 0x60
};

enum                              // s_reply::state
{
	k_reply_free = 0,
	k_reply_first = 1,            // waits for the second probe of the pair
	k_reply_pair = 2,             // this and the next one are in s_listener::waiting
	k_reply_data = 3,
};

struct s_reply                    // 0x38 bytes: a console that asked
{
	LIST_ENTRY link;              // in s_listener::waiting
	dword time;                   // 0x8: stack tick when the first probe arrived, used to retire old replies
	dword pad_0c;
	int64 first_time;             // 0x10: the performance counter when the first probe of the pair came
	int64 second_time;            // 0x18: and when the second one came
	s_block8 set_id;              // 0x20
	word target;                  // 0x28
	byte probe;                   // 0x2a
	byte state;                   // 0x2b: k_reply_...
	s_ip_address address;         // 0x2c
	word port;                    // 0x30
	s_mac mac;                    // 0x32
};

struct s_owned_packet             // a packet that is used again and again
{
	byte packet[k_packet_header_size];
	long busy;                    // 0x14: on its way out
	void *owner;                  // 0x18: the set or the listener, 0 if that is gone
};
#define BUSY(packet) (((s_owned_packet *)(packet))->busy)
#define OWNER(packet) (((s_owned_packet *)(packet))->owner)

enum                              // flags of XNetQosListen
{
	k_listen_enable = 1,
	k_listen_disable = 2,         // the console is not measured: it answers with the data only
	k_listen_set_data = 4,
	k_listen_set_rate = 8,
	k_listen_stop = 0x10,
};

struct s_listener                 // answers the probes for a key
{
	s_security_key *key;
	long enabled;                 // 0x4: k_listen_enable
	s_packet *packet;             // 0x8: for the answers
	s_packet *second_packet;      // 0xc
	LIST_ENTRY waiting;           // 0x10: consoles that wait for their answer
	s_timer timer;                // 0x18
	dword bits_per_second;        // 0x28
	dword next_send_milliseconds; // 0x2c: when the rate allows the next answer, in milliseconds as KeTickCount
	dword data_size;              // 0x30: of what the program wants to tell with the answers
	byte *data;                   // 0x34
	dword reply_count;            // 0x38: number of reply slots, including free ones
	dword pad_3c;
	s_reply replies[1];           // 0x40
};

enum                              // s_route::flags
{
	k_route_removed = 1,          // whoever still keeps it must look for another one
	k_route_redirect = 2,         // a router has told it, for one address
	k_route_default = 4,          // for all addresses that no other route fits
	k_route_direct = 8,           // the local network: no router is needed
};

struct s_route                    // 0x1c bytes
{
	s_route *next;
	s_route *previous;            // 0x4
	long references;              // 0x8
	word flags;                   // 0xc: k_route_ bits
	word metric;                  // 0xe: of two routes with the same mask the lower one goes first
	dword destination;            // 0x10
	dword mask;                   // 0x14
	dword gateway;                // 0x18: next router, ignored for k_route_direct
};

// A notice: 1 to 4 dwords by which the online service tells that something has changed for a user. The first dword has the size, the place
// in s_user::notices, and a stamp that grows with each change.
#define NOTICE_SIZE_LESS_ONE(header) ((header) & 3)            // the size minus one, as it is there
#define NOTICE_SIZE(header) (NOTICE_SIZE_LESS_ONE(header) + 1)
#define NOTICE_PLACE(header) (((header) >> 2) & 0x1f)
#define NOTICE_STAMP(header) ((header) & 0xffffff00)
#define NOTICE_WITHOUT_STAMP(header) ((header) & 0x7f)    // only the size and the place
enum { k_notice_dwords = 15, k_notice_event_count = 3 };

struct s_user                     // 0x80 bytes: a user who is signed in, for the online service
{
	s_block8 id;
	dword notices[k_notice_dwords];    // 0x8
	dword state;                  // 0x44: from here on but for the events what the service tells others: the presence
	void *events[k_notice_event_count];    // 0x48: set when there is a new notice
	s_block8 session_id;          // 0x54
	dword size;                   // 0x5c: of the data
	byte data[0x20];              // 0x60
};

enum                              // offsets and sizes in s_challenge
{
	k_challenge_code = 0x11c,
	k_challenge_code_end = 0x91c,     // no challenge is longer; from here on is room for the answer
	k_challenge_answer_size = 0x128,
	k_challenge_signature_size = 0x100,
	k_disc_sector_size = 0x800,
	k_challenge_bad_signature = 'S',  // the first byte of s_challenge::result
	k_challenge_read_error = 'E',     // the first byte of s_challenge::digest; the status follows
};

// A challenge of the server of the logon: code that the console has to run, and a sector of the disc that it has to read. It comes with the
// answer of the server (k_attribute_challenge); the results go back (k_message_challenge_answer).
struct s_challenge                // 0xa54 bytes
{
	word type;
	word size;                    // 0x2: up to the end of the code
	dword sector;                 // 0x4: of the disc, 0 = none
	word start;                   // 0x8: from here on the sector goes into `digest`
	word digest_start;            // 0xa: here lie the 20 bytes for `other_digest`
	byte unknown_0c[0x10];        // nothing here looks at it
	byte signature[k_challenge_signature_size];    // 0x1c: over the code, by the maker of the console; the code leaves its result here
	byte code[k_disc_sector_size];    // 0x11c: afterward the sector
	dword unknown_91c;            // nothing here looks at it
	byte digest[k_digest_size];   // 0x920: the answer: digest of the sector, or k_challenge_read_error
	byte other_digest[k_digest_size];    // 0x934
	byte result[k_challenge_signature_size];    // 0x948: of the code, or k_challenge_bad_signature
	IO_STATUS_BLOCK status;       // 0xa48: of the read
	void *device;                 // 0xa50: the disc drive, while it is read
};

struct s_ppp_offer                // 0x18c bytes: a server for connections by PPP
{
	char name[0x28];
	dword service_count;          // 0x28: number of saved service names, at most eight
	char *services[8];            // 0x2c: pointers into service_names
	char service_names[8][0x28];  // 0x4c
};
struct s_ppp_offers
{
	dword count;                  // number of offers while collecting servers, otherwise bytes of tags for the request
	union
	{
		s_ppp_offer offers[1];
		byte parts[1];
	};
};
#define k_ppp_offers_head_size OFFSET_OF(s_ppp_offers, parts)      // in front of the parts: 4 bytes, or 8 where an address has 64 bits

#define BLOCK_OF_LINK(entry) AROUND(s_heap_block, link, entry)
#define PACKET_OF_LINK(entry) AROUND(s_packet, link, entry)

struct s_select_entry             // 0x14 bytes
{
	dword handle;
	s_fd_set *set;                // 0x4
	dword events;                 // 0x8: k_event_ bits requested by this set
	s_socket *socket;             // 0xc
	dword all_events;             // 0x10: combined events for this socket, 0 if an earlier entry has it
};

#pragma pack(push, 4)
struct s_settings                 // 0x1ec bytes, kept on the disk
{
	dword random[5];              // 0x0: goes into the random numbers of the next start, see random_start
	dword field_14;               // 0x14: 0 in new settings; nothing here reads it
	byte unknown_18[0x10];        // nothing here uses it
	byte digest[k_digest_size];   // 0x28: over all that follows and then `magic` once more, with the key of this console
	dword magic;                  // 0x3c: k_settings_magic in settings_disk.cpp
	word ways;                    // 0x40: k_ways_...
	s_mac mac;                    // 0x42
	dword address;                // 0x48
	dword mask;                   // 0x4c
	dword router;                 // 0x50
	dword name_servers[k_fixed_name_servers];    // 0x54
	char host_name[0x28];         // 0x5c
	char ppp_user[0x40];          // 0x84
	char ppp_password[0x40];      // 0xc4
	char ppp_server_name[0x28];   // 0x104
	char ppp_service[0x28];       // 0x12c
	int64 lease_date;             // 0x154: from here on the last lease. When it was saved, as KeQuerySystemTime; 0 = there is none
	dword lease_time;             // 0x15c: how long it was still good at that moment, in seconds
	dword lease_address;          // 0x160
	dword lease_mask;             // 0x164
	dword lease_server;           // 0x168
	dword lease_routers[k_most_routers];    // 0x16c
	dword lease_name_servers[k_most_name_servers];    // 0x17c
	s_mac port_mac;               // 0x18c: the router to which the port was given
	word port;                    // 0x192: forwarded port in host order, 0 for the usual port
	s_mac ppp_mac;                // 0x194: of the server of the last PPP session
	word ppp_session;             // 0x19a
	byte unknown_19c[0x1e8 - 0x19c]; // nothing here uses it
	dword end_magic;              // 0x1e8: k_settings_end in settings_disk.cpp
};
#pragma pack(pop)

enum                              // the stack's own heap (stack_base.cpp)
{
	k_heap_small_limit = 5,       // in units: up to this size the free blocks of each size have a list of their own
	k_heap_list_count = k_heap_small_limit + 1,
};

struct s_heap_block               // 32 bytes, the unit of the heap; a block is one or more of them
{
	byte unused;                  // bytes of the block that were not asked for, its head among them
	byte used;                    // 0x1: 1 for allocated blocks and the two end markers, 0 for free space
	word tag;                     // 0x2: upper half of the allocation tag
	word size;                    // 0x4: in units
	word previous_size;           // 0x6: distance back in units, 0 at the first marker
	LIST_ENTRY link;              // 0x8: of a free block; the data starts here
	byte rest[32 - 8 - sizeof(LIST_ENTRY)];    // 0x10
};

// what a driver of other code (s_driver) calls, in the place of the chip's interrupt; the functions are in chip.cpp
struct s_adapter
{
	virtual void packet_sent(s_packet *packet);
	virtual void packet_received(dword flags, void *data, word size, dword type);
	virtual void has_room();
	virtual dword get_address(void *out);
};
// @symbol ??_7s_adapter@@6B@ 0x43b8f0

struct c_stack                    // 0xd50 bytes, one object: g_network_stack
{
	dword flags;                  // 0x0: k_stack_ bits
	s_parameters parameters;      // 0x4
	byte *heap;                   // 0x50
	byte *heap_end;               // 0x54: first byte past the pool
	LIST_ENTRY free_blocks[k_heap_list_count];    // 0x58: one list for each size up to k_heap_small_limit, the last one for all bigger blocks
	byte random_state[k_rc4_state_size];     // 0x88
	KDPC timer_dpc;               // 0x18c
	KTIMER timer;                 // 0x1a8
	LIST_ENTRY timers;            // 0x1d0: active timers in order of increasing deadline
	dword time;                   // 0x1d8: stack clock in 200 ms ticks
	dword last_tick_milliseconds; // 0x1dc: KeTickCount when the last tick began
	s_mac mac;                    // 0x1e0
	s_mac own_mac;                // 0x1e6: what the console came with
	KDPC chip_dpc;                // 0x1ec
	dword chip_vector;            // 0x208
	KIRQL chip_irql;              // 0x20c
	byte pad_20d[3];
	dword chip_speed;             // 0x210: k_chip_speed_10 or k_chip_speed_100
	dword chip_link;              // 0x214: XNET_ETHERNET_LINK_ bits for cable, speed and duplex
	long send_wanted;             // 0x218: output is waiting for the chip to free a block
	dword physical_offset;        // 0x21c: from the blocks to their physical addresses
	long send_count;              // 0x220: blocks in use
	long max_send_count;          // 0x224: with this many in use no further packet is begun; there is one block more, see chip_start
	s_chip_block *first_send;     // 0x228
	s_chip_block *last_send;      // 0x22c: last block of the send ring, inclusive
	s_chip_block *done_send;      // 0x230: next block to check for completion
	s_chip_block *next_send;      // 0x234: where the next packet starts
	s_packet_list chip_packets;   // 0x238: on their way out
	long receive_count;           // 0x240
	s_chip_block *first_receive;  // 0x244
	s_chip_block *last_receive;   // 0x248: last block of the receive ring, inclusive
	s_chip_block *next_receive;   // 0x24c
	HAL_SHUTDOWN_REGISTRATION shutdown;    // 0x250
	s_driver *driver;             // 0x260: other code that drives the network, or 0
	s_adapter adapter;            // 0x264
	s_ip_address address;         // 0x268
	dword mask;                   // 0x26c
	s_packet_list output;         // 0x270: packets that wait for the chip
	KDPC output_dpc;              // 0x278
	dword asked_address;          // 0x294: the address that arp_check listens for, 0 = none
	dword asked_strictly;         // 0x298: a match on the target address also counts as a reply
	s_neighbor *last_neighbor;    // 0x29c
	s_neighbor neighbors[k_neighbor_count];    // 0x2a0: one is at the place `address % 59` or up to four places after it
	s_timer neighbor_timer;       // 0x8a0
	s_capture *capture;           // 0x8b0
	void (__stdcall *other_packets)(void *data, dword size);    // 0x8b4: called for other Ethernet types with the frame and its byte count
	long packet_id;               // 0x8b8
	s_packet_list reassemblies;   // 0x8bc
	dword reassembly_count;       // 0x8c4
	byte search_state;            // 0x8c8: k_search_...
	byte state_repeats;           // 0x8c9: how often the present state was entered again
	byte search_attempts;         // 0x8ca: how many servers were looked for, or addresses chosen, since the search began
	byte pad_8cb;
	union
	{
		struct { byte state_flags_low, state_flags_high; };
		word state_flags;         // 0x8cc: k_search_...
	};
	word port;                    // 0x8ce: of the protected packets
	s_ip_address routers[k_most_routers];    // 0x8d0
	s_ip_address name_servers[k_most_name_servers];    // 0x8e0
	s_ip_address new_address;     // 0x8f0: this and the next three are what the search has found, until it has ended
	s_ip_address new_mask;        // 0x8f4
	s_ip_address new_name_servers[k_most_name_servers];    // 0x8f8
	s_ip_address new_routers[k_most_routers];    // 0x908
	s_mac port_router_mac;        // 0x918: of the router that passes forwarded_port on
	word forwarded_port;          // 0x91e: forwarded port in network order, unlike s_settings::port
	dword lease_start;            // 0x920: stack tick from which the next three intervals run
	dword renew_time;             // 0x924: seconds to renewal, rebinding and expiration, all from lease_start
	dword rebind_time;            // 0x928
	dword lease_time;             // 0x92c
	s_ip_address lease_server;    // 0x930
	s_mac lease_mac;              // 0x934
	char host_name[0x28];         // 0x93a
	char ppp_user[0x40];          // 0x962
	char ppp_password[0x40];      // 0x9a2
	char ppp_server_name[0x28];   // 0x9e2
	char ppp_service[0x28];       // 0xa0a
	s_ppp_offers *ppp_offers;     // 0xa34
	byte ppp_link;                // 0xa38: k_ppp_...: how far both sides agree on the link
	byte ppp_option_flags;        // 0xa39: k_ppp_without_..., k_ppp_wants_...
	byte ppp_id;                  // 0xa3a
	byte ppp_next_id;             // 0xa3b
	byte ppp_logon;               // 0xa3c: k_ppp_logon_...; nothing here reads it
	byte ppp_ip;                  // 0xa3d: as ppp_link, for the addresses
	word ppp_receive_size;        // 0xa3e: the largest packet that we take
	word ppp_send_size;           // 0xa40: that the server takes; nothing here reads it
	word pad_a42;
	dword ppp_magic;              // 0xa44
	dword ppp_remote_magic;       // 0xa48: the random number of the server; nothing here reads it
	s_mac ppp_old_mac;            // 0xa4c: of the session before
	word ppp_old_session;         // 0xa52
	s_mac ppp_mac;                // 0xa54
	word ppp_session;             // 0xa5a
	word ppp_type;                // 0xa5c: Ethernet type for PPP sessions, usual or alternate
	word pad_a5e;
	dword ppp_receive_time;       // 0xa60: stack tick of the last reception, initially set at startup of the link
	dword ppp_echo_time;          // 0xa64: stack tick of the last echo request
	s_timer state_timer;          // 0xa68
	dword link_state;             // 0xa78: k_link_ bits returned by get_state
	dword transaction;            // 0xa7c: number of our question to a DHCP or PPP server; it comes back in the answer
	LIST_ENTRY routes;            // 0xa80
	dword cached_destination;     // 0xa88
	s_route *cached_route;        // 0xa8c
	s_lookup *lookups;            // 0xa90
	s_probe_set *probe_sets;      // 0xa94
	byte key[k_key_size];         // 0xa98
	byte cipher_key[k_triple_des_key_size];    // 0xaa8
	s_block8 vector;              // 0xac0
	s_security_key *security_keys;    // 0xac8
	s_channel *channels;          // 0xacc
	s_channel *next_scanned;      // 0xad0
	word security_key_count;      // 0xad4
	word channel_number;          // 0xad6
	dword scan_count;             // 0xad8
	dword scan_delay;             // 0xadc
	LARGE_INTEGER system_time;    // 0xae0
	dword version_flags;          // 0xae8: which other versions of this title we have met on the network
	c_client *client;             // 0xaec: the online library
	dword logon_state;            // 0xaf0
	s_channel *server;            // 0xaf4: to the server of the logon
	void *logon_event;            // 0xaf8
	dword unknown_afc;            // nothing uses it
	s_user users[k_user_count];   // 0xb00: who is signed in
	union
	{
		byte changes[k_user_count];    // 0xd00: k_user_..._changed for each user, until the server has confirmed them
		dword any_change;
	};
	dword changes_number;         // 0xd04: of the packet that told them, 0 = not told yet
	dword notices_number;         // 0xd08: of the packet that brought the last notices; the next keep-alive message confirms it
	dword close_reason;           // 0xd0c: why the server of the logon has closed the channel
	dword send_rate;              // 0xd10: bits per second through online channels, 0 = no limit
	dword send_ahead;             // 0xd14: milliseconds: a packet that would not be through at that rate before this time is dropped
	dword send_done_milliseconds; // 0xd18: when the last packet will be through at that rate, in milliseconds as KeTickCount
	s_challenge *challenge;       // 0xd1c
	dword router_state;           // 0xd20: k_router_...
	dword router_time;            // 0xd24: when the second server was asked
	dword router_tries;           // 0xd28
	s_channel *router_channel;    // 0xd2c: to the second server
	word network_user_count;      // 0xd30: calls of XNetStartup without XNetCleanup
	word socket_user_count;       // 0xd32: the same for WSAStartup and WSACleanup
	word socket_count;            // 0xd34: sockets that have memory
	word next_port;               // 0xd36: next port to try in host order, wraps from k_last_free_port to k_first_free_port
	LIST_ENTRY sockets;           // 0xd38
	LIST_ENTRY closing_sockets;   // 0xd40
	HANDLE disk;                  // 0xd48
	dword pad_d4c;

	void *operator new(size_t size) throw();     // null if there is no memory: throw() says so, or a compiler may leave out the test for that
	c_stack();
	bool sockets_started() { return this != 0 && socket_user_count > 0; }
	__forceinline long socket_start_error() { return this == 0 || socket_user_count <= 0 ? WSANOTINITIALISED : 0; }
	// the port that others see: a given one or the one that the server has seen
	__forceinline const word *online_port(const s_channel *channel)
	{
		return forwarded_port != 0 && (state_flags_high & (k_search_port_is_good >> 8)) ? &forwarded_port : &channel->outside.port;
	}
	// the session with a service, or 0. The number comes by reference only for the compiler (docs/STEERED.md)
	__forceinline s_service_session *service_session(const dword &id) { return client != 0 ? client->network_get_session(id) : 0; }
	// the socket after this one, the first for 0; 0 at the end of the list
	__forceinline s_socket *next_socket(s_socket *socket)
	{
		s_socket *next = socket != 0 ? socket->next : (s_socket *)sockets.Flink;
		return next != (s_socket *)&sockets ? next : 0;
	}

	// ---- network_entries.cpp. The program's calls go through the functions call_... Those here check that the stack is started, then the
	// function without call_ does the work. Those in the files of the sockets check that the sockets are started, look at the handle and the
	// arguments, and do the rest themselves or with the functions for sockets, streams and datagrams
	long call_make_key(s_block8 *id, void *key);
	long call_add_key(const s_block8 *id, const void *key);
	long call_remove_key(const s_block8 *id);
	long call_random_bytes(void *data, dword size);
	long call_get_machine_id(const s_console_address *console, s_block8 *out);
	dword call_get_own_address(s_console_address *out);
	long call_free_lookup(const s_lookup_result *result);
	long call_listen(const s_block8 *key_id, const void *data, dword data_size, dword bits_per_second, dword flags);
	long call_free_probe(const s_probe_results *results);
	long call_configure(const s_settings *settings, dword start_flags);
	long call_get_state(s_network_state *state);
	long call_close_channel(dword address);
	long call_connect_channel(dword address);
	long call_get_channel_state(dword address);
	long probe_online_service(long unused, HANDLE event, s_probe_results **out);

	// ---- stack.cpp
	long start(s_start *start);
	void stop();
	void disconnect();
	void run();
	void set_flags(dword bits);
	void hold(long raise);

	// ---- stack_base.cpp
	long base_start(s_start *start);
	void base_stop();
	void free_challenge();
	void ticks_start();
	void ticks_stop();
	void tick();
	void timer_set(s_timer *timer, dword time);
	dword timer_set_before(s_timer *timer, dword delay);
	void *heap_allocate(dword size, dword tag);
	void *heap_allocate_zero(dword size, dword tag);
	void heap_free(void *data);
	void random_start(s_start *start);
	void random_bytes(void *data, dword size);
	dword random_dword();

	// ---- digests.cpp
	void cipher_run(dword encrypt, const void *key, dword key_size, const void *vector, void *data, dword size);

	// ---- packets.cpp
	s_packet *packet_allocate(dword tag, dword flags, dword size, dword clear_size, dword header, packet_callback release);
	void packet_free(s_packet *packet);
	void packet_drop(s_packet *packet);

	// ---- socket_calls.cpp. What the definitions leave without a name is not used: the sizes of addresses, flags of a call, completion
	// routines, and the number of buffers to receive into
	dword call_socket(long family, long type, long protocol);
	long call_closesocket(dword handle);
	long call_shutdown(dword handle, long how);
	long call_bind(dword handle, const s_socket_address *address, long size);
	long call_connect(dword handle, const s_socket_address *address, long size);
	long call_recv(dword handle, char *data, dword size, dword flags);
	long call_wsa_recv(dword handle, s_buffer *buffers, dword count, dword *bytes, dword *flags, s_overlapped *overlapped, void *completion);
	long call_recvfrom(dword handle, char *data, dword size, dword flags, s_socket_address *address, long *address_size);
	long call_wsa_recv_from(dword handle, s_buffer *buffers, dword count, dword *bytes, dword *flags, s_socket_address *address, long *size,
		s_overlapped *overlapped, void *completion);
	long call_send(dword handle, const char *data, dword size, dword flags);
	long call_wsa_send(dword handle, s_buffer *buffers, dword count, dword *bytes, dword flags, s_overlapped *overlapped, void *completion);
	long call_sendto(dword handle, char *data, dword size, dword flags, const s_socket_address *address, long address_size);
	long call_wsa_send_to(dword handle, s_buffer *buffers, dword count, dword *bytes, dword flags, const s_socket_address *address, long size,
		s_overlapped *overlapped, void *completion);
	long call_get_overlapped_result(dword handle, s_overlapped *overlapped, dword *bytes, long wait, dword *flags);
	long call_cancel_requests(dword handle);

	// ---- socket_options.cpp
	long call_getsockopt(dword handle, long level, long option, char *value, long *size);
	long call_setsockopt(dword handle, long level, long option, const char *value, long size);
	long call_ioctlsocket(dword handle, long command, dword *argument);
	long socket_set_sizes(s_socket *socket, long send_size, long receive_size);

	// ---- socket_select.cpp
	long call_select(long count, s_fd_set *read, s_fd_set *write, s_fd_set *except, const long *timeout);
	long select_add_set(s_fd_set *set, s_select_entry *entries, long count, dword events);
	dword socket_get_events(s_socket *socket, dword mask, long wait);
	long socket_wait(s_socket *socket, dword mask, long timeout);

	// ---- sockets.cpp
	s_socket *socket_allocate(long stream, long pooled);
	long socket_close(s_socket *socket, long now);
	void socket_free(s_socket *socket);
	void sockets_close_all();
	long socket_bind(s_socket *socket, s_port port);
	s_socket *socket_find(word port, dword remote_address, word remote_port, byte type, long open_only);
	long socket_receive(s_socket *socket, s_receive_request *request);
	long socket_send(s_socket *socket, s_send_request *request);
	long socket_keep_receive(s_socket *socket, s_receive_request *request);
	long socket_keep_send(s_socket *socket, s_send_request *request);
	void socket_finish_request(s_socket *socket, void *waiting, dword status);
	void socket_drop_all(s_socket *socket);
	void socket_drop_received(s_socket *socket);
	void sockets_drop_address(dword address);
	void sockets_drop_address(s_ip_address address);    // the same one, for a caller with a structure; see s_packet::set_ports

	// ---- tcp_connection.cpp
	void tcp_check_packet(s_packet *packet, s_ip_header *ip, s_tcp_header *tcp, dword size);
	void tcp_receive_packet(s_packet *packet, s_ip_header *ip, s_port source, s_port destination, s_tcp_fields *tcp, byte *data, dword size);
	long tcp_connect(s_socket *socket, dword address, s_port port, long answer);
	long tcp_send_syn(s_socket *socket, long answer);
	long tcp_receive_syn(s_socket *socket, const s_tcp_fields *tcp, const byte *options, dword size);
	void tcp_measure_round_trip(s_socket *socket);
	void tcp_connected(s_socket *socket, const s_tcp_fields *tcp);
	long tcp_accept(s_socket *socket, const s_tcp_fields *tcp, dword address, s_port port, const byte *options, dword size);
	s_socket *tcp_make_child(s_socket *socket);
	void tcp_close_children(s_socket *socket, dword count);
	long tcp_shutdown(s_socket *socket, long how, long quiet);
	long tcp_send_fin(s_socket *socket);
	void tcp_receive_fin(s_socket *socket, dword sequence);
	long tcp_close(s_socket *socket, long now);
	s_socket *tcp_break(s_socket *socket, dword status);
	void tcp_send_reset(s_socket *socket, s_ip_address address, word port, word remote_port, dword sequence, dword confirmed, byte flags);
	void tcp_send_socket_reset(s_socket *socket);
	void tcp_timer_due(s_timer *timer);

	// ---- tcp_data.cpp
	long tcp_send(s_socket *socket, s_send_request *request, long flags);
	s_packet *tcp_allocate_packet(s_socket *socket, dword address, word port, word remote_port, dword flags, dword size, dword header, packet_callback release);
	void tcp_queue_packet(s_socket *socket, s_packet *packet_, byte flags, dword size);
	long tcp_send_next(s_socket *socket);
	dword tcp_next_sequence(s_socket *socket);
	void tcp_send_packet(s_socket *socket, s_stream_packet *packet, long again);
	void tcp_packet_sent(s_packet *packet);
	s_socket *tcp_repeat(s_socket *socket);
	void tcp_repeat_early(s_socket *socket);
	long tcp_window_is_closed(s_socket *socket);
	void tcp_receive_ack(s_socket *socket, dword confirmed);
	s_socket *tcp_receive_data(s_socket *socket, const s_tcp_fields *tcp, byte *data, dword size);
	long tcp_clip_to_window(s_socket *socket, dword start, dword end, dword *from, dword *to);
	long tcp_read_options(const byte *start, dword total, dword *most);
	dword tcp_give_data(s_socket *socket, dword flags, const byte *data, dword size);
	dword tcp_fill_gap(s_socket *socket, dword sequence, s_segment *segment);
	void tcp_keep_early(s_socket *socket, dword sequence, s_segment *segment);
	void tcp_move_window(s_socket *socket, dword size);
	void tcp_send_ack(s_socket *socket);
	long tcp_receive(s_socket *socket, s_receive_request *request);
	dword tcp_read_segments(s_socket *socket, s_receive_request *request);

	// ---- udp.cpp
	void udp_check_packet(s_packet *packet, s_ip_header *ip, s_udp_header *udp, dword size);
	void udp_receive_packet(s_packet *packet, s_ip_header *ip, s_port source, s_port destination, const void *data, dword size,
		const void *clear, dword clear_size);
	void udp_deliver(s_socket *socket, s_ip_address address, word port, const void *data, dword size, const void *clear, dword clear_size, long split);
	long udp_receive(s_socket *socket, s_receive_request *request);
	long udp_send(s_socket *socket, s_send_request *request, long flags);
	long udp_connect(s_socket *socket, dword address, s_port port);
	long udp_shutdown(s_socket *socket, long how);

	// ---- ip.cpp
	void ip_receive_packet(s_packet *packet);
	void ip_receive_piece(s_packet *packet, s_ip_header *ip, dword header_size, dword size);
	void reassembly_free_all();
	void send_packet(s_packet *packet, s_route **route);
	void send_ip_packet(s_packet *packet, s_ip_address destination, byte protocol, s_route **route);
	void ip_begin_header(s_packet *packet, s_ip_address destination, byte protocol);
	void ip_send(s_packet *packet, s_route **cache);

	// ---- icmp.cpp
	void icmp_receive(s_packet *packet, s_ip_header *ip, void *data, dword size);

	// ---- routes.cpp
	s_route *route_find(s_ip_address destination);
	void route_add(s_ip_address destination, s_ip_address mask, s_ip_address gateway, word flags, word metric);
	void route_remove(s_route *route);
	void route_remove_all();
	void route_redirect(s_ip_address destination, s_ip_address source, s_ip_address gateway);
	void route_release(s_route *route);

	// ---- output.cpp
	void receive_packet(s_packet *packet, dword type);
	void output_add(s_packet *packet, s_ip_address next_hop);
	void output_request();
	void output_run();
	void output_send(s_packet *packet, const s_mac *to);
	long output_start(s_start *start);
	void output_halt();
	void output_stop();
	void capture_packet(s_packet *packet, long out);
	byte *capture_copy(byte *at, dword size, void *data, long out);

	// ---- arp.cpp
	s_neighbor *arp_find(s_ip_address address, long create);
	// the place of this function among the declarations decides two registers of udp_send, see docs/STEERED.md
	void udp_packet_sent(s_packet *packet);
	void arp_send(word operation, s_ip_address source, dword target, const s_mac *to);
	void arp_timer_due(s_timer *timer);
	void arp_receive(s_packet *packet);
	void arp_check(s_ip_address source, s_ip_address target, long strict);
	void arp_reset(long quiet);
	// the place of these functions among the declarations decides two registers of ip_receive_piece, see docs/STEERED.md
	void reassembly_free(s_packet *packet);
	void reassembly_timed_out(s_timer *timer);

	// ---- chip.cpp
	long chip_start(s_start *start);
	void chip_halt();
	void chip_stop();
	void chip_reset();
	void chip_enable();
	void chip_disable();
	byte chip_interrupt();
	void chip_run();
	void chip_check_cable(long link, long first);
	void chip_receive();
	long chip_has_room();
	void chip_send(s_packet *packet);
	void chip_finish_sent();
	void chip_flush();
	void chip_tick();
	void chip_set_mac(const s_mac *wanted);

	// ---- lookup.cpp
	long start_lookup(const char *name, HANDLE event, s_lookup_result **out);
	long free_lookup(const s_lookup_result *result);
	void lookup_ask(s_lookup *lookup);
	void lookup_receive(s_packet *packet, s_udp_header *udp, dword size);
	void lookup_timed_out(s_timer *timer);
	void lookup_finish(s_lookup *lookup, dword status);

	// ---- keys.cpp
	long make_key(s_block8 *id, void *key);
	long add_key(const s_block8 *id, const void *secret);
	long remove_key(const s_block8 *id);
	s_security_key *key_find(const s_block8 *id);
	void key_derive(const s_block8 *id, const void *secret, void *hash_key, dword hash_size, void *cipher_key, dword cipher_size);
	void channel_derive_keys(s_channel *channel, const s_console_address *own, const void *key, dword key_size,
		const byte *private_number, const byte *public_number, const byte *other_number, long initiator);
	void channel_derive_direct_keys(s_channel *channel, const void *key, dword key_size, byte *seed, dword seed_size, long initiator);
	void packet_vector(const s_block8 *vector, dword sequence, s_block8 *out);

	// ---- channels.cpp
	long security_start(s_start *start);
	void security_stop();
	long address_for_console(const s_console_address *console, const s_block8 *key_id, dword *out);
	long address_for_server(s_ip_address address, dword service_id, dword *out);
	long address_for_direct_server(const s_console_address *console, dword service_id, const s_block8 *key_id, dword *out);
	long console_for_address(dword address, s_console_address *console, s_block8 *id);
	long is_dead_address(dword address);
	long close_channel(dword address);
	long connect_channel(dword address);
	long get_channel_state(dword address);
	dword get_own_address(s_console_address *console);
	long get_machine_id(const s_console_address *console, s_block8 *out);
	s_channel *channel_allocate();
	s_channel *channel_new_console(const s_console_address *console, s_security_key *key);
	s_channel *channel_new_server(dword address, dword service_id);
	s_channel *channel_new_direct(const s_server_address *server, dword service_id, const s_security_key *key);
	void channel_free(s_channel *channel, dword reason);
	s_channel *channel_find(dword address);
	s_channel *channel_find_console(const s_console_address *console, const void *key_id);
	s_channel *channel_find_server(s_ip_address address, dword service_id, const s_service_session *session);
	s_channel *channel_find_direct(const s_server_address *server, dword service_id, const s_service_session *session);
	void channel_reset_times(s_channel *channel);
	void channel_connect(s_channel *channel);
	void channel_timed_out(s_timer *timer);
	void channel_opened(s_channel *channel, long tell);
	void channel_keep_packet(s_channel *channel, s_packet *packet);
	void channel_send_kept(s_channel *channel);
	void channel_close(s_channel *channel, dword reason);
	void channels_close(long online_only);
	void channels_scan();

	// ---- channel_messages.cpp
	void receive_open_message(s_packet *packet, s_ip_address address, s_port port, void *data, dword size);
	void channel_ask_console(s_channel *channel, long without_invitation);
	void receive_console_message(s_packet *packet, s_ip_address address, word port, void *data, dword size);
	void receive_invitation(s_packet *packet, s_ip_address address, word port, void *data, dword size);
	void channel_ask_server(s_channel *channel);
	void receive_server_answer(s_packet *packet, s_ip_address address, word port, void *data, dword size);
	void channel_ask_direct(s_channel *channel);
	void receive_direct_answer(s_packet *packet, s_ip_address address, word port, void *data, dword size);

	// ---- channel_packets.cpp
	void send_protected_packet(s_packet *packet, s_channel *channel, s_route **route);
	long packet_unprotect(s_packet *packet, dword address);
	void receive_protected_packet(s_packet *packet, s_ip_header *ip, s_udp_header *udp, dword size);
	void channel_send_message(s_channel *channel, word type, const void *data, dword size, const void *more, dword more_size);
	void channel_send_close(s_channel *channel, dword reason);
	void channel_send_echo(s_channel *channel);
	void channel_send_presence(s_channel *channel);
	void channel_renew(s_channel *channel);
	void receive_channel_message(s_packet *packet, s_channel *channel, dword sequence, void *data, dword size);

	// ---- logon.cpp
	void set_client(c_client *client);
	void log_on(dword address, const s_block8 *ids, HANDLE event_handle);
	void log_off();
	dword poll_logon(byte *own_id, dword *changed, dword *reason);
	long change_users(const qword *ids);
	void check_users_changed();
	long set_presence(dword index, dword state, const s_block8 *session_id, dword size, const void *data, long now);
	dword get_first_notice(dword index);
	long read_notices(dword index, dword *notices, dword count);
	long store_notices(dword index, const dword *notices, dword count);
	long add_notice_event(dword index, HANDLE handle);
	long remove_notice_event(dword index, dword number);
	void set_send_rate(dword rate, dword ahead);
	void read_system_time();
	void set_event_timer(s_event_timer *timer, HANDLE handle, dword delay);
	void event_timer_due(s_timer *timer);
	long test_router(dword other_address, long close);

	// ---- address.cpp
	long address_start();
	long configure(const s_settings *settings, dword start_flags);
	void address_reset();
	void address_stop();
	void address_set_state(byte state, long again);
	void address_timed_out(s_timer *timer);
	void address_settled();
	void address_taken(const s_mac *mac);
	void address_failed(dword reason);
	long get_state(s_network_state *state);
	long store_connection(s_settings *settings);
	long set_forwarded_port(s_settings *settings, word number);
	long copy_text(char *to, dword to_size, const char *from, dword from_size);
	long same_name_first_half(const char *a, dword a_size, const char *b, dword b_size);

	// ---- dhcp.cpp
	void dhcp_send();
	void dhcp_receive(s_packet *packet, s_udp_header *udp, dword size);

	// ---- ppp.cpp
	void ppp_next_state(byte state);
	void pppoe_send_discovery();
	void pppoe_receive(s_packet *packet, dword type);
	void pppoe_send_end(const s_mac *to, word type, word session);
	void ppp_end_session(const s_mac *to, word type, word session);
	void ppp_send_message(word protocol, byte code, byte id, const void *a, dword a_size, const void *b, dword b_size,
		const void *c, dword c_size, const void *d, dword d_size, const s_mac *to, word type, word session);
	void ppp_send_options();
	long ppp_handle_option(const byte *option, word protocol, byte code, byte **answer, long apply);
	void ppp_receive_options(s_packet *packet, word protocol);
	void ppp_send_password();
	void ppp_receive_password(s_packet *packet, word protocol);
	void ppp_tick();

	// ---- probes.cpp
	long start_probe(dword console_count, const s_console_address **consoles, const s_block8 **ids, const void **keys,
		dword address_count, const s_ip_address *addresses, const dword *services, dword answers, dword bits_per_second, dword flags,
		HANDLE event, s_probe_results **out);
	long free_probe(const s_probe_results *results);
	s_probe_set *probe_set_allocate(dword target_count, dword answers, dword bits_per_second, dword flags, void *event);
	void probe_set_free(s_probe_set *set);
	long probe_allocate_packet(dword size, packet_callback release, void *owner, s_packet **out);
	void probe_free_packet(s_packet *packet);
	void probe_set_event(s_probe_set *set);
	void read_time(int64 *time);
	dword microseconds_between(const int64 *time, const int64 *before);
	void probe_send_next(s_probe_set *set);
	void probe_set_state(s_probe_set *set, s_probe_target *target, byte state);
	void probe_send(s_probe_set *set, s_probe_target *target);
	void probe_send_invitation(s_probe_set *set, s_probe_target *target);
	void probe_send_in_channel(s_probe_set *set, s_probe_target *target);
	void probe_target_done(s_probe_set *set, s_probe_target *target);
	void probe_channel_changed(s_channel *channel);
	void probe_timer_due(s_timer *timer);
	void probe_packet_sent(s_packet *packet);

	// ---- probe_results.cpp
	void probe_receive_answer(s_packet *packet, s_ip_address address, word port, void *data, dword size);
	void probe_receive_channel_answer(s_packet *packet, s_channel *channel, void *data, dword size);
	void probe_receive_invitation(s_packet *packet, s_ip_address address, word port, void *data, dword size);
	void probe_fill_quality(s_probe_set *set, s_probe_target *target);
	dword probe_rate(s_probe_set *set, s_probe_target *target, long down);
	dword median(const dword *numbers, dword count);
	void sort(dword *numbers, long count);

	// ---- probe_listener.cpp
	long listen(const s_block8 *key_id, const void *data, dword data_size, dword bits_per_second, dword flags);
	void listener_free(s_listener *listener);
	void listener_receive_probe(s_packet *packet, s_ip_address address, word port, void *data, dword size);
	void listener_answer_next(s_listener *listener);
	void listener_send_answer(s_listener *listener, s_reply *reply);
	void listener_timer_due(s_timer *timer);
	void listener_packet_sent(s_packet *packet);
};

extern const int64 g_oldest_time;   // January 1, 2002: a clock or a saved lease with an older date does not count
extern KINTERRUPT g_chip_interrupt;    // of the network chip
extern long g_stack_lock;          // taken while the stack is started or stopped

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	int __cdecl memcmp(const void *, const void *, unsigned int);
	unsigned long __cdecl _byteswap_ulong(unsigned long);
	unsigned short __cdecl _byteswap_ushort(unsigned short);
}
#pragma intrinsic(memcpy, memset, memcmp, _byteswap_ulong, _byteswap_ushort)
#include "win32_functions.h"     // here and not at the top: see the end of this header

// The tags of memory, by which one can see later what a block is for. The kernel gets the whole tag; in memory it spells "NET" and one more
// letter or digit: 'aTEN' is "NETa". The stack's own heap keeps only the last two of these letters, "Ta" (s_heap_block::tag).
enum
{
	k_route_tag = '7TEN',
	k_datagram_socket_tag = '8TEN',
	k_received_tag = '9TEN',      // a datagram that waits in its socket
	k_stack_tag = 'DTEN',         // c_stack
	k_probe_packet_tag = 'FTEN',
	k_listener_tag = 'GTEN',
	k_probe_set_tag = 'HTEN',
	k_pppoe_tag = 'ITEN',         // packets of the search for a PPP server and of the end of a session
	k_ppp_offers_tag = 'JTEN',    // c_stack::ppp_offers
	k_ppp_control_tag = 'KTEN',
	k_stream_socket_tag = 'aTEN',
	k_received_segment_tag = 'bTEN',
	k_receive_request_tag = 'cTEN',
	k_send_request_tag = 'dTEN',
	k_heap_tag = 'eTEN',          // the memory of the stack's own heap
	k_select_tag = 'hTEN',        // all memory for one call of `select`
	k_arp_packet_tag = 'iTEN',
	k_dhcp_packet_tag = 'jTEN',
	k_icmp_packet_tag = 'kTEN',
	k_reassembly_tag = 'lTEN',
	k_tcp_packet_tag = 'mTEN',
	k_udp_packet_tag = 'nTEN',
	k_security_keys_tag = 'oTEN',
	k_channels_tag = 'pTEN',
	k_open_message_tag = 'qTEN',  // packets of the messages outside of a channel
	k_lookup_tag = 'tTEN',
	k_question_packet_tag = 'uTEN',    // questions to a name server
	k_channel_message_tag = 'vTEN',
};

// Takes memory from the kernel's pool and fills it with zeros; 0 if there is none. `tag`: k_..._tag.
__forceinline void *allocate_zero(dword size, dword tag)
{
	void *result = ExAllocatePoolWithTag(size, tag);
	if (result != 0)
		memset(result, 0, size);
	return result;
}

#include "kernel_functions.h"

// ---- functions that are no methods

#include "network_functions.h"        // the public ones. Not at the top: the number of declarations in front of c_stack counts (docs/STEERED.md, G)

extern "C" dword __stdcall checksum_add_3dfe90(dword sum, const void *data, dword size);   // checksum.asm: the 16 bit sum of the protocols
// network_entries.cpp
long __stdcall network_configure(const s_settings *settings, dword start_flags);
// stack_base.cpp
void __stdcall read_performance_counter(LARGE_INTEGER *counter);
dword __stdcall counter_to_microseconds(const int64 *difference);
// digests.cpp
void __stdcall sha1_digest(const void *a, dword a_size, const void *b, dword b_size, const void *c, dword c_size, void *out, dword out_size);
void __stdcall hmac_digest(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *out, dword out_size);
long __stdcall hmac_is_right(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, const void *expected,
	dword expected_size);
// packets.cpp
long __stdcall port_size(word a, word b);
long __stdcall attributes_are_whole(const s_attribute *attribute, dword size);
const s_attribute *__stdcall find_attribute(const s_attribute *attribute, dword size, word type);
// settings_disk.cpp
long __stdcall save_settings(s_settings *settings);
long __stdcall load_settings(s_settings *settings);
// socket_calls.cpp
s_socket *__stdcall acquire_socket(dword handle);

// Lets go of a socket that acquire_socket has given, so that another call can use it.
__forceinline void let_go(s_socket *socket)
{
	socket->signature = k_signature_free;
}
// sockets.cpp
dword __stdcall buffers_size(const s_buffer *buffers, dword count);
void __stdcall buffers_read(const s_buffer *buffers, dword count, dword offset, byte *destination, dword size);
// keys.cpp
long __stdcall is_weak_number(const byte *number);

// Turns a status into an error code of Windows, as report_error wants it. Returns 0 for a good status, 0 or more.
__forceinline long error_of(long status)
{
	return SUCCEEDED(status) ? 0 : RtlNtStatusToDosError(status);
}

// Gives an error to the thread, where WSAGetLastError finds it. Returns true if there was one.
__forceinline bool report_error(dword error)
{
	if (error == 0)
		return false;
	SetLastError(error);
	return true;
}

// Returns true if the sockets are started. If they are not, the thread gets the error.
__forceinline bool check_started(c_stack *stack)
{
	if (stack->sockets_started())
		return true;
	SetLastError(WSANOTINITIALISED);
	return false;
}

// Tells the address of the sender, if the caller asks for it.
__forceinline void tell_address(s_receive_request *request, s_ip_address address, word port)
{
	if (request->address != 0)
	{
		request->address->address = address.value;
		request->address->port = port;
	}
}

// ---- helpers for packets, timers and addresses

// Returns the size of an IP header in bytes, from s_ip_header::version.
__forceinline dword ip_header_size(dword version) { return (version & 0xf) * sizeof(dword); }

// Returns how many bytes of the fields of a protected packet lie in the padding of its secret part. The rest follows after that part.
__forceinline dword fields_in_padding(dword padding, dword fields_size) { return MIN(padding, fields_size); }

// Returns the size of a packet with its Ethernet header, and with that of PPP if it has one.
__forceinline dword raw_size(const s_packet *packet)
{
	return packet->size + HAS_FLAG(packet->flags, k_packet_ppp) * k_ppp_head_size + sizeof(s_ethernet_header);
}

// Makes a stopped timer. It must not be in the list: timer_set with k_never stops one that is. The same as s_timer::initialize; there are
// two of them because the original has the stores in both orders.
__forceinline void initialize_timer(s_timer *timer, timer_callback callback)
{
	timer->next = 0;
	timer->time = k_never;
	timer->callback = callback;
}

// Returns true if the bits of a mask are ones in front and zeros after.
__forceinline bool is_mask(dword mask)
{
	dword zeros = ~_byteswap_ulong(mask);
	return (zeros & (zeros + 1)) == 0;
}

// ---- helpers for channels

// Return how often a message is repeated, and how many seconds to wait for the answer.
__forceinline byte tries_of(c_stack *stack, const s_channel *channel)
{
	return channel->is_server ? stack->parameters.server_tries : stack->parameters.connect_tries;
}

__forceinline byte seconds_of(c_stack *stack, const s_channel *channel)
{
	return channel->is_server ? stack->parameters.server_seconds : stack->parameters.connect_seconds;
}

// Starts the time that the channel waits for the next answer.
__forceinline void start_channel_timer(c_stack *stack, s_channel *channel)
{
	dword now = stack->time;
	stack->timer_set(&channel->timer, now + SECONDS(seconds_of(stack, channel)));
}

// Returns the size with its padding: a whole number of blocks of the cipher.
__forceinline dword padded_size(dword size)
{
	return (size + sizeof(s_block8) - 1) & ~(sizeof(s_block8) - 1);
}

// ---- helpers for the search for an address

// Returns true for a hardware address of zeros, which means none.
__forceinline bool is_empty(const s_mac *mac)
{
	return *(dword *)mac == 0 && *(word *)(mac->bytes + 4) == 0;
}

// Gives up the address that was found and looks for a DHCP server.
__forceinline void discover_anew(c_stack *stack)
{
	stack->new_address.value = 0;
	stack->lease_server.value = 0;
	stack->address_set_state(k_search_discover, 0);
}

// ---- helpers for the two sides of the probes

// Returns true if the rate of a sender allows its next packets: their turn comes at the next tick at the latest. Then they can be sent at
// once, and the caller adds the time that they take. `last_end` is when the packets before them have been sent; `next` gets the time of their
// turn, which is that or now, whichever is later. All times are milliseconds as KeTickCount.
__forceinline bool is_turn(const c_stack *stack, dword last_end, dword &next)
{
	dword now = KeTickCount;
	next = last_end;
	dword limit = stack->last_tick_milliseconds + k_tick_milliseconds;
	if ((long)(next - now) < 0)
		next = now;
	return (long)(limit - next) >= 0;
}

// ---- helpers for sockets

// Returns the event behind the caller's handle, with a reference, or 0 if there is none.
__forceinline KEVENT *reference_event(HANDLE handle)
{
	void *object;
	if (handle != 0 && ObReferenceObjectByHandle(handle, &ExEventObjectType, &object) == 0)
		return (KEVENT *)object;
	return 0;
}

// Waits for an event, at most for a number of milliseconds; 0 stands for no limit. Returns the kernel's status: 0 if the event was set,
// STATUS_TIMEOUT if the time has run out.
__forceinline NTSTATUS wait_for_event(KEVENT *event, long milliseconds)
{
	LARGE_INTEGER time;
	time.QuadPart = MILLISECONDS_FROM_NOW((int64)milliseconds);
	return KeWaitForSingleObject(event, UserRequest, UserMode, 0, milliseconds != 0 ? &time : 0);
}

// Sets the values with which a stream begins. The rest comes with the connection.
__forceinline void begin_stream(c_stack *stack, s_socket *socket)
{
	socket->linger_time = stack->parameters.linger_seconds;
	socket->receive_segment_size = socket->send_segment_size = k_default_segment_size;
	socket->linger_on = 0;
	socket->unsent = 0;
	socket->slow_start_limit = socket->congestion_window = k_tcp_max_window;
	socket->round_trip = 0;
	socket->repeat_delay = socket->round_trip_variation = SECONDS(stack->parameters.first_repeat_seconds);
	LINK_INITIALIZE(&socket->children);
	socket->timer.initialize(&c_stack::tcp_timer_due);
}

// ---- helpers for streams

// Tell which of two sequence numbers is the earlier one. The numbers wrap around, so only their distance says it.
__forceinline bool is_before(dword a, dword b)
{
	return (long)(a - b) < 0;
}

__forceinline bool is_after(dword a, dword b)
{
	return (long)(a - b) > 0;
}

// Returns the packet that a link in s_socket::sending belongs to, or 0 at the end of the list.
__forceinline s_stream_packet *packet_or_none(LIST_ENTRY *entry, const LIST_ENTRY *list)
{
	return entry != list ? (s_stream_packet *)PACKET_OF_LINK(entry) : 0;
}

// Returns true while a channel is being opened: from the first message to the challenge of the server of the logon.
__forceinline bool is_connecting(const s_channel *channel)
{
	return channel->state >= k_channel_connecting && channel->state <= k_channel_challenged;
}

// Returns the first packet of the queue of a stream, or 0 if that is empty. It is the oldest one that is not confirmed, if it was sent already.
__forceinline s_stream_packet *first_packet(s_socket *socket)
{
	return packet_or_none(socket->sending.Flink, &socket->sending);
}

// Sets the time at which a stream that both sides have closed is freed: until then late packets may still come. An earlier time stays.
__forceinline void start_waiting(c_stack *stack, s_socket *socket)
{
	dword due = stack->time + SECONDS(stack->parameters.wait_seconds * 2);
	if (socket->close_time == 0 || due < socket->close_time)
		socket->close_time = stack->timer_set_before(&socket->timer, due - stack->time);
}

// ---- the sizes of the records, and the records of console_records.h. They are here at the end, because the number of declarations in front
// of a class decides registers in a few functions (docs/STEERED.md, G)
#include "layout_checks.h"
#include "console_records.h"
CHECK_SIZE(s_irql, 0x1);
CHECK_SIZE(s_block8, 0x8);
CHECK_SIZE(s_overlapped, 0x14);
CHECK_SIZE(s_buffer, 0x8);
CHECK_SIZE(s_socket_address, 0x10);
CHECK_SIZE(s_fd_set, 0x104);
CHECK_SIZE(s_request, 0x8);
CHECK_SIZE(s_receive_request, 0x1c);
CHECK_SIZE(s_send_request, 0x18);
CHECK_SIZE(s_timer, 0x10);
CHECK_SIZE(s_event_timer, 0x14);
CHECK_SIZE(s_port, 0x2);
CHECK_SIZE(s_packet, 0x28);
CHECK_SIZE(s_stream_packet, 0x38);
CHECK_SIZE(s_packet_list, 0x8);
CHECK_SIZE(s_mac, 0x6);
CHECK_SIZE(s_neighbor, 0x18);
CHECK_SIZE(s_ip_address, 0x4);
CHECK_SIZE(s_service_session, 0xdc);
CHECK_SIZE(c_client, 0x1);
CHECK_SIZE(s_socket, 0xe8);
CHECK_SIZE(s_parameters, 0x4c);
CHECK_SIZE(s_start, 0x28);
CHECK_SIZE(s_noise, 0x8);
CHECK_SIZE(s_received, 0x18);
CHECK_SIZE(s_segment, 0x18);
CHECK_SIZE(s_capture, 0x10);
CHECK_SIZE(s_ip_header, 0x14);
CHECK_SIZE(s_udp_header, 0x8);
CHECK_SIZE(s_secure_header, 0xc);
CHECK_SIZE(s_tcp_fields, 0x10);
CHECK_SIZE(s_tcp_header, 0x14);
CHECK_SIZE(s_pseudo_header, 0xc);
CHECK_SIZE(s_ethernet_header, 0xe);
CHECK_SIZE(s_pppoe_message, 0x9);
CHECK_SIZE(s_open_packet, 0x20);
CHECK_SIZE(s_trailer, 0xc);
CHECK_SIZE(s_title, 0x8);
CHECK_SIZE(s_attribute, 0x4);
CHECK_SIZE(s_console_address, 0x24);
CHECK_SIZE(s_server_address, 0xc);
CHECK_SIZE(s_security_key, 0xf4);
CHECK_SIZE(s_direction_keys, 0x30);
CHECK_SIZE(s_channel, 0x130);
CHECK_SIZE(s_key_message, 0x80);
CHECK_SIZE(s_invite_message, 0x2e);
CHECK_SIZE(s_probe_message, 0x4e);
CHECK_SIZE(s_reply_message, 0x28);
CHECK_SIZE(s_chip_block, 0x8);
CHECK_SIZE(s_driver, 0x10);
CHECK_SIZE(s_wire_name, 0x100);
CHECK_SIZE(s_lookup_result, 0x28);
CHECK_SIZE(s_lookup, 0x48);
CHECK_SIZE(s_quality, 0x18);
CHECK_SIZE(s_probe_results, 0x20);
CHECK_SIZE(s_probe, 0x28);
CHECK_SIZE(s_probe_target, 0xac);
CHECK_SIZE(s_probe_group, 0x10);
CHECK_SIZE(s_probe_set, 0x80);
CHECK_SIZE(s_reply, 0x38);
CHECK_SIZE(s_owned_packet, 0x1c);
CHECK_SIZE(s_listener, 0x78);
CHECK_SIZE(s_route, 0x1c);
CHECK_SIZE(s_user, 0x80);
CHECK_SIZE(s_challenge, 0xa54);
CHECK_SIZE(s_ppp_offer, 0x18c);
CHECK_SIZE(s_ppp_offers, 0x190);
CHECK_SIZE(s_network_state, 0x3a);
CHECK_SIZE(s_version, 0x190);
CHECK_SIZE(s_select_entry, 0x14);
CHECK_SIZE(s_settings, 0x1ec);
CHECK_SIZE(s_heap_block, 0x20);
CHECK_SIZE(s_adapter, 0x4);
CHECK_SIZE(c_stack, 0xd50);
