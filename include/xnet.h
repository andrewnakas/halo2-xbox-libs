// The network library: the stack object, sockets, packets, timers. Used by every file of src/xnet.
#pragma once
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>

// error codes of the socket interface, and the same as NTSTATUS-like values inside the stack
enum
{
	k_error_access = 0x271d,          // 10013
	k_error_fault = 0x271e,           // 10014
	k_error_invalid = 0x2726,         // 10022
	k_error_would_block = 0x2733,     // 10035
	k_error_not_socket = 0x2736,      // 10038
	k_error_protocol_option = 0x273a, // 10042
	k_error_no_buffers = 0x2747,      // 10055
	k_error_not_connected = 0x2749,   // 10057
	k_error_not_started = 0x276d,     // 10093
	k_error_pending = 0x3e5,          // 997
};
#define NET_ERROR(code) ((long)(0x80070000 | (code)))
#define k_status_pending ((dword)0x800703e5)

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

// one more; returns the new value
inline long increment(long *number)
{
	__asm
	{
		mov eax, 1
		mov ecx, number
		xadd [ecx], eax
		inc eax
	}
}

// marks a free socket as in use; returns what the signature was
inline dword acquire_signature(dword *signature)
{
	__asm
	{
		mov eax, 0x2b434f53
		mov ecx, signature
		mov edx, 0x2a434f53
		cmpxchg [ecx], edx
	}
}

// work at dispatch level; a structure, so that the byte lies at the start of its stack slot
struct s_irql
{
	KIRQL value;
	void raise() { value = KeRaiseIrqlToDpcLevel(); }
	void lower() { KfLowerIrql(value); }
};

// macros: retail reaches a link inside a structure through the structure, not through a pointer to the link
#define LINK_INITIALIZE(head) ((head)->Flink = (head)->Blink = (head))
#define LINK_REMOVE(entry) \
	{ \
		LIST_ENTRY *next_ = (entry)->Flink; \
		LIST_ENTRY *previous_ = (entry)->Blink; \
		previous_->Flink = next_; \
		next_->Blink = previous_; \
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
#define LINK_INSERT_LAST(head, entry) \
	{ \
		LIST_ENTRY *head_ = (head); \
		LIST_ENTRY *previous_ = head_->Blink; \
		(entry)->Flink = head_; \
		(entry)->Blink = previous_; \
		previous_->Flink = (entry); \
		head_->Blink = (entry); \
	}

struct s_overlapped               // the caller's request block
{
	void *request;                // while it waits
	dword flags;                  // 0x4
	dword bytes;                  // 0x8
	dword status;                 // 0xc
	HANDLE event;                 // 0x10
};

struct s_buffer { dword size; char *data; };
struct s_address { short family; word port; dword address; byte zero[8]; };
struct s_fd_set { dword count; dword sockets[64]; };

struct s_receive_request          // 0x1c bytes
{
	KEVENT *event;
	s_overlapped *overlapped;     // 0x4
	dword flags;                  // 0x8
	dword *bytes;                 // 0xc
	char *data;                   // 0x10
	dword size;                   // 0x14
	s_address *address;           // 0x18
};

struct s_send_request             // 0x18 bytes
{
	KEVENT *event;
	s_overlapped *overlapped;     // 0x4
	s_buffer *buffers;            // 0x8
	dword buffer_count;           // 0xc
	dword size;                   // 0x10
	s_address *address;           // 0x14
};

struct __single_inheritance c_stack;
struct s_timer;
struct s_packet;
typedef void (c_stack::*timer_callback)(s_timer *);
typedef void (c_stack::*packet_callback)(s_packet *);

// calls back at `time`; kept in a list sorted by time
struct s_timer
{
	s_timer *next;
	s_timer *previous;            // 0x4
	dword time;                   // 0x8
	timer_callback callback;      // 0xc

	void initialize(timer_callback function)
	{
		time = 0xffffffff;
		next = 0;
		callback = function;
	}
};

struct s_port
{
	word value;
	s_port() {}
	s_port(word port) : value(port) {}
};

struct s_socket;
struct s_segment;
struct s_packet                   // the header of every packet buffer
{
	byte *data;                   // 0x0
	word size;                    // 0x4
	word field_6;
	dword flags;                  // 0x8
	s_packet *next;               // 0xc
	packet_callback release;      // 0x10
	union
	{
		LIST_ENTRY link;          // 0x14: in s_socket::sending
		byte timer_data[0x10];    // 0x14: a s_timer
		struct
		{
			byte unknown_14[8];
			s_socket *socket;     // 0x1c: that sent it
			dword data_size;      // 0x20
		};
	};
	long references;              // 0x24

	__forceinline long has_datagram() const { return (flags & 7) == 3 || (flags & 7) == 6; }
	__forceinline long has_stream() const { return (flags & 7) == 2 || (flags & 7) == 5; }
	s_timer *timer() { return (s_timer *)timer_data; }
	void function_3cfd9b(dword *size, dword *padding, dword *common, dword *extra, dword *rest, byte *code, byte *units);
	byte *function_3d03ea();
	byte *function_3d03fe();
	void function_3d040e(word source, word destination);
	void function_3d040e(s_port source, s_port destination);   // the same one: its callers pass structures
	byte *function_3d0501();
	byte *function_3d0542();
	byte *function_3d0821();
};

struct s_stream_packet : s_packet // 0x38 bytes: in s_socket::sending of a stream
{
	dword sequence;               // 0x28
	dword end_sequence;           // 0x2c
	word tries;                   // 0x30
	byte stream_flags;            // 0x32
	byte header_size;             // 0x33
	dword send_time;              // 0x34
};

struct s_packet_list
{
	s_packet *head;
	s_packet *tail;

	void function_3cfe7d(s_packet *packet);
	void function_3cfe92(s_packet *packet);
	s_packet *function_3cfeae();
	void function_3cfec2(s_packet *packet);
	void function_3d057e(s_packet_list *other);
	void function_3d05a7(c_stack *stack);
	void function_3d05c4(c_stack *stack);
};

enum                              // s_socket::flags
{
	_socket_pooled = 1,           // the memory comes from the stack's own heap
	_socket_stream = 2,
	_socket_raw = 4,
	_socket_send_closed = 8,
	_socket_receive_closed = 0x10,
	_socket_bound = 0x20,
	_socket_connected = 0x40,
};

enum                              // s_socket::signature
{
	k_socket_free = 0x2b434f53,
	k_socket_in_use = 0x2a434f53,
	k_socket_closed = 0x2d636f73,
};

#pragma pack(push, 1)
struct s_mac { byte bytes[6]; };
#pragma pack(pop)

// elements of arrays in the stack; their constructors do nothing (one function in retail)
struct s_stack_entry              // 0x18 bytes: the hardware address of a neighbour
{
	union
	{
		byte unknown_00[0x18];
		struct
		{
			dword address;
			dword time;           // 0x4: of the next step
			s_packet_list waiting; // 0x8
			s_mac mac;            // 0x10
			word state;           // 0x16: 0 = free, 1 = known, 2 = silent, 3 and more = asked
		};
	};
	__declspec(noinline) s_stack_entry() {}
};
struct s_ip_address               // in network order: the low byte is the first number
{
	dword value;

	__declspec(noinline) s_ip_address() {}
	__forceinline long class_a() const { return (value & 0x80) == 0; }
	__forceinline long class_b() const { return (value & 0xc0) == 0x80; }
	__forceinline long class_c() const { return (value & 0xe0) == 0xc0; }
	__forceinline long multicast() const { return (value & 0xf0) == 0xe0; }
	bool host_or_none() const { return value == 0 || (value & 0xff) != 0; }
	s_ip_address(dword address) : value(address) {}
	void function_3d05e3(dword *mask);
	s_ip_address function_3d05e3();   // the same one
	long function_3d0846();
};
// @symbol ??0s_stack_entry@@QAE@XZ 0x3cd272
// @symbol ??0s_ip_address@@QAE@XZ 0x3cd272
// @symbol ??_H@YGXPAXIHP6EPAX0@Z@Z 0x020670

struct s_client_session           // what the online library knows about a service
{
	byte private_number[0x60];
	byte public_number[0x60];     // 0x60
	byte key[16];                 // 0xc0
	dword field_d0;
	dword ticket_size;            // 0xd4
	dword field_d8;
};

struct c_client
{
	s_client_session *network_get_session(dword id);
	long network_make_request(dword id, void *time, void *digest, dword digest_size, void *ticket, dword *ticket_size);
	long network_check_reply(dword id, const void *times, dword count, void *digest, dword digest_size, const void *answer, dword answer_size);
	dword network_get_service_address(long user);
};

struct s_socket                   // 0x60 bytes, 0xe8 for a stream
{
	s_socket *next;
	s_socket *previous;           // 0x4
	dword signature;              // 0x8: free, in use, closed
	dword flags;                  // 0xc
	KEVENT event;                 // 0x10
	s_receive_request *receive;   // 0x20
	LIST_ENTRY received;          // 0x24
	dword received_size;          // 0x2c
	s_send_request *send;         // 0x30
	LIST_ENTRY sending;           // 0x34
	dword sending_size;           // 0x3c
	NTSTATUS status;              // 0x40
	s_ip_address remote_address;  // 0x44
	word remote_port;             // 0x48
	word port;                    // 0x4a
	void *field_4c;               // 0x4c
	long send_timeout;            // 0x50
	long receive_timeout;         // 0x54
	long send_size;               // 0x58
	long receive_size;            // 0x5c
	// streams only
	s_socket *field_60;           // the listening socket that made this one
	LIST_ENTRY field_64;          // sockets that it made and that nobody took yet
	s_timer timer;                // 0x6c
	byte state;                   // 0x7c
	byte field_7d;                // how many it made
	byte field_7e;                // how many it may make
	byte field_7f;                // repeated answers
	union
	{
		dword linger;             // 0x80
		struct { word linger_on, linger_time; };
	};
	union
	{
		dword field_84;
		s_stream_packet *unsent;  // 0x84: the first one that has not been sent
	};
	union
	{
		dword field_88;
		dword unanswered;         // 0x88: bytes that we have not confirmed
	};
	union
	{
		dword field_8c;
		dword connect_time;       // 0x8c
	};
	union
	{
		dword field_90;
		dword repeat_time;        // 0x90
	};
	dword close_time;             // 0x94
	union
	{
		byte unknown_98[0xb4 - 0x98];
		struct
		{
			dword first_sequence; // 0x98
			dword confirmed;      // 0x9c: by the other side
			dword send_next;      // 0xa0
			dword send_end;       // 0xa4: behind everything that waits
			dword window_sequence; // 0xa8: of the message with the last window
			dword window_start;   // 0xac
			dword send_window;    // 0xb0
		};
	};
	dword field_b4;               // how much may be on its way
	dword field_b8;               // up to here it doubles
	dword field_bc;               // most data in a packet that we send
	union
	{
		byte unknown_c0[0xcc - 0xc0];
		struct
		{
			dword remote_sequence; // 0xc0: its first one
			dword receive_next;   // 0xc4
			dword receive_window; // 0xc8
		};
	};
	dword field_cc;               // most data in a packet that we receive
	union
	{
		byte unknown_d0[4];
		dword window_step;        // 0xd0: smaller changes of the window are not told
	};
	dword field_d4;               // time of an answer: middle (3 bits behind the point)
	dword field_d8;               // its spread (2 bits)
	dword field_dc;               // time until something is sent again
	union
	{
		byte unknown_e0[8];
		struct
		{
			dword measured_sequence; // 0xe0
			dword measured_time;  // 0xe4
		};
	};

	void function_3cd7e7(dword mask, dword bits);
	void function_3dd29e(s_socket *child);
	void function_3dd2c2(s_segment *segment, s_segment *after);
	void function_3dd87b(s_socket *child);
	s_socket *function_3dd8e5();
	__forceinline long closed_status() { return FAILED(status) ? status : NET_ERROR(0x274a); }

	void set(dword bits) { function_3cd7e7(0xffffffff, bits); }
	void clear(dword bits) { function_3cd7e7(~bits, 0); }
	void change(dword mask, dword bits) { function_3cd7e7(~mask, bits & mask); }
};

struct s_parameters               // 0x4c bytes: the settings of the stack
{
	byte field_4;
	byte field_5;
	byte heap_pages;              // 0x6
	byte field_7;
	byte field_8;
	byte field_9;
	byte max_sockets;             // 0xa
	byte receive_kilobytes;       // 0xb
	byte send_kilobytes;          // 0xc
	byte max_security_keys;       // 0xd
	byte max_channels;            // 0xe
	byte probe_data_size;         // 0xf: in units of 4 bytes
	byte max_sends;               // 0x10: blocks of the chip
	byte ask_tries;               // 0x11: for an address
	byte ask_seconds;             // 0x12
	union
	{
		byte unknown_13[2];
		struct
		{
			byte neighbour_minutes;   // 0x13: how long the address of a neighbour is kept
			byte silent_minutes;      // 0x14: how long one that did not answer is not asked again
		};
	};
	byte reassembly_seconds;      // 0x15
	byte service_type;            // 0x16
	byte time_to_live;            // 0x17
	byte lease_attempts;          // 0x18: how often a lease is asked for from the start
	byte offer_tries;             // 0x19
	byte reboot_tries;            // 0x1a: with the address of the last time
	byte request_tries;           // 0x1b
	byte inform_tries;            // 0x1c
	byte lease_seconds;           // 0x1d: between the messages for a lease
	byte unknown_1e;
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
	byte ppp_lost_time;           // 0x2c: in units of 10 seconds
	byte guess_attempts;          // 0x2d: of an address of our own
	byte guess_tries;             // 0x2e
	byte guess_time;              // 0x2f: in ticks
	byte check_time;              // 0x30: in ticks
	byte unknown_31;
	byte max_send_kilobytes;      // 0x32
	byte max_receive_kilobytes;   // 0x33
	union
	{
		byte unknown_34[2];
		struct
		{
			byte wait_seconds;        // 0x34: half of the time that a closed stream waits for late packets
			byte start_seconds;       // 0x35: of a new stream
		};
	};
	byte field_36;
	byte field_37;
	byte field_38;
	union
	{
		byte unknown_39[3];
		struct
		{
			byte min_repeat_seconds;  // 0x39
			byte max_repeat_seconds;  // 0x3a
			byte min_wait_seconds;    // 0x3b: while the other side has no room
		};
	};
	byte connect_tries;           // 0x3c
	byte connect_seconds;         // 0x3d
	byte server_tries;            // 0x3e: the same for the gateway of the online service
	byte server_seconds;          // 0x3f
	byte lookup_tries;            // 0x40: of a name
	byte lookup_seconds;          // 0x41
	byte scan_seconds;            // 0x42: time in which all channels are looked at once
	byte keep_alive_seconds;      // 0x43
	byte lost_time;               // 0x44: in units of 10 seconds
	byte max_replies;             // 0x45: consoles that a listener answers at the same time
	byte unknown_46;
	byte listen_kilobits;         // 0x47
	byte reply_seconds;           // 0x48
	byte unknown_49;
	byte probe_seconds;           // 0x4a: first message of a probe
	byte probe_tries;             // 0x4b
	byte data_seconds;            // 0x4c: the messages with data
	byte data_tries;              // 0x4d
	byte unknown_4e;
	byte last_tries;              // 0x4f
};

struct s_noise                    // where bytes are collected
{
	byte *data;
	dword left;

	void function_3dd023(const void *from, dword size);
};

struct s_received                 // data waiting in a datagram socket
{
	LIST_ENTRY link;
	dword size;                   // 0x8
	dword address;                // 0xc
	word port;                    // 0x10
	word unknown_12;
	byte data[1];                 // 0x14
};

struct s_segment                  // data waiting in a stream socket
{
	LIST_ENTRY link;
	dword size;                   // 0x8
	dword end_sequence;           // 0xc
	word start;                   // 0x10: of the data, from the start of this structure
	byte flags;                   // 0x12
	byte unknown_13;
	byte data[1];                 // 0x14
};

struct s_capture                  // a ring that keeps the last packets
{
	dword size;
	byte *first;                  // 0x4
	byte *end;                    // 0x8
	dword free;                   // 0xc; the ring lies behind it
};

#pragma pack(push, 1)
struct s_ip_header
{
	byte version;                 // version and size
	byte service_type;            // 0x1
	word size;                    // 0x2: in network order, as the others
	word id;                      // 0x4
	word fragment;                // 0x6
	byte time_to_live;            // 0x8
	byte protocol;                // 0x9
	word checksum;                // 0xa
	s_ip_address source;          // 0xc
	s_ip_address destination;     // 0x10
};
struct s_udp_header { word source, destination, size, checksum; };
struct s_tcp_fields
{
	dword sequence;
	dword acknowledge;            // 0x4
	byte offset;                  // 0x8: size of the header in the high half
	byte flags;                   // 0x9
	word window;                  // 0xa
	word checksum;                // 0xc
	word urgent;                  // 0xe
};
struct s_tcp_header { s_port source, destination; s_tcp_fields fields; };
struct s_pseudo_header { dword source, destination; byte zero, protocol; word size; };
struct s_ethernet_header { s_mac destination, source; word type; };
struct s_ppp_header              // in front of the packet when the link is made by PPP over ethernet
{
	s_ethernet_header ethernet;
	byte version;                 // 0xe
	byte code;                    // 0xf
	word session;                 // 0x10
	word size;                    // 0x12
	word protocol;                // 0x14
};
struct s_trailer                  // at the end of a protected packet
{
	word sequence;                // low half
	union
	{
		byte digest[10];          // 0x2
		struct { word sequence_high; dword index; dword zero; } signed_part;   // instead of the digest while it is computed
	};
};
#pragma pack(pop)

struct s_attribute;               // type and size, then the content: a part of a message
struct s_driver;
struct s_chip_block;
struct s_lookup;
struct s_probe_set;
struct s_listener;

struct s_console_address          // 0x24 bytes: how to reach another console
{
	dword address;
	dword online_address;         // 0x4
	word online_port;             // 0x8
	s_mac mac;                    // 0xa
	byte online_id[20];           // 0x10
};

struct s_block8 { dword low, high; };
struct s_server_address { dword id; dword address; word port; };

struct s_security_key             // 0xf4 bytes: an entry of c_stack::security_keys
{
	s_block8 id;
	byte key[16];                 // 0x8
	byte cipher_key[24];          // 0x18
	byte private_number[0x60];    // 0x30
	byte public_number[0x60];     // 0x90
	void *field_f0;
};

struct s_direction_keys { byte hash_key[16]; byte cipher_key[24]; s_block8 vector; };

enum                              // s_channel::state
{
	_channel_free = 0,
	_channel_closed = 1,
	_channel_new = 2,
	_channel_connecting = 3,
	_channel_answering = 4,
	_channel_challenged = 5,
	_channel_open = 6,
	_channel_renewing = 8,
};

enum                              // s_channel::flags
{
	_channel_local = 1,       // to a console on the same network
	_channel_online = 2,      // to a console through the online service
	_channel_server = 4,      // to a server
	_channel_closing = 8,     // the other side has been told
	_channel_bit_10 = 0x10,
	_channel_direct = 0x20,   // to a server at a given address
};

#pragma pack(push, 2)
struct s_channel              // 0x130 bytes: an entry of c_stack::channels
{
	union
	{
		word flags;
		struct { word is_local : 1; word is_online : 1; word is_server : 1; word is_closing : 1; };
	};
	byte state;                   // 0x2
	byte tries;                   // 0x3
	dword address;                // 0x4: made up; the program names the other side with it
	dword remote_index;           // 0x8: the address that the other side uses
	dword field_c;
	dword field_10;
	dword sent_count;             // 0x14
	dword receive_time;           // 0x18
	dword send_time;              // 0x1c
	dword keep_alive_time;        // 0x20
	dword keep_alive_delay;       // 0x24
	dword lost_delay;             // 0x28
	s_packet_list waiting;        // 0x2c: packets that wait for the connection
	s_timer timer;                // 0x34
	s_block8 nonce;               // 0x44
	s_block8 remote_nonce;        // 0x4c
	s_direction_keys receive;     // 0x54
	word receive_key_size;        // 0x84
	s_direction_keys send;        // 0x86
	word send_key_size;           // 0xb6
	s_ip_address remote_address;  // 0xb8
	word remote_port;             // 0xbc
	word unknown_be;
	union
	{
		s_security_key *key;      // 0xc0
		dword client_id;          // 0xc0: for a server
	};
	union
	{
		s_console_address console;    // 0xc4
		struct { byte online_id[20]; dword address; word port; } outside;   // 0xc4: this console, seen by the server
		struct { byte unknown_c4[0x24]; int64 time; } peer;                 // 0xe8: time of the last message
		struct { byte unknown_c4[0x1c]; dword count; dword unknown_e4; s_block8 times[8]; } server;  // 0xe0
	};
	dword field_128;
	const s_block8 *ticket_id;    // 0x12c
};
#pragma pack(pop)

struct s_key_message              // 0x80 bytes, attributes follow: 0x5800 asks for a channel, 0x5801 answers
{
	word type;
	word size;                    // 0x2
	word field_4;
	word field_6;
	s_block8 key_id;              // 0x8
	dword index;                  // 0x10: address of the channel on the side that asks
	dword remote_index;           // 0x14: on the other side
	s_block8 nonce;               // 0x18
	s_block8 remote_nonce;        // 0x20
	int64 time;                   // 0x28
	s_block8 vector;              // 0x30: from here on encrypted
	s_console_address consoles[2];   // 0x38: the side that asks first
};

#pragma pack(push, 2)
struct s_invite_message           // 0x2e bytes: 0x5804 goes by way of the server, 0x5805 comes back directly
{
	word type;
	word size;                    // 0x2
	word field_4;
	word flags;                   // 0x6
	s_block8 key_id;              // 0x8
	s_block8 nonce;               // 0x10
	dword index;                  // 0x18
	dword address;                // 0x1c
	word port;                    // 0x20
	byte digest[12];              // 0x22
};
#pragma pack(pop)

struct s_chip_block { dword address; dword control; };

// other code that drives the network
struct s_driver
{
	virtual void function_00();
	virtual long start(dword receives, dword sends, s_mac *mac, dword *flags);
	virtual void run(void *adapter);
	virtual void stop();
	virtual void function_10();
	virtual void send(s_packet *packet, void *data, dword size);
	virtual long send_ready();
	virtual void set_mac(const s_mac *mac, const s_mac *old);
	virtual void flush();
	dword magic;                  // 0x4
	dword more_magic;             // 0x8
	dword version;                // 0xc
};

struct s_wire_name                // a name as it stands in a message: size and letters, size and letters, 0
{
	byte labels[256];

	s_wire_name() { labels[0] = 0; }
	long function_3d6b06(const char *name);
	const byte *function_3d6b8c(const void *message, const byte *end, const byte *from);
	dword function_3d6c63();
	long function_3d6c7a(const byte *other);
};

struct s_lookup_result { dword status; dword count; dword addresses[8]; };

struct s_lookup                   // 0x48 bytes and the name behind it: a question to the name servers
{
	s_lookup *next;
	s_timer timer;                // 0x4
	s_wire_name *name;            // 0x14
	byte tries;                   // 0x18
	byte waiting;                 // 0x19
	word id;                      // 0x1a
	KEVENT *event;                // 0x1c
	s_lookup_result result;       // 0x20: what the caller sees
};

struct s_quality                  // 0x18 bytes: what the caller sees of one target
{
	byte flags;
	byte unknown_01;
	word sent;                    // 0x2
	word received;                // 0x4
	word data_size;               // 0x6
	byte *data;                   // 0x8
	word best_time;               // 0xc: milliseconds
	word middle_time;             // 0xe
	dword up_rate;                // 0x10
	dword down_rate;              // 0x14
};

struct s_probe                    // 0x28 bytes: times of one pair of messages
{
	int64 sent_time;
	int64 first_time;             // 0x8: when the answers came
	int64 second_time;            // 0x10
	dword times[2];               // 0x18
	dword down_gap;               // 0x20
	dword up_gap;                 // 0x24
};

struct s_probe_target             // 0xac bytes
{
	LIST_ENTRY link;
	dword time;                   // 0x8
	byte state;                   // 0xc
	byte tries;                   // 0xd
	word port;                    // 0xe
	dword address;                // 0x10
	long through;                 // 0x14: 1 = the probes go through a channel
	s_block8 key_id;              // 0x18
	byte key[16];                 // 0x20
	byte cipher_key[24];          // 0x30
	union
	{
		s_console_address console;    // 0x48
		struct
		{
			byte unknown_48[10];
			s_mac mac;            // 0x52
			byte online_id[20];   // 0x58
		};
	};
	byte coded_address[0x24];     // 0x6c
	dword coded_zero;             // 0x90
	s_channel *channel;           // 0x94
	dword unknown_98;
	byte *data;                   // 0x9c
	dword sent;                   // 0xa0
	dword received;               // 0xa4
	s_probe *probes;              // 0xa8
};

struct s_probe_group { dword value; dword count; qword distance; };

struct s_probe_set                // measures the way to several consoles or services
{
	s_probe_set *next;
	s_block8 id;                  // 0x4
	KEVENT *event;                // 0xc
	dword flags;                  // 0x10
	LIST_ENTRY ready;             // 0x14
	LIST_ENTRY waiting;           // 0x1c: sorted by time
	s_timer timer;                // 0x24
	dword bits_per_second;        // 0x34
	dword next_tick;              // 0x38
	s_packet *server_packet;      // 0x3c
	s_packet *packet;             // 0x40
	s_packet *second_packet;      // 0x44
	dword target_count;           // 0x48
	s_probe_target *targets;      // 0x4c
	dword field_50;
	dword probe_count;            // 0x54
	dword *times;                 // 0x58: room to sort
	s_probe_group *groups;        // 0x5c
	dword result_count;           // 0x60: from here on what the caller sees
	dword pending;                // 0x64
	s_quality results[1];         // 0x68
};

struct s_reply                    // 0x38 bytes: a console that asked
{
	LIST_ENTRY link;
	dword time;                   // 0x8
	dword unknown_0c;
	int64 first_time;             // 0x10
	int64 second_time;            // 0x18
	s_block8 set_id;              // 0x20
	word target;                  // 0x28
	byte probe;                   // 0x2a
	byte state;                   // 0x2b
	s_ip_address address;         // 0x2c
	word port;                    // 0x30
	s_mac mac;                    // 0x32
};

struct s_listener                 // answers the probes for a key
{
	s_security_key *key;
	long enabled;                 // 0x4
	s_packet *packet;             // 0x8
	s_packet *second_packet;      // 0xc
	LIST_ENTRY waiting;           // 0x10
	s_timer timer;                // 0x18
	dword bits_per_second;        // 0x28
	dword next_tick;              // 0x2c
	dword data_size;              // 0x30
	byte *data;                   // 0x34
	dword reply_count;            // 0x38
	dword unknown_3c;
	s_reply replies[1];           // 0x40
};

struct s_route                    // 0x1c bytes
{
	s_route *next;
	s_route *previous;            // 0x4
	long references;              // 0x8
	word flags;                   // 0xc
	word metric;                  // 0xe
	dword destination;            // 0x10
	dword mask;                   // 0x14
	dword gateway;                // 0x18
};

struct s_service                  // 0x80 bytes: a session that the online service watches
{
	s_block8 id;
	dword messages[15];           // 0x8
	dword field_44;
	void *events[3];              // 0x48
	s_block8 field_54;
	dword size;                   // 0x5c
	byte data[0x20];              // 0x60
};

struct s_challenge                // 0xa54 bytes: a question of the server and the answer
{
	word type;
	word size;                    // 0x2
	dword sector;                 // 0x4
	word start;                   // 0x8
	word digest_start;            // 0xa
	byte unknown_0c[0x10];
	byte signature[0x100];        // 0x1c
	byte code[0x800];             // 0x11c
	dword unknown_91c;
	byte digest[20];              // 0x920: from here on the answer
	byte other_digest[20];        // 0x934
	byte result[0x100];           // 0x948
	IO_STATUS_BLOCK status;       // 0xa48
	void *device;                 // 0xa50
};

struct s_ppp_offer                // 0x18c bytes: a server for connections by PPP
{
	char name[0x28];
	dword service_count;          // 0x28
	char *services[8];            // 0x2c
	char service_names[8][0x28];  // 0x4c
};
struct s_ppp_offers
{
	dword count;                  // of the offers, or the size of the parts of the message
	union
	{
		s_ppp_offer offers[1];
		byte parts[1];
	};
};

#define BLOCK_OF_LINK(entry) ((s_heap_block *)((byte *)(entry) - 8))
#define PACKET_OF_LINK(entry) ((s_packet *)((byte *)(entry) - 0x14))

struct s_select_entry             // 0x14 bytes
{
	dword handle;
	s_fd_set *set;                // 0x4
	dword events;                 // 0x8
	s_socket *socket;             // 0xc
	dword all_events;             // 0x10: 0 if an earlier entry has the same socket
};

#pragma pack(push, 4)
struct s_settings                 // 0x1ec bytes, kept on the disk
{
	dword random[5];              // 0x0
	dword field_14;               // 0x14
	byte unknown_18[0x10];
	byte digest[0x14];            // 0x28
	dword magic;                  // 0x3c: start of the protected part
	word ways;                    // 0x40: 1 = own mac, 2 = PPP, 4 = fixed address, 8 = fixed name servers
	s_mac mac;                    // 0x42
	dword address;                // 0x48
	dword mask;                   // 0x4c
	dword router;                 // 0x50
	dword name_servers[2];        // 0x54
	char host_name[0x28];         // 0x5c
	char ppp_user[0x40];          // 0x84
	char ppp_password[0x40];      // 0xc4
	char ppp_server_name[0x28];   // 0x104
	char ppp_service[0x28];       // 0x12c
	int64 lease_date;             // 0x154: from here on the last lease
	dword lease_time;             // 0x15c
	dword lease_address;          // 0x160
	dword lease_mask;             // 0x164
	dword lease_server;           // 0x168
	dword lease_routers[4];       // 0x16c
	dword lease_name_servers[4];  // 0x17c
	s_mac port_mac;               // 0x18c: the router to which the port was given
	word port;                    // 0x192
	byte field_194[6];            // 0x194: of the last PPP session
	word field_19a;
	byte unknown_19c[0x1e8 - 0x19c];
	dword end_magic;              // 0x1e8
};
#pragma pack(pop)

struct s_heap_block               // 32 bytes, the unit of the heap; a block is one or more of them
{
	byte unused;                  // bytes at the end that were not asked for
	byte used;                    // 0x1
	word tag;                     // 0x2
	word size;                    // 0x4: in units
	word previous_size;           // 0x6
	LIST_ENTRY link;              // 0x8: of a free block; the data starts here
	byte unknown_10[16];
};

// the network adapter; the functions behind the table are 3d6660, 3d6671, 3d66b3, 3d603f
struct s_adapter
{
	virtual void function_3d6660(s_packet *packet);
	virtual void function_3d6671(dword flags, void *data, word size, dword type);
	virtual void function_3d66b3();
	virtual dword function_3d603f(void *out);
};
// @symbol ??_7s_adapter@@6B@ 0x43b8f0

struct c_stack                    // 0xd50 bytes, one object: data_48481c
{
	dword flags;                  // 0x0
	s_parameters parameters;      // 0x4
	byte *heap;                   // 0x50
	byte *heap_end;               // 0x54
	LIST_ENTRY free_blocks[6];    // 0x58: by size, the last one for all bigger ones
	byte random_state[0x104];     // 0x88: a stream cipher
	KDPC timer_dpc;               // 0x18c
	KTIMER timer;                 // 0x1a8
	LIST_ENTRY timers;            // 0x1d0
	dword time;                   // 0x1d8: in ticks of 0.2 s
	dword last_tick_count;        // 0x1dc
	s_mac mac;                    // 0x1e0
	s_mac own_mac;                // 0x1e6: what the console came with
	KDPC chip_dpc;                // 0x1ec
	dword chip_vector;            // 0x208
	KIRQL chip_irql;              // 0x20c
	byte unknown_20d[3];
	dword chip_speed;             // 0x210
	dword chip_link;              // 0x214: state of the cable
	long send_wanted;             // 0x218
	dword physical_offset;        // 0x21c: from the blocks to their physical addresses
	long send_count;              // 0x220: blocks in use
	long max_send_count;          // 0x224
	s_chip_block *first_send;     // 0x228
	s_chip_block *last_send;      // 0x22c
	s_chip_block *done_send;      // 0x230
	s_chip_block *next_send;      // 0x234
	s_packet_list chip_packets;   // 0x238: on their way out
	long receive_count;           // 0x240
	s_chip_block *first_receive;  // 0x244
	s_chip_block *last_receive;   // 0x248
	s_chip_block *next_receive;   // 0x24c
	HAL_SHUTDOWN_REGISTRATION shutdown; // 0x250
	s_driver *driver;             // 0x260: other code that drives the network, or 0
	s_adapter adapter;            // 0x264
	s_ip_address address;         // 0x268
	dword mask;                   // 0x26c
	s_packet_list output;         // 0x270: packets that wait for the chip
	KDPC output_dpc;              // 0x278
	dword asked_address;          // 0x294: an address that we want to have
	dword asked_flag;             // 0x298
	s_stack_entry *last_neighbour; // 0x29c
	s_stack_entry field_2a0[64];  // 0x2a0
	s_timer neighbour_timer;      // 0x8a0
	s_capture *capture;           // 0x8b0
	void (__stdcall *other_packets)(void *data, dword size);   // 0x8b4
	long packet_id;               // 0x8b8
	s_packet_list reassemblies;   // 0x8bc
	dword reassembly_count;       // 0x8c4
	byte online_state;            // 0x8c8
	byte state_tries;             // 0x8c9
	byte state_attempts;          // 0x8ca
	byte unknown_8cb;
	union
	{
		struct { byte field_8cc, field_8cd; };
		word state_flags;         // 0x8cc
	};
	word port;                    // 0x8ce
	s_ip_address field_8d0[4];
	s_ip_address field_8e0[4];
	s_ip_address field_8f0;       // 0x8f0: from here on what was offered
	s_ip_address field_8f4;       // 0x8f4: the mask
	s_ip_address field_8f8[4];
	s_ip_address field_908[4];
	s_mac field_918;              // 0x918: the router to which the port was given
	word field_91e;
	dword lease_start;            // 0x920
	dword renew_time;             // 0x924: seconds, as the next two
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
	byte ppp_link;                // 0xa38: 1 = asked, 2 = our options stand, 3 = the other ones, 4 = both
	byte ppp_refused;             // 0xa39: bits of our options
	byte ppp_id;                  // 0xa3a
	byte ppp_next_id;             // 0xa3b
	byte ppp_logon;               // 0xa3c
	byte ppp_ip;                  // 0xa3d: as ppp_link
	word ppp_receive_size;        // 0xa3e
	word ppp_send_size;           // 0xa40
	word unknown_a42;
	dword ppp_magic;              // 0xa44
	dword ppp_remote_magic;       // 0xa48
	s_mac ppp_old_mac;            // 0xa4c: of the session before
	word ppp_old_session;         // 0xa52
	s_mac ppp_mac;                // 0xa54
	word ppp_session;             // 0xa5a
	word ppp_type;                // 0xa5c
	word unknown_a5e;
	dword ppp_receive_time;       // 0xa60
	dword ppp_echo_time;          // 0xa64
	s_timer state_timer;          // 0xa68
	dword link_state;             // 0xa78
	dword transaction;            // 0xa7c
	LIST_ENTRY routes;            // 0xa80
	dword cached_destination;     // 0xa88
	s_route *cached_route;        // 0xa8c
	s_lookup *lookups;            // 0xa90
	s_probe_set *probe_sets;      // 0xa94
	byte key[0x10];               // 0xa98
	byte cipher_key[24];          // 0xaa8
	s_block8 vector;              // 0xac0
	byte *security_keys;          // 0xac8
	s_channel *channels;      // 0xacc
	s_channel *next_scanned;  // 0xad0
	word security_key_count;      // 0xad4
	word channel_number;          // 0xad6
	dword scan_count;             // 0xad8
	dword scan_delay;             // 0xadc
	LARGE_INTEGER system_time;    // 0xae0
	dword version_flags;          // 0xae8: 1 = met an older version of this title, 2 = a newer one
	c_client *client;             // 0xaec: the online library
	dword logon_state;            // 0xaf0
	s_channel *server;        // 0xaf4: to the gateway of the online service
	void *logon_event;            // 0xaf8
	dword unknown_afc;
	s_service services[4];        // 0xb00
	union
	{
		byte changes[4];          // 0xd00: of each service
		dword any_change;
	};
	dword changes_sent;           // 0xd04
	dword field_d08;
	dword field_d0c;
	dword send_rate;              // 0xd10
	dword send_ahead;             // 0xd14
	dword send_tick;              // 0xd18
	s_challenge *field_d1c;       // 0xd1c
	dword probe_state;            // 0xd20
	dword probe_time;             // 0xd24
	dword probe_tries;            // 0xd28
	s_channel *probe;         // 0xd2c
	word start_count;             // 0xd30
	word winsock_count;           // 0xd32
	word socket_count;            // 0xd34
	word next_port;               // 0xd36
	LIST_ENTRY sockets;           // 0xd38
	LIST_ENTRY closing_sockets;   // 0xd40
	HANDLE disk;                  // 0xd48
	dword unknown_d4c;

	void *operator new(unsigned int size);
	c_stack();
	bool started() { return this != 0 && winsock_count > 0; }
	__forceinline long start_error() { return this == 0 || winsock_count <= 0 ? k_error_not_started : 0; }
	// the port that others see: a given one or the one that the server has seen
	__forceinline const word *online_port(const s_channel *channel)
	{
		return field_91e != 0 && (field_8cd & 1) ? &field_91e : &channel->outside.port;
	}
	__forceinline s_client_session *client_session(dword id) { return client != 0 ? client->network_get_session(id) : 0; }
	// the socket after this one, the first for 0; 0 at the end of the list
	__forceinline s_socket *next_socket(s_socket *socket)
	{
		s_socket *next = socket != 0 ? socket->next : (s_socket *)sockets.Flink;
		return next != (s_socket *)&sockets ? next : 0;
	}

	// 3ccfe0
	long function_3ccfe0(void *id, void *key);
	long function_3ccff1(const void *id, const void *key);
	long function_3cd002(const void *id);
	long function_3cd013(void *data, dword size);
	long function_3cd030(const char *name, void *);
	dword function_3cd041(void *address);
	long function_3cd050(void *);
	long function_3cd061(long, long, long, long, long);
	long function_3cd077(void *);
	long function_3cd088(void *, dword);
	long function_3cd099(void *);
	long function_3cd275(void *);
	long function_3cd286(void *);
	long function_3cd297(void *);
	long function_3cd2a6(long, void *data, void *event);
	long function_3cd7a0(void *start);
	void function_3cd81b(s_socket *socket);
	void function_3cd848(s_packet *packet);
	void function_3cd863(s_socket *socket);
	long function_3cd893(dword handle, long how);
	long function_3cd930(dword handle, long command, dword *argument);
	long function_3cd9f9(s_socket *socket, long send_size, long receive_size);
	long function_3cda55(dword handle, long level, long option, char *value, long *size);
	long function_3cdbe1(s_socket *socket, s_port port);
	long function_3cdcfa(s_fd_set *set, s_select_entry *entries, long count, dword events);
	dword function_3cddd8(s_socket *socket, dword mask, long wait);
	long function_3cdedd(s_socket *socket, s_receive_request *request);
	long function_3cdf52(s_socket *socket, s_send_request *request);
	long function_3ce193(s_socket *socket, dword mask, long timeout);
	void function_3ce216(s_socket *socket, void *request, dword status);
	void function_3ce268(dword address);
	void function_3ce268(s_ip_address address);   // the same one
	void function_3ce2e6(s_socket *socket);
	long function_3ce35a(dword handle, long level, long option, const char *value, long size);
	// 3ce595
	long function_3ce595(dword handle, const s_address *address, long size);
	long function_3ce619(dword handle, const s_address *address, long size);
	long function_3ce714(long, s_fd_set *read, s_fd_set *write, s_fd_set *except, const long *timeout);
	long function_3cea9b(dword handle, s_overlapped *overlapped, dword *bytes, long wait, dword *flags);
	long function_3ceb6f(dword handle);
	long function_3cebe3(s_socket *socket, s_receive_request *request);
	long function_3ced9f(s_socket *socket, s_send_request *request);
	s_socket *function_3ceeb8(word port, dword remote_address, word remote_port, byte type, long);
	long function_3cef53(s_socket *socket, long now);
	long function_3cefd1(dword handle, char *data, dword size, dword flags);
	long function_3cf062(dword handle, s_buffer *buffers, dword count, dword *bytes, dword *flags, s_overlapped *overlapped, void *);
	long function_3cf0ff(dword handle, s_buffer *buffers, dword count, dword *bytes, dword *flags, s_address *address, long *size, s_overlapped *overlapped, void *);
	long function_3cf1bd(dword handle, const char *data, dword size, dword flags);
	long function_3cf252(dword handle, s_buffer *buffers, dword count, dword *bytes, dword flags, s_overlapped *overlapped, void *);
	long function_3cf2ed(dword handle, s_buffer *buffers, dword count, dword *bytes, dword flags, const s_address *address, long size, s_overlapped *overlapped, void *);
	void function_3cf400();
	s_socket *function_3cf450(long stream, long pooled);
	long function_3cf621(dword handle);
	long function_3cf6b2(dword handle, char *data, dword size, dword flags, s_address *address, long *address_size);
	long function_3cf6f3(dword handle, char *data, dword size, dword flags, const s_address *address, long address_size);
	void function_3cf733();
	dword function_3cf777(long family, long type, long protocol);
	// 3cf91e
	void function_3cfefc(s_timer *timer, dword time);
	dword function_3cff61(s_timer *timer, dword delay);
	void *function_3d0130(dword size, dword tag);
	void *function_3d0233(dword size, dword tag);
	void function_3d0265(void *data);
	void function_3d031b(void *parameters);
	void function_3d038e(void *data, dword size);
	dword function_3d03bb();
	void function_3d03cf(s_packet *packet);
	void function_3d0645();
	void function_3d06a3();
	void function_3d06c9();
	void function_3d0701();
	s_packet *function_3d0732(dword tag, dword flags, dword size, dword extra, dword header, packet_callback release);
	long function_3d087b(void *parameters);
	void function_3d0a14();
	void function_3d0a25(s_packet *packet);
	void function_3d0a59(s_timer *timer);
	void function_3d0a69(void *);
	long function_3d0a95(void *id, void *key);
	byte *function_3d0abc(const void *id);
	void function_3d0aef(const void *id, const void *key, void *out1, dword size1, void *out2, dword size2);

	// 3d0cba
	void function_3d0b83(dword encrypt, const void *key, dword key_size, const void *vector, void *data, dword size);
	void function_3d0cba(s_timer *timer);
	void function_3d0ce2(const s_block8 *vector, dword sequence, s_block8 *out);
	void function_3d0f09(s_packet *packet, s_ip_header *ip, s_tcp_header *tcp, dword size);
	void function_3d0fec(s_packet *packet, s_ip_address destination, byte protocol);
	void function_3d1042();
	void function_3d1063(s_route *route);
	s_route *function_3d108e(s_ip_address destination);
	void function_3d1114(s_ip_address destination, s_ip_address mask, s_ip_address gateway, word flags, word metric);
	void function_3d120e(s_ip_address destination, s_ip_address source, s_ip_address gateway);
	s_channel *function_3d137b(const s_console_address *console, const void *key_id);
	s_channel *function_3d13d1(s_ip_address address, dword client_id, const s_client_session *session);
	s_channel *function_3d1446(const s_server_address *server, dword client_id, const s_client_session *session);
	s_channel *function_3d14be(dword address);
	void function_3d14fb(s_channel *channel);
	void function_3d152d(s_channel *channel, const s_console_address *own, const void *key, dword key_size,
		const byte *private_number, const byte *public_number, const byte *other_number, long initiator);
	long function_3d16ad(s_packet *packet, dword address);
	void function_3d192c();
	void function_3d1db3(s_packet *packet, s_route **route);
	void function_3d1fe7();
	// 3d20b3
	void function_3d2100(s_packet *packet, s_channel *channel, s_route **route);
	void function_3d23ec(s_channel *channel);
	void function_3d25bb(s_channel *channel);
	void function_3d27a0(s_channel *channel, word type, const void *data, dword size, const void *more, dword more_size);
	void function_3d284d(s_channel *channel, dword reason);
	void function_3d2869(s_channel *channel);
	void function_3d298f(s_channel *channel);
	void function_3d2a84(s_channel *channel);
	void function_3d2a9b(s_channel *channel, dword reason);
	void function_3d2b81(s_channel *channel, dword reason);
	void function_3d2ba1(long peers_only);
	void function_3d3286(s_channel *channel, long answer);
	// 3d35d5
	void function_3d37e6(s_packet *packet, s_ip_address address, word port, void *message, dword size);
	void function_3d398b(s_channel *channel);
	void function_3d3a6b(s_channel *channel, s_packet *packet);
	void function_3d3a8c(s_timer *timer);
	void function_3d3ff7(s_packet *packet, s_route **route);
	void function_3d409b(s_packet *packet, s_ip_address destination, byte protocol, s_route **route);
	s_channel *function_3d40d3();
	s_channel *function_3d4191(const s_console_address *console, s_security_key *key);
	s_channel *function_3d41fe(dword address, dword client_id);
	s_channel *function_3d423e(const s_server_address *server, dword client_id, const s_block8 *ticket_id);
	void function_3d428d(s_channel *channel);
	void function_3d42b5(s_channel *channel, long tell);
	void function_3d430a(s_packet *packet, s_ip_address address, word port, void *message, dword size);
	void function_3d480f(s_packet *packet, s_ip_address address, word port, void *message, dword size);

	// not written yet: other files
	// 3d4b08
	void function_3d4b08(s_packet *packet, s_ip_address address, word port, void *message, dword size);
	void function_3d4f6e(s_packet *packet, s_ip_address address, s_port port, void *message, dword size);
	void function_3d5076(s_packet *packet, s_channel *channel, dword sequence, void *message, dword size);
	void function_3d52d8(s_packet *packet, s_ip_header *ip, s_udp_header *udp, dword size);
	void function_3d586b(s_packet *packet, s_ip_header *ip, s_udp_header *udp, dword size);
	void function_3d5991(s_packet *packet);
	void function_3d5b66(s_packet *packet, s_ip_header *ip, dword header_size, dword size);
	void function_3d5e23();
	void function_3d5e4b();
	// 3d5ebe
	void function_3d5ebe();
	byte function_3d5f3c();
	void function_3d5f55(long, long first);
	long function_3d5fdb();
	void function_3d607a();
	void function_3d61d3();
	void function_3d62a0(s_packet *packet);
	void function_3d63fb(const s_mac *mac);
	void function_3d6513();
	void function_3d657d();
	void function_3d66be();
	long function_3d6726(void *parameters);
	void function_3d6cc7(s_lookup *lookup, dword status);
	void function_3d6d6b(s_lookup *lookup);
	void function_3d6e80(s_packet *packet, s_udp_header *udp, dword size);
	void function_3d705c(s_timer *timer);
	void function_3d71b1(s_probe_set *set);
	long function_3d71ca(dword size, packet_callback release, void *owner, s_packet **out);
	void function_3d7203(int64 *time);
	dword function_3d7223(const int64 *time, const int64 *before);
	// 3d724b
	dword function_3d724b(const dword *times, dword count);
	void function_3d726d(dword *times, long count);
	dword function_3d72ec(s_probe_set *set, s_probe_target *target, long up);
	void function_3d74e0(s_listener *listener, s_reply *reply);
	void function_3d7788(s_listener *listener);
	void function_3d7863(s_probe_set *set, s_probe_target *target);
	void function_3d7ab8(s_probe_set *set, s_probe_target *target);
	void function_3d7bd6(s_probe_set *set, s_probe_target *target);
	void function_3d7dae(s_probe_set *set, s_probe_target *target);
	void function_3d7ec6(s_probe_set *set, s_probe_target *target);
	void function_3d7f0a(s_packet *packet);
	void function_3d7f2e(s_packet *packet, s_ip_address address, word port, void *message, dword size);
	void function_3d8246(s_timer *timer);
	void function_3d8256(s_packet *packet);
	void function_3d82a0(s_probe_set *set);
	void function_3d832c(s_probe_set *set, s_probe_target *target, byte state);
	void function_3d85b8(s_probe_set *set);
	void function_3d87e6(s_packet *packet, s_ip_address address, word port, void *message, dword size);
	void function_3d8bc0(s_packet *packet, s_channel *channel, void *message, dword size);
	void function_3db0f1(s_packet *packet, s_udp_header *udp, dword size);
	void function_3dcd64(s_packet *packet, dword size);
	void function_3dcd20(s_ip_address target, s_ip_address source, long);
	void function_3df710(s_socket *socket, s_ip_address address, word port, const void *data, dword size, const void *more, dword more_size, long split);
	void function_3df850(s_packet *packet);
	void function_3df8d3(s_packet *packet, s_ip_header *ip, s_port source, s_port destination, const void *data, dword size, const void *more, dword more_size);
	void function_3dffcc(s_packet *packet, s_ip_header *ip, void *data, dword size);
	void function_3d64ac();
	void function_3d8269(void *);
	void function_3d8af1(s_packet *packet, s_ip_address address, word port, void *message, dword size);
	void function_3d8e9f(s_channel *channel);
	void function_3d8f3e(s_timer *timer);
	void function_3d8f4e(s_packet *packet);
	s_probe_set *function_3d8f61(dword target_count, dword answers, dword bits, dword flags, void *event);
	long function_3d953a(char *to, dword to_size, const char *from, dword from_size);
	long function_3d9596(const char *a, dword a_size, const char *b, dword b_size);
	void function_3d97a0();
	void function_3d9a57();
	void function_3d9513();
	void function_3da37f(const s_mac *, word, word);
	void function_3daa3a();
	long function_3dc606();
	byte *function_3dc62c(byte *at, dword size, void *data, long out);
	void function_3dc710();
	void function_3dc73f();
	void function_3dc757(s_packet *packet, long sent);
	void function_3dc8b9(word operation, s_ip_address source, dword target, const s_mac *to);
	s_stack_entry *function_3dc970(s_ip_address address, long create);
	void function_3dca58(s_timer *timer);
	void function_3dcb0b(s_packet *packet);
	void function_3dccd9(s_packet *packet, const s_mac *to);
	// 3dd1d2
	long function_3dd1d2(s_socket *socket, dword start, dword end, dword *from, dword *to);
	long function_3dd22b(const byte *options, dword size, dword *most);
	dword function_3dd2ef(s_socket *socket);
	void function_3dd31e(s_socket *socket, dword size);
	void function_3dd35d(s_socket *socket);
	dword function_3dd418(s_socket *socket, dword sequence, s_segment *segment);
	void function_3dd4ca(s_socket *socket, dword sequence, s_segment *segment);
	dword function_3dd56c(s_socket *socket, dword flags, const byte *data, dword size);
	void function_3dd5d4(s_socket *socket, dword count);
	dword function_3dd620(s_socket *socket, s_receive_request *request);
	s_packet *function_3dd6d3(s_socket *socket, dword address, word port, word remote_port, dword flags, dword size, dword header, packet_callback release);
	void function_3dd744(s_packet *packet);
	void function_3dd756(s_socket *socket, s_stream_packet *packet, long again);
	// 3dda6e
	s_socket *function_3dda6e(s_socket *socket);
	void function_3ddab2(s_socket *socket, s_ip_address address, word port, word remote_port, dword sequence, dword confirmed, byte flags);
	void function_3ddb17(s_socket *socket);
	void function_3ddb4c(s_socket *socket);
	long function_3ddbd3(s_socket *socket);
	void function_3ddc34(s_socket *socket);
	void function_3ddca2(s_socket *socket, dword sequence);
	void function_3ddd6b(s_socket *socket, const s_tcp_fields *tcp);
	long function_3ddf2a(s_socket *socket);
	s_socket *function_3de021(s_socket *socket);
	void function_3de0f0(s_socket *socket, s_packet *packet, byte flags, dword size);
	long function_3de265(s_socket *socket, long answer);
	long function_3de348(s_socket *socket);
	long function_3de391(s_socket *socket, const s_tcp_fields *tcp, const byte *options, dword size);
	void function_3de6a1(s_socket *socket, dword confirmed);
	s_socket *function_3de91e(s_socket *socket, const s_tcp_fields *tcp, byte *data, dword size);
	long function_3deee1(s_socket *socket, const s_tcp_fields *tcp, dword address, s_port port, const byte *options, dword size);
	void function_3dc841();
	void function_3dc87d(s_packet *packet, s_ip_address gateway);
	void function_3dce32();
	long function_3dcf8d(void *parameters);
	void function_3def9e(s_packet *packet, s_ip_header *ip, s_port source, s_port destination, s_tcp_fields *tcp, byte *data, dword size);
	void function_3d0d22(long);
	long function_3d0d3c(void *parameters);
	long function_3d127f(const void *id, const void *key);
	long function_3d1664(dword address);
	dword function_3d17c7(void *address);
	long function_3d18d5(const char *name, void *);
	long function_3d197f(dword index);
	long function_3d19ad(dword index, long messages, dword count);
	long function_3d1a9b(dword index, long messages, dword count);
	long function_3d1b75(dword index, long handle);
	long function_3d1bf3(dword index, dword number);
	long function_3d1c46(dword rate, dword ahead);
	long function_3d1ccc();
	long function_3d1cef(long timer, long handle, dword delay);
	long function_3d2010(long, long, long);
	long function_3d20b3(void *);
	void function_3d0bd8(s_channel *channel, const void *key, dword key_size, const void *seed, dword seed_size, long initiator);
	void function_3d2c05();
	dword function_3d2d0f(void *address, dword *changed, long);
	long function_3d2fea(long, long, long, long, long, long);
	long function_3d30ee();
	void function_3d3236();
	long function_3d35d5(const void *id);
	long function_3d3699(void *);
	long function_3d36f5(long);
	void function_3d3725();
	long function_3d3a13(void *);
	long function_3d3b16(long, long, long);
	long function_3d3c01(long);
	long function_3d3c01(const qword *ids);   // the same one
	long function_3d3d5c(long, long);
	long function_3d4cf3(long, long, long);
	long function_3d4e14(long, long, long);
	long function_3d4ea9(long, long, long, long);
	void function_3d600e();
	void function_3d63cd();
	long function_3d6cf8(void *);
	long function_3d7084(long, long, long);
	long function_3d83a7(long, long, long, long, long);
	long function_3d8567(void *);
	long function_3d915c(long, long, long, long, long, void *, void *, long, long, dword, void *, void *);
	long function_3d915c(dword console_count, const s_console_address **consoles, const s_block8 **ids, const void **keys,
		dword address_count, const s_ip_address *addresses, const dword *services, dword answers, dword bits, dword flags, void *event, void **out);   // the same one
	long function_3d96b0(void *);
	long function_3d9873(void *settings);
	long function_3d99be(void *settings, long);
	long function_3d99be(void *settings, word port);   // the same one
	long function_3daaff(void *settings, dword);
	// 3d9c89
	void function_3d9d1a();
	void function_3d9ecf(const s_mac *to, word type, word session);
	long function_3d9f44(const byte *option, word protocol, byte code, byte **answer, long apply);
	void function_3da1ad(word protocol, byte code, byte id, const void *a, dword a_size, const void *b, dword b_size,
		const void *c, dword c_size, const void *d, dword d_size, const s_mac *to, word type, word session);
	void function_3da2f5();
	void function_3da404();
	void function_3da4de(byte state, long again);
	void function_3da86a(byte state);
	void function_3da9b5(s_packet *packet);
	void function_3dc6a1(long);
	// 3db0a1
	void function_3db0a1(dword reason);
	void function_3db524(s_packet *packet, word protocol);
	void function_3db9b5(s_packet *packet, word protocol);
	void function_3dbbe6(s_timer *timer);
	void function_3dbf00(s_packet *packet, dword type);
	void function_3dbf00(s_packet *packet, word type);   // the same one
	void function_3dbb61();
	void function_3dd052(dword bits);
	s_socket *function_3dd914(s_socket *socket, dword status);
	long function_3dde78(s_socket *socket, s_receive_request *request);
	void function_3de188(s_timer *timer);
	long function_3de405(s_socket *socket, long how, long);
	long function_3de502(s_socket *socket, s_send_request *request, long);
	long function_3dec03(s_socket *socket, long now);
	long function_3dec98(s_socket *socket, dword address, s_port port, long);
	long function_3df28f(s_socket *socket, long how);
	long function_3df2f3(s_socket *socket, s_receive_request *request);
	long function_3df3b2(s_socket *socket, s_send_request *request, long);
	long function_3df61c(s_socket *socket, dword address, s_port port);
};

extern c_stack *data_48481c;
extern const int64 data_3e02e8;   // the oldest date that the clock can have
extern KINTERRUPT data_484850;    // of the network chip
extern long data_484818;          // taken while the stack is started or stopped

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	int __cdecl memcmp(const void *, const void *, unsigned int);
	void __stdcall SetLastError(dword);
	dword __stdcall GetLastError();
	dword __stdcall WaitForSingleObject(HANDLE, dword);
	void *__stdcall LocalAlloc(unsigned int flags, unsigned long size);
	void *__stdcall LocalFree(void *);
	unsigned long __cdecl _byteswap_ulong(unsigned long);
	unsigned short __cdecl _byteswap_ushort(unsigned short);
}
#pragma intrinsic(memcpy, memset, memcmp, _byteswap_ulong, _byteswap_ushort)

s_socket *__stdcall function_3cd748(dword handle);
long __stdcall function_3d007c(const s_attribute *attribute, dword size);
const s_attribute *__stdcall function_3d00b4(const s_attribute *attribute, dword size, word type);
dword __stdcall function_3dfe90(dword sum, const void *data, dword size);
dword __stdcall function_3dcff4(const int64 *difference);
long __stdcall ExQueryNonVolatileSetting_2d6f9c(dword index, dword *type, void *data, dword size, dword *result_size);
void __stdcall function_2d6426(dword milliseconds);
HANDLE __stdcall function_3cf8ae();
long __stdcall function_3cf8fc(HANDLE disk);
long __stdcall function_3cfb30(s_settings *settings);
long __stdcall function_3cfbdc(s_settings *settings);
long __stdcall function_3cfc76(long, long);
void __stdcall function_3dcfe2(LARGE_INTEGER *counter);
void __stdcall function_3cff82(const void *a, dword a_size, const void *b, dword b_size, const void *c, dword c_size, void *out, dword out_size);
void __stdcall function_3d0003(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *out, dword out_size);
long __stdcall function_3d0043(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, const void *digest, dword digest_size);
long __stdcall function_3d00de(const byte *number);
dword __stdcall function_3dd082(void *buffer, dword size);
long __stdcall function_3cd0aa(void *settings, dword);

// imports of the kernel that are called through small jumps
void __stdcall XcSHAFinal_2d6f84(void *context, void *digest);
void __stdcall XcSHAUpdate_2d6f8a(void *context, const void *data, dword size);
void __stdcall XcSHAInit_2d6f90(void *context);
void __stdcall XcHMAC_2d6f96(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *digest);
void __stdcall XcRC4Crypt_36d1e8(void *state, dword size, void *data);
void __stdcall XcRC4Key_36d1ee(void *state, dword key_size, const void *key);
void __stdcall XcBlockCryptCBC_36d1f4(dword cipher, dword size, void *out, const void *in, const void *table, dword encrypt, void *feedback);
void __stdcall XcKeyTable_36d1fa(dword cipher, void *table, const void *key);
void __stdcall XcDESKeyParity_36d200(void *key, dword size);
dword __stdcall XcModExp_36d206(void *out, const void *base, const void *exponent, const void *modulus, dword size);
byte __stdcall XcVerifyPKCS1Signature_36d20c(const void *signature, const void *key, const void *digest);

dword __stdcall function_3dfe90(dword sum, const void *data, dword size);   // the 16 bit sum of the protocols
dword __stdcall function_3cd695(const s_buffer *buffers, dword count);
void __stdcall function_3cd6ae(const s_buffer *buffers, dword count, dword offset, char *destination, dword size);
long __stdcall function_3d04b9(word a, word b);

// 0 or the thread's error code for a status
__forceinline long error_of(long status)
{
	return SUCCEEDED(status) ? 0 : RtlNtStatusToDosError(status);
}

// true if there was an error; it goes to the thread
__forceinline bool report_error(dword error)
{
	if (error == 0)
		return false;
	SetLastError(error);
	return true;
}
